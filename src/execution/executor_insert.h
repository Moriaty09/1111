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

class InsertExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                   // 表的元数据
    std::vector<Value> values_;     // 需要插入的数据
    RmFileHandle *fh_;              // 表的数据文件句柄
    std::string tab_name_;          // 表名称
    Rid rid_;                       // 插入的位置，由于系统默认插入时不指定位置，因此当前rid_在插入后才赋值
    SmManager *sm_manager_;

   public:
    InsertExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<Value> values, Context *context) {
        sm_manager_ = sm_manager;
        tab_ = sm_manager_->db_.get_table(tab_name);
        values_ = values;
        tab_name_ = tab_name;
        if (values.size() != tab_.cols.size()) {
            throw InvalidValueCountError();
        }
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        context_ = context;
    };

    std::unique_ptr<RmRecord> Next() override {
        // Make record buffer
        RmRecord rec(fh_->get_file_hdr().record_size);
        for (size_t i = 0; i < values_.size(); i++) {
            auto &col = tab_.cols[i];
            auto &val = values_[i];
            // int字面量插入float列时自动提升
            if (col.type == TYPE_FLOAT && val.type == TYPE_INT) {
                val.set_float(static_cast<float>(val.int_val));
            }
            if (col.type != val.type) {
                throw IncompatibleTypeError(coltype2str(col.type), coltype2str(val.type));
            }
            val.init_raw(col.len);
            memcpy(rec.data + col.offset, val.raw->data, col.len);
        }
        // 唯一性检查：先确认所有索引上均不存在相同的key
        for(size_t i = 0; i < tab_.indexes.size(); ++i) {
            auto& index = tab_.indexes[i];
            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
            std::vector<char> key(index.col_tot_len);
            int offset = 0;
            for(size_t j = 0; j < (size_t)index.col_num; ++j) {
                memcpy(key.data() + offset, rec.data + index.cols[j].offset, index.cols[j].len);
                offset += index.cols[j].len;
            }
            if (ih->get_value(key.data(), nullptr, context_->txn_)) {
                throw InternalError("unique index violation: duplicate key");
            }
        }
        // SS2PL：插入前取表IX（非MVCC路径）
        bool locking = context_ != nullptr && context_->txn_ != nullptr && context_->lock_mgr_ != nullptr &&
                       !context_->txn_->is_mvcc();
        if (locking) {
            context_->lock_mgr_->lock_IX_on_table(context_->txn_, fh_->GetFd());
        }
        // Insert into record file
        rid_ = fh_->insert_record(rec.data, context_);
        // 新行立即加X锁（持有到提交，阻止其他事务读到未提交插入；
        // insert_record与加锁之间存在极窄的可见窗口，见优化方案§6.3）
        if (locking) {
            context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid_, fh_->GetFd());
        }

        // WAL：写insert日志（事务的首条写日志前补写begin日志）
        if (context_ != nullptr && context_->txn_ != nullptr && context_->log_mgr_ != nullptr) {
            auto *txn = context_->txn_;
            if (txn->get_prev_lsn() == INVALID_LSN) {
                BeginLogRecord begin_log(txn->get_transaction_id());
                txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&begin_log));
            }
            InsertLogRecord insert_log(txn->get_transaction_id(), rec, rid_, tab_name_);
            insert_log.prev_lsn_ = txn->get_prev_lsn();
            txn->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(&insert_log));
        }

        // 记录到事务写集，用于回滚
        if (context_ != nullptr && context_->txn_ != nullptr) {
            auto *write_record = new WriteRecord(WType::INSERT_TUPLE, tab_name_, rid_);
            context_->txn_->append_write_record(write_record);
        }

        // Insert into index
        for(size_t i = 0; i < tab_.indexes.size(); ++i) {
            auto& index = tab_.indexes[i];
            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
            std::vector<char> key(index.col_tot_len);
            int offset = 0;
            for(size_t j = 0; j < (size_t)index.col_num; ++j) {
                memcpy(key.data() + offset, rec.data + index.cols[j].offset, index.cols[j].len);
                offset += index.cols[j].len;
            }
            ih->insert_entry(key.data(), rid_, context_->txn_);
        }
        // MVCC：写入未提交的新版本；SER还需检测其他事务的读依赖
        if (context_ != nullptr && context_->txn_ != nullptr && context_->txn_mgr_ != nullptr &&
            context_->txn_->is_mvcc()) {
            context_->txn_mgr_->mvcc_put_version(tab_name_, rid_, context_->txn_, false, rec.data, rec.size);
            if (context_->txn_->get_isolation_level() == IsolationLevel::SERIALIZABLE) {
                context_->txn_mgr_->ssi_check_write(tab_name_, rid_, nullptr, rec.data, context_->txn_);
            }
        }
        return nullptr;
    }
    Rid &rid() override { return rid_; }
};