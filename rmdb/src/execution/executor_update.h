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

class UpdateExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;
    std::vector<Condition> conds_;
    RmFileHandle *fh_;
    std::vector<Rid> rids_;
    std::string tab_name_;
    std::vector<SetClause> set_clauses_;
    SmManager *sm_manager_;

   public:
    UpdateExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<SetClause> set_clauses,
                   std::vector<Condition> conds, std::vector<Rid> rids, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        set_clauses_ = set_clauses;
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
            // MVCC：先检测写写冲突（冲突时抛异常回滚本事务）
            if (mvcc) {
                context_->txn_mgr_->mvcc_check_write_conflict(tab_name_, rid, context_->txn_);
            }
            if (locking) {
                context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid, fh_->GetFd());
                if (!fh_->is_record(rid)) {
                    continue;  // 行在锁等待期间被并发事务删除
                }
            }
            auto old_rec = fh_->get_record(rid, context_);
            // 生成更新后的记录（算术set子句按SQL语义全部读取更新前的旧值求值）
            RmRecord new_rec(old_rec->size, old_rec->data);
            for (auto &set_clause : set_clauses_) {
                auto col = tab_.get_col(set_clause.lhs.col_name);
                if (set_clause.is_arith) {
                    auto rcol = tab_.get_col(set_clause.rhs_col.col_name);
                    double lv = (rcol->type == TYPE_INT) ? (double)*(int *)(old_rec->data + rcol->offset)
                                                         : (double)*(float *)(old_rec->data + rcol->offset);
                    double rv = (set_clause.rhs.type == TYPE_INT) ? (double)set_clause.rhs.int_val
                                                                  : (double)set_clause.rhs.float_val;
                    double res = 0;
                    switch (set_clause.arith_op) {
                        case ARITH_ADD: res = lv + rv; break;
                        case ARITH_SUB: res = lv - rv; break;
                        case ARITH_MUL: res = lv * rv; break;
                        case ARITH_DIV:
                            if (rv == 0) throw InternalError("division by zero in set clause");
                            res = lv / rv;
                            break;
                    }
                    if (col->type == TYPE_INT) {
                        int v = (int)res;
                        memcpy(new_rec.data + col->offset, &v, sizeof(int));
                    } else {
                        float v = (float)res;
                        memcpy(new_rec.data + col->offset, &v, sizeof(float));
                    }
                    continue;
                }
                memcpy(new_rec.data + col->offset, set_clause.rhs.raw->data, col->len);
            }
            // 唯一性检查：新key与旧key不同时，新key不能已存在于索引中
            for (auto &index : tab_.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
                std::vector<char> old_key(index.col_tot_len);
                std::vector<char> new_key(index.col_tot_len);
                int offset = 0;
                for (size_t i = 0; i < (size_t)index.col_num; ++i) {
                    memcpy(old_key.data() + offset, old_rec->data + index.cols[i].offset, index.cols[i].len);
                    memcpy(new_key.data() + offset, new_rec.data + index.cols[i].offset, index.cols[i].len);
                    offset += index.cols[i].len;
                }
                if (memcmp(old_key.data(), new_key.data(), index.col_tot_len) != 0 &&
                    ih->get_value(new_key.data(), nullptr, context_->txn_)) {
                    throw InternalError("unique index violation: duplicate key");
                }
            }
            // 维护索引：先删除旧条目，再插入新条目
            for (auto &index : tab_.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
                std::vector<char> old_key(index.col_tot_len);
                std::vector<char> new_key(index.col_tot_len);
                int offset = 0;
                for (size_t i = 0; i < (size_t)index.col_num; ++i) {
                    memcpy(old_key.data() + offset, old_rec->data + index.cols[i].offset, index.cols[i].len);
                    memcpy(new_key.data() + offset, new_rec.data + index.cols[i].offset, index.cols[i].len);
                    offset += index.cols[i].len;
                }
                if (memcmp(old_key.data(), new_key.data(), index.col_tot_len) != 0) {
                    ih->delete_entry(old_key.data(), context_->txn_);
                    ih->insert_entry(new_key.data(), rid, context_->txn_);
                }
            }
            // WAL：写update日志（事务的首条写日志前补写begin日志）
            if (context_ != nullptr && context_->txn_ != nullptr && context_->log_mgr_ != nullptr) {
                auto *txn = context_->txn_;
                if (txn->get_prev_lsn() == INVALID_LSN) {
                    BeginLogRecord begin_log(txn->get_transaction_id());
                    txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&begin_log));
                }
                UpdateLogRecord update_log(txn->get_transaction_id(), *old_rec, new_rec, rid, tab_name_);
                update_log.prev_lsn_ = txn->get_prev_lsn();
                txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&update_log));
            }
            // 更新记录
            fh_->update_record(rid, new_rec.data, context_);
            // 记录到事务写集（保存更新前的旧记录用于回滚）
            if (context_ != nullptr && context_->txn_ != nullptr) {
                auto *write_record = new WriteRecord(WType::UPDATE_TUPLE, tab_name_, rid, *old_rec);
                context_->txn_->append_write_record(write_record);
            }
            // MVCC：写入未提交的新版本；SER还需检测其他事务的读依赖
            if (mvcc) {
                context_->txn_mgr_->mvcc_ensure_base(tab_name_, rid, old_rec->data, old_rec->size);
                context_->txn_mgr_->mvcc_put_version(tab_name_, rid, context_->txn_, false,
                                                     new_rec.data, new_rec.size);
                if (context_->txn_->get_isolation_level() == IsolationLevel::SERIALIZABLE) {
                    context_->txn_mgr_->ssi_check_write(tab_name_, rid, old_rec->data, new_rec.data,
                                                        context_->txn_);
                }
            }
        }
        return nullptr;
    }

    Rid &rid() override { return _abstract_rid; }
};