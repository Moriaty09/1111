/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"

class SeqScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;              // 表的名称
    std::vector<Condition> conds_;      // scan的条件
    RmFileHandle *fh_;                  // 表的数据文件句柄
    std::vector<ColMeta> cols_;         // scan后生成的记录的字段
    size_t len_;                        // scan后生成的每条记录的长度
    std::vector<Condition> fed_conds_;  // 同conds_，两个字段相同

    Rid rid_;
    std::unique_ptr<RecScan> scan_;     // table_iterator
    std::unique_ptr<RmRecord> cur_rec_; // 当前位置的（MVCC可见版本）记录
    RmRecord scan_buf_;                 // 扫描复用缓冲（get_record_into目标，免每行堆分配）

    ScanLockHint lock_hint_;
    bool locking_ = false;      // 本扫描是否走SS2PL加锁路径（非MVCC且有事务上下文）
    bool row_locking_ = false;  // true=逐行加锁；false=已取表级锁覆盖

    SmManager *sm_manager_;

   public:
    SeqScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, Context *context,
                    ScanLockHint lock_hint = ScanLockHint::SELECT_S) {
        sm_manager_ = sm_manager;
        tab_name_ = std::move(tab_name);
        conds_ = std::move(conds);
        TabMeta &tab = sm_manager_->db_.get_table(tab_name_);
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab.cols;
        len_ = cols_.back().offset + cols_.back().len;

        context_ = context;
        lock_hint_ = lock_hint;
        locking_ = context_ != nullptr && context_->txn_ != nullptr && context_->lock_mgr_ != nullptr &&
                   !context_->txn_->is_mvcc() &&
                   context_->txn_->get_isolation_level() != IsolationLevel::READ_UNCOMMITTED;

        fed_conds_ = conds_;
        bind_conds(cols_, fed_conds_);
    }

    void beginTuple() override {
        // SER事务的SELECT记录谓词读（空结果也记录）
        if (is_ser_select()) {
            context_->txn_mgr_->ssi_record_predicate(tab_name_, fed_conds_, context_->txn_);
        }
        if (locking_) {
            if (fed_conds_.empty()) {
                // 无条件全表扫描：取表级锁替代逐行锁（NLJ内表反复重扫时避免O(N*M)次行锁调用）
                if (lock_hint_ == ScanLockHint::DML_X) {
                    context_->lock_mgr_->lock_exclusive_on_table(context_->txn_, fh_->GetFd());
                } else {
                    context_->lock_mgr_->lock_shared_on_table(context_->txn_, fh_->GetFd());
                }
                row_locking_ = false;
            } else {
                if (lock_hint_ == ScanLockHint::DML_X) {
                    context_->lock_mgr_->lock_IX_on_table(context_->txn_, fh_->GetFd());
                } else {
                    context_->lock_mgr_->lock_IS_on_table(context_->txn_, fh_->GetFd());
                }
                row_locking_ = true;
            }
        }
        scan_ = std::make_unique<RmScan>(fh_);
        find_next_match();
    }

    void nextTuple() override {
        if (scan_->is_end()) {
            return;
        }
        scan_->next();
        find_next_match();
    }

    std::unique_ptr<RmRecord> Next() override {
        if (cur_rec_ != nullptr) {
            return std::make_unique<RmRecord>(*cur_rec_);
        }
        return fh_->get_record(rid_, context_);
    }

    bool is_end() const override { return scan_->is_end(); }

    size_t tupleLen() const override { return len_; }

    const std::vector<ColMeta> &cols() const override { return cols_; }

    std::string getType() override { return "SeqScanExecutor"; }

    std::string tab_name() const { return tab_name_; }

    Rid &rid() override { return rid_; }

   private:
    // 当前事务是否走MVCC读路径
    bool is_mvcc() const {
        return context_ != nullptr && context_->txn_ != nullptr && context_->txn_mgr_ != nullptr &&
               context_->txn_->is_mvcc();
    }

    // 当前语句是否为SER事务的SELECT（需要记录读集/谓词读并做读侧rw检测）
    bool is_ser_select() const {
        return is_mvcc() && context_->record_ssi_reads_ &&
               context_->txn_->get_isolation_level() == IsolationLevel::SERIALIZABLE;
    }

    // 从当前扫描位置开始（含当前位置）找到第一条满足谓词条件的记录。
    // 非匹配行经复用缓冲scan_buf_读取与求值（零堆分配），仅命中行物化一次
    void find_next_match() {
        bool mvcc = is_mvcc();
        bool ser_select = is_ser_select();
        while (!scan_->is_end()) {
            rid_ = scan_->rid();
            if (locking_ && context_->txn_->is_ghost(fh_->GetFd(), rid_)) {
                scan_->next();  // 本事务延迟删除的幽灵行
                continue;
            }
            if (!fh_->get_record_into(rid_, &scan_buf_)) {
                scan_->next();
                continue;
            }
            scanned_rows_++;
            if (mvcc) {
                if (ser_select) {
                    // 读时检测其他事务的不可见写入，建立rw反依赖（可能中止本事务）
                    context_->txn_mgr_->ssi_check_read(tab_name_, rid_, fed_conds_, context_->txn_);
                }
                auto visible = context_->txn_mgr_->mvcc_resolve(tab_name_, rid_, &scan_buf_, context_->txn_);
                if (visible == nullptr) {
                    scan_->next();
                    continue;
                }
                auto rec = std::make_unique<RmRecord>(visible->size, visible->data);
                if (use_bound_conds_ ? eval_bound(rec.get()) : eval_conds(cols_, fed_conds_, rec.get())) {
                    if (ser_select) {
                        context_->txn_mgr_->ssi_record_read(tab_name_, rid_, context_->txn_);
                    }
                    cur_rec_ = std::move(rec);
                    emitted_rows_++;
                    break;
                }
                scan_->next();
                continue;
            }
            if (use_bound_conds_ ? eval_bound(&scan_buf_) : eval_conds(cols_, fed_conds_, &scan_buf_)) {
                if (locking_ && row_locking_) {
                    // SS2PL：锁定命中行（DML收集扫描直接X，读S），拿到锁后重读重验证
                    //（等待锁期间行可能已被并发事务修改或删除）
                    if (lock_hint_ == ScanLockHint::DML_X) {
                        context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid_, fh_->GetFd());
                    } else {
                        context_->lock_mgr_->lock_shared_on_record(context_->txn_, rid_, fh_->GetFd());
                    }
                    if (!fh_->get_record_into(rid_, &scan_buf_)) {
                        scan_->next();
                        continue;
                    }
                    if (!(use_bound_conds_ ? eval_bound(&scan_buf_) : eval_conds(cols_, fed_conds_, &scan_buf_))) {
                        scan_->next();
                        continue;
                    }
                }
                cur_rec_ = std::make_unique<RmRecord>(scan_buf_);
                emitted_rows_++;
                break;
            }
            scan_->next();
        }
    }
};