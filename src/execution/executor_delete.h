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

class DeleteExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                   // 表的元数据
    std::vector<Condition> conds_;  // delete的条件
    RmFileHandle *fh_;              // 表的数据文件句柄
    std::vector<Rid> rids_;         // 需要删除的记录的位置
    std::string tab_name_;          // 表名称
    SmManager *sm_manager_;

   public:
    DeleteExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<Condition> conds,
                   std::vector<Rid> rids, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        conds_ = conds;
        rids_ = rids;
        context_ = context;
    }

    std::unique_ptr<RmRecord> Next() override {
        bool mvcc = (context_ != nullptr && context_->txn_ != nullptr && context_->txn_mgr_ != nullptr &&
                     context_->txn_->is_mvcc());
        // SS2PL：非MVCC时按表IX+行X加锁（行X通常已在rid收集扫描中取得，此处为重入快路径）
        bool locking = !mvcc && context_ != nullptr && context_->txn_ != nullptr && context_->lock_mgr_ != nullptr;
        if (locking && !rids_.empty()) {
            context_->lock_mgr_->lock_IX_on_table(context_->txn_, fh_->GetFd());
        }
        for (auto &rid : rids_) {
            if (locking) {
                context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid, fh_->GetFd());
                if (!fh_->is_record(rid)) {
                    continue;  // 行在锁等待期间被并发事务删除
                }
            }
            if (mvcc) {
                // MVCC删除：检测写写冲突后，仅在版本链上追加删除标记；
                // 堆记录与索引保留，旧快照读者仍可见旧版本
                context_->txn_mgr_->mvcc_check_write_conflict(tab_name_, rid, context_->txn_);
                auto rec = fh_->get_record(rid, context_);
                context_->txn_mgr_->mvcc_ensure_base(tab_name_, rid, rec->data, rec->size);
                context_->txn_mgr_->mvcc_put_version(tab_name_, rid, context_->txn_, true, nullptr, 0);
                if (context_->txn_->get_isolation_level() == IsolationLevel::SERIALIZABLE) {
                    context_->txn_mgr_->ssi_check_write(tab_name_, rid, rec->data, nullptr, context_->txn_);
                }
                continue;
            }
            auto rec = fh_->get_record(rid, context_);
            // 删除该记录在所有索引中的条目
            for (auto &index : tab_.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
                std::vector<char> key(index.col_tot_len);
                int offset = 0;
                for (size_t i = 0; i < (size_t)index.col_num; ++i) {
                    memcpy(key.data() + offset, rec->data + index.cols[i].offset, index.cols[i].len);
                    offset += index.cols[i].len;
                }
                ih->delete_entry(key.data(), context_->txn_);
            }
            // WAL：写delete日志（事务的首条写日志前补写begin日志）
            if (context_ != nullptr && context_->txn_ != nullptr && context_->log_mgr_ != nullptr) {
                auto *txn = context_->txn_;
                if (txn->get_prev_lsn() == INVALID_LSN) {
                    BeginLogRecord begin_log(txn->get_transaction_id());
                    txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&begin_log));
                }
                DeleteLogRecord delete_log(txn->get_transaction_id(), *rec, rid, tab_name_);
                delete_log.prev_lsn_ = txn->get_prev_lsn();
                txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&delete_log));
            }
            // 删除记录
            fh_->delete_record(rid, context_);
            // 记录到事务写集（保存被删除的记录用于回滚）
            if (context_ != nullptr && context_->txn_ != nullptr) {
                auto *write_record = new WriteRecord(WType::DELETE_TUPLE, tab_name_, rid, *rec);
                context_->txn_->append_write_record(write_record);
            }
        }
        return nullptr;
    }

    Rid &rid() override { return _abstract_rid; }
};