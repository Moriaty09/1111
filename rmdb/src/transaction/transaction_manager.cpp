/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "transaction_manager.h"

#include <chrono>
#include <thread>
#include "execution/executor_abstract.h"
#include "record/rm_file_handle.h"
#include "system/sm_manager.h"

std::unordered_map<txn_id_t, Transaction *> TransactionManager::txn_map = {};

/** ------------------------MVCC版本链与SSI（题目九）------------------------------------------*/

std::shared_ptr<RmRecord> TransactionManager::mvcc_resolve(const std::string &tab, const Rid &rid,
                                                           const RmRecord *heap_rec, Transaction *txn) {
    std::scoped_lock lock{mvcc_latch_};
    auto it = version_chains_.find(make_version_key(tab, rid));
    if (it == version_chains_.end() || it->second.empty()) {
        // 无版本链：基础数据，对所有事务可见
        return std::make_shared<RmRecord>(heap_rec->size, heap_rec->data);
    }
    for (auto &entry : it->second) {
        if (version_visible(entry, txn)) {
            if (entry.is_deleted) {
                return nullptr;
            }
            return std::make_shared<RmRecord>((int)entry.data.size(), const_cast<char *>(entry.data.data()));
        }
    }
    // 所有版本都在本事务快照之后产生：记录对本事务不存在
    return nullptr;
}

bool TransactionManager::version_visible(const VersionEntry &entry, Transaction *txn) {
    if (entry.writer == txn->get_transaction_id()) {
        return true;  // 自己的写入始终可见
    }
    return entry.commit_ts != INVALID_TS && entry.commit_ts <= txn->get_start_ts();
}

void TransactionManager::mvcc_check_write_conflict(const std::string &tab, const Rid &rid, Transaction *txn) {
    std::scoped_lock lock{mvcc_latch_};
    auto it = version_chains_.find(make_version_key(tab, rid));
    if (it == version_chains_.end() || it->second.empty()) {
        return;
    }
    auto &head = it->second.front();
    if (head.writer == txn->get_transaction_id()) {
        return;  // 自己写过，可继续写
    }
    if (head.commit_ts == INVALID_TS) {
        // 最新版本由其他未提交事务写入
        throw TransactionAbortException(txn->get_transaction_id(), AbortReason::WRITE_WRITE_CONFLICT);
    }
    if (head.commit_ts > txn->get_start_ts()) {
        // 记录在本事务快照之后被其他事务提交修改
        throw TransactionAbortException(txn->get_transaction_id(), AbortReason::WRITE_WRITE_CONFLICT);
    }
}

void TransactionManager::mvcc_ensure_base(const std::string &tab, const Rid &rid, const char *old_data,
                                          int old_size) {
    std::scoped_lock lock{mvcc_latch_};
    auto &chain = version_chains_[make_version_key(tab, rid)];
    if (chain.empty()) {
        VersionEntry base;
        base.commit_ts = 0;  // 对所有事务可见的基础版本
        base.writer = INVALID_TXN_ID;
        base.is_deleted = false;
        base.data = std::string(old_data, old_size);
        chain.push_back(std::move(base));
    }
}

void TransactionManager::mvcc_put_version(const std::string &tab, const Rid &rid, Transaction *txn,
                                          bool is_deleted, const char *data, int size) {
    std::scoped_lock lock{mvcc_latch_};
    VersionKey key = make_version_key(tab, rid);
    auto &chain = version_chains_[key];
    if (!chain.empty() && chain.front().writer == txn->get_transaction_id() &&
        chain.front().commit_ts == INVALID_TS) {
        // 同一事务对同一记录的多次写合并到链头
        chain.front().is_deleted = is_deleted;
        chain.front().data = is_deleted ? std::string() : std::string(data, size);
        return;
    }
    VersionEntry entry;
    entry.commit_ts = INVALID_TS;
    entry.writer = txn->get_transaction_id();
    entry.is_deleted = is_deleted;
    if (!is_deleted) {
        entry.data = std::string(data, size);
    }
    chain.push_front(std::move(entry));
    txn_versions_[txn->get_transaction_id()].push_back(key);
}

void TransactionManager::mvcc_commit_versions(Transaction *txn, timestamp_t commit_ts) {
    std::scoped_lock lock{mvcc_latch_};
    auto it = txn_versions_.find(txn->get_transaction_id());
    if (it == txn_versions_.end()) {
        return;
    }
    for (auto &key : it->second) {
        auto chain_it = version_chains_.find(key);
        if (chain_it == version_chains_.end()) {
            continue;
        }
        for (auto &entry : chain_it->second) {
            if (entry.writer == txn->get_transaction_id() && entry.commit_ts == INVALID_TS) {
                entry.commit_ts = commit_ts;
            }
        }
    }
    txn_versions_.erase(it);
}

void TransactionManager::mvcc_abort_versions(Transaction *txn) {
    std::scoped_lock lock{mvcc_latch_};
    auto it = txn_versions_.find(txn->get_transaction_id());
    if (it == txn_versions_.end()) {
        return;
    }
    for (auto &key : it->second) {
        auto chain_it = version_chains_.find(key);
        if (chain_it == version_chains_.end()) {
            continue;
        }
        auto &chain = chain_it->second;
        // 移除本事务的未提交版本（合并写入保证至多一个，且位于链头）
        while (!chain.empty() && chain.front().writer == txn->get_transaction_id() &&
               chain.front().commit_ts == INVALID_TS) {
            chain.pop_front();
        }
        if (chain.empty()) {
            version_chains_.erase(chain_it);
        }
    }
    txn_versions_.erase(it);
}

void TransactionManager::ssi_record_read(const std::string &tab, const Rid &rid, Transaction *txn) {
    std::scoped_lock lock{mvcc_latch_};
    txn_read_records_[txn->get_transaction_id()].insert(make_version_key(tab, rid));
}

void TransactionManager::ssi_record_predicate(const std::string &tab, const std::vector<Condition> &conds,
                                              Transaction *txn) {
    std::scoped_lock lock{mvcc_latch_};
    txn_predicates_[txn->get_transaction_id()].emplace_back(tab, conds);
}

bool TransactionManager::eval_conds_on_data(const std::string &tab, const std::vector<Condition> &conds,
                                            const char *data) {
    TabMeta &tab_meta = sm_manager_->db_.get_table(tab);
    for (auto &cond : conds) {
        // 只对本表上的值条件求值（连接条件等无法在单表数据上判定，保守视为匹配）
        if (!cond.is_rhs_val || cond.lhs_col.tab_name != tab) {
            continue;
        }
        auto col = tab_meta.get_col(cond.lhs_col.col_name);
        int cmp = AbstractExecutor::compare_value(data + col->offset, col->type, col->len,
                                                  cond.rhs_val.raw->data, cond.rhs_val.type,
                                                  cond.rhs_val.raw->size);
        if (!AbstractExecutor::op_satisfied(cond.op, cmp)) {
            return false;
        }
    }
    return true;
}

void TransactionManager::ssi_check_read(const std::string &tab, const Rid &rid,
                                        const std::vector<Condition> &conds, Transaction *txn) {
    std::vector<txn_id_t> writers;
    {
        std::scoped_lock lock{mvcc_latch_};
        auto it = version_chains_.find(make_version_key(tab, rid));
        if (it == version_chains_.end()) {
            return;
        }
        auto &chain = it->second;
        for (size_t i = 0; i < chain.size(); i++) {
            auto &entry = chain[i];
            if (version_visible(entry, txn)) {
                break;  // 从此版本开始对本事务可见，不构成不可见写入
            }
            // 该版本是本事务快照不可见的写入：判断它是否会改变本查询结果
            const std::string *check_data = nullptr;
            if (!entry.is_deleted) {
                check_data = &entry.data;
            } else if (i + 1 < chain.size() && !chain[i + 1].is_deleted) {
                // 删除版本：用被删除前的旧数据判断
                check_data = &chain[i + 1].data;
            }
            if (check_data != nullptr && eval_conds_on_data(tab, conds, check_data->data())) {
                writers.push_back(entry.writer);
            }
        }
    }
    for (auto writer : writers) {
        if (writer != txn->get_transaction_id()) {
            ssi_add_edge_and_check(txn->get_transaction_id(), writer, txn);
        }
    }
}

void TransactionManager::ssi_check_write(const std::string &tab, const Rid &rid, const char *old_data,
                                         const char *new_data, Transaction *txn) {
    std::vector<txn_id_t> readers;
    {
        std::scoped_lock lock{mvcc_latch_};
        VersionKey key = make_version_key(tab, rid);
        // 候选读事务 = 有记录读的事务 ∪ 有谓词读的事务
        std::set<txn_id_t> candidate_readers;
        for (auto &entry : txn_read_records_) {
            candidate_readers.insert(entry.first);
        }
        for (auto &entry : txn_predicates_) {
            candidate_readers.insert(entry.first);
        }
        for (txn_id_t reader_id : candidate_readers) {
            if (reader_id == txn->get_transaction_id()) {
                continue;
            }
            // 读事务的快照不包含本次写入（本事务未提交，恒成立）；
            // 已提交的读事务若在本事务开始前就提交，则不与本事务并发，跳过
            Transaction *reader_txn = nullptr;
            {
                auto txn_it = txn_map.find(reader_id);
                if (txn_it != txn_map.end()) {
                    reader_txn = txn_it->second;
                }
            }
            if (reader_txn == nullptr || reader_txn->get_state() == TransactionState::ABORTED) {
                continue;
            }
            if (reader_txn->get_state() == TransactionState::COMMITTED &&
                reader_txn->get_commit_ts() != INVALID_TS &&
                reader_txn->get_commit_ts() <= txn->get_start_ts()) {
                continue;
            }
            bool hit = false;
            auto read_it = txn_read_records_.find(reader_id);
            if (read_it != txn_read_records_.end() && read_it->second.count(key) > 0) {
                hit = true;
            }
            if (!hit) {
                // 谓词读匹配：INSERT检查新记录，DELETE检查旧记录，UPDATE检查新旧记录
                auto pred_it = txn_predicates_.find(reader_id);
                if (pred_it != txn_predicates_.end()) {
                    for (auto &pred : pred_it->second) {
                        if (pred.first != tab) {
                            continue;
                        }
                        if ((old_data != nullptr && eval_conds_on_data(tab, pred.second, old_data)) ||
                            (new_data != nullptr && eval_conds_on_data(tab, pred.second, new_data))) {
                            hit = true;
                            break;
                        }
                    }
                }
            }
            if (hit) {
                readers.push_back(reader_id);
            }
        }
    }
    for (auto reader : readers) {
        ssi_add_edge_and_check(reader, txn->get_transaction_id(), txn);
    }
}

void TransactionManager::ssi_add_edge_and_check(txn_id_t reader, txn_id_t writer, Transaction *current_txn) {
    std::scoped_lock lock{mvcc_latch_};
    if (reader == writer) {
        return;
    }
    rw_edges_.insert({reader, writer});
    // 危险结构：Tin ->rw Tpivot ->rw Tout，且 Tin==Tout 或 Tout 先于 Tin 提交
    auto is_committed = [&](txn_id_t id) {
        auto it = txn_map.find(id);
        return it != txn_map.end() && it->second->get_state() == TransactionState::COMMITTED;
    };
    bool dangerous = false;
    // 新边作为 Tin->Tpivot：找 Tpivot(writer) 的出边 writer->out
    for (auto &edge : rw_edges_) {
        if (edge.first != writer) {
            continue;
        }
        txn_id_t out = edge.second;
        if (out == reader || is_committed(out)) {
            dangerous = true;
            break;
        }
    }
    // 新边作为 Tpivot->Tout：找 Tpivot(reader) 的入边 in->reader
    if (!dangerous) {
        for (auto &edge : rw_edges_) {
            if (edge.second != reader) {
                continue;
            }
            txn_id_t in = edge.first;
            if (in == writer || is_committed(writer)) {
                dangerous = true;
                break;
            }
        }
    }
    if (dangerous) {
        // 固定回滚当前语句所在事务
        throw TransactionAbortException(current_txn->get_transaction_id(),
                                        AbortReason::SSI_DANGEROUS_STRUCTURE);
    }
}

void TransactionManager::ssi_erase_txn(txn_id_t txn_id) {
    std::scoped_lock lock{mvcc_latch_};
    txn_read_records_.erase(txn_id);
    txn_predicates_.erase(txn_id);
    for (auto it = rw_edges_.begin(); it != rw_edges_.end();) {
        if (it->first == txn_id || it->second == txn_id) {
            it = rw_edges_.erase(it);
        } else {
            ++it;
        }
    }
}

/**
 * @description: 事务的开始方法
 * @return {Transaction*} 开始事务的指针
 * @param {Transaction*} txn 事务指针，空指针代表需要创建新事务，否则开始已有事务
 * @param {LogManager*} log_manager 日志管理器指针
 */
Transaction * TransactionManager::begin(Transaction* txn, LogManager* log_manager) {
    // 1. 判断传入事务参数是否为空指针
    if (txn == nullptr) {
        // 2. 如果为空指针，创建新事务
        // 默认为READ_COMMITTED（传统执行路径）；通过SET TRANSACTION ISOLATION LEVEL
        // 显式设置SNAPSHOT_ISOLATION/SERIALIZABLE后才走MVCC路径
        txn = new Transaction(next_txn_id_++, IsolationLevel::READ_COMMITTED);
        txn->set_start_ts(next_timestamp_++);
    }
    // 3. 把开始事务加入到全局事务表中。
    // ckpt_gate_共享段：静态检查点quiesce期间新事务在此排队
    {
        std::shared_lock<std::shared_mutex> gate(ckpt_gate_);
        active_txns_.fetch_add(1);
    }
    {
        std::unique_lock<std::mutex> lock(latch_);
        txn_map[txn->get_transaction_id()] = txn;
    }
    // 4. 返回当前事务指针
    return txn;
}

/**
 * 静态检查点quiesce：独占ckpt_gate_使新事务的begin阻塞，
 * 然后等待活跃事务（除发起检查点语句自身的事务）全部终结。
 * 调用方完成检查点后必须调quiesce_end()放行
 */
void TransactionManager::quiesce_begin(Transaction* self) {
    ckpt_gate_.lock();
    int self_active = 0;
    if (self != nullptr && self->get_state() != TransactionState::COMMITTED &&
        self->get_state() != TransactionState::ABORTED) {
        self_active = 1;
    }
    while (active_txns_.load() > self_active) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void TransactionManager::quiesce_end() {
    ckpt_gate_.unlock();
}

/**
 * @description: 事务的提交方法
 * @param {Transaction*} txn 需要提交的事务
 * @param {LogManager*} log_manager 日志管理器指针
 */
void TransactionManager::commit(Transaction* txn, LogManager* log_manager) {
    if (txn == nullptr) {
        return;
    }
    // 已终结的事务（如语句因死锁被abort后，语句尾部的自动提交）直接忽略：
    // 否则会给已中止事务追加commit日志，恢复时被误判为已提交
    if (txn->get_state() == TransactionState::COMMITTED || txn->get_state() == TransactionState::ABORTED) {
        return;
    }
    // MVCC：分配提交时间戳并把本事务的版本标记为已提交
    if (txn->is_mvcc()) {
        timestamp_t commit_ts = next_timestamp_++;
        txn->set_commit_ts(commit_ts);
        mvcc_commit_versions(txn, commit_ts);
        // SER事务的读写集与rw边保留，供其他并发事务做危险结构检测
    }
    // 1. 如果存在未提交的写操作，提交所有的写操作（清空写集），收集延迟删除的槽位
    auto write_set = txn->get_write_set();
    std::vector<std::pair<RmFileHandle *, Rid>> ghost_slots;
    while (!write_set->empty()) {
        WriteRecord *wr = write_set->back();
        if (wr->GetWriteType() == WType::DELETE_TUPLE && !txn->is_mvcc()) {
            auto fh_it = sm_manager_->fhs_.find(wr->GetTableName());
            if (fh_it != sm_manager_->fhs_.end()) {
                ghost_slots.emplace_back(fh_it->second.get(), wr->GetRid());
            }
        }
        delete wr;
        write_set->pop_back();
    }
    // 2. 把事务日志刷入磁盘中（只对写过日志的事务记录commit并刷盘）。
    // 必须先于锁释放：放锁后其他事务立即可读本事务的写，若其先于本事务把
    // 自己的commit日志刷下而崩溃恰好截断在两者之间，会出现"依赖未提交数据的已提交事务"
    if (log_manager != nullptr && txn->get_prev_lsn() != INVALID_LSN) {
        CommitLogRecord commit_log(txn->get_transaction_id());
        commit_log.prev_lsn_ = txn->get_prev_lsn();
        txn->set_prev_lsn(log_manager->add_log_to_buffer(&commit_log));
        log_manager->group_commit_flush(txn->get_prev_lsn());
    }
    // 3. 释放延迟删除的槽位，然后立刻释放所有锁。
    // 顺序约束（两侧都不能换）：
    // - free必须在unlock之前：等在该行X锁上的读者醒来重验证时槽位必须已空，否则会读到
    //   已提交删除的残留字节；
    // - free必须在组提交刷盘之后、紧贴unlock：槽位空出后插入者可能立即选中它并在
    //   alloc_latch_内等待该行X锁，这个等待窗口必须是微秒级（曾因free与unlock之间
    //   隔着组提交等待，插入者持alloc_latch_吃满锁超时形成全表插入车队）
    auto lock_set = txn->get_lock_set();
    for (auto &gs : ghost_slots) {
        gs.first->free_slot(gs.second);
    }
    for (auto &lock_data_id : *lock_set) {
        lock_manager_->unlock(txn, lock_data_id);
    }
    lock_set->clear();
    // 5. 更新事务状态
    txn->clear_ghosts();
    txn->set_state(TransactionState::COMMITTED);
    active_txns_.fetch_sub(1);
}

/**
 * @description: 事务的终止（回滚）方法
 * @param {Transaction *} txn 需要回滚的事务
 * @param {LogManager} *log_manager 日志管理器指针
 */
void TransactionManager::abort(Transaction * txn, LogManager *log_manager) {
    if (txn == nullptr) {
        return;
    }
    if (txn->get_state() == TransactionState::COMMITTED || txn->get_state() == TransactionState::ABORTED) {
        return;
    }
    // 1. 回滚所有写操作（逆序回滚）
    Context context(lock_manager_, log_manager, txn);
    auto write_set = txn->get_write_set();
    while (!write_set->empty()) {
        auto *write_record = write_set->back();
        write_set->pop_back();
        rollback_write_record(write_record, &context);
        delete write_record;
    }
    // MVCC：移除本事务的未提交版本，清理SSI读写集与rw反依赖
    if (txn->is_mvcc()) {
        mvcc_abort_versions(txn);
        ssi_erase_txn(txn->get_transaction_id());
    }
    // 2. 释放所有锁
    auto lock_set = txn->get_lock_set();
    for (auto &lock_data_id : *lock_set) {
        lock_manager_->unlock(txn, lock_data_id);
    }
    // 3. 清空事务相关资源，eg.锁集
    lock_set->clear();
    // 4. 把事务日志刷入磁盘中（只对写过日志的事务记录abort并刷盘）
    if (log_manager != nullptr && txn->get_prev_lsn() != INVALID_LSN) {
        AbortLogRecord abort_log(txn->get_transaction_id());
        abort_log.prev_lsn_ = txn->get_prev_lsn();
        txn->set_prev_lsn(log_manager->add_log_to_buffer(&abort_log));
        log_manager->group_commit_flush(txn->get_prev_lsn());
    }
    // 5. 更新事务状态
    txn->clear_ghosts();
    txn->set_state(TransactionState::ABORTED);
    active_txns_.fetch_sub(1);
}

/**
 * @description: 回滚单条写操作，同时维护表上的索引
 * @param {WriteRecord*} write_record 要回滚的写记录
 * @param {Context*} context 上下文
 */
void TransactionManager::rollback_write_record(WriteRecord* write_record, Context* context) {
    auto &tab_name = write_record->GetTableName();
    TabMeta &tab = sm_manager_->db_.get_table(tab_name);
    auto fh = sm_manager_->fhs_.at(tab_name).get();
    Rid rid = write_record->GetRid();

    // 根据记录内容构造索引键
    auto build_key = [&](const IndexMeta &index, const char *rec_data, char *key) {
        int offset = 0;
        for (size_t i = 0; i < (size_t)index.col_num; ++i) {
            memcpy(key + offset, rec_data + index.cols[i].offset, index.cols[i].len);
            offset += index.cols[i].len;
        }
    };

    switch (write_record->GetWriteType()) {
        case WType::INSERT_TUPLE: {
            // 回滚插入：删除索引条目和记录。
            // 必须走free_slot立即物理释放——若走delete_record会被记为本事务的延迟删除
            // （ghost），而abort后无提交时点来释放槽位，行会永久残留
            auto rec = fh->get_record(rid, context);
            for (auto &index : tab.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name, index.cols)).get();
                std::vector<char> key(index.col_tot_len);
                build_key(index, rec->data, key.data());
                ih->delete_entry(key.data(), context->txn_);
            }
            fh->free_slot(rid);
            break;
        }
        case WType::DELETE_TUPLE: {
            // 回滚删除：把旧记录插回原位置并重建索引条目
            auto &old_rec = write_record->GetRecord();
            fh->insert_record(rid, old_rec.data);
            for (auto &index : tab.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name, index.cols)).get();
                std::vector<char> key(index.col_tot_len);
                build_key(index, old_rec.data, key.data());
                ih->insert_entry(key.data(), rid, context->txn_);
            }
            break;
        }
        case WType::UPDATE_TUPLE: {
            // 回滚更新：索引先删新键再插旧键，然后恢复旧记录
            auto &old_rec = write_record->GetRecord();
            auto cur_rec = fh->get_record(rid, context);
            for (auto &index : tab.indexes) {
                auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name, index.cols)).get();
                std::vector<char> cur_key(index.col_tot_len);
                std::vector<char> old_key(index.col_tot_len);
                build_key(index, cur_rec->data, cur_key.data());
                build_key(index, old_rec.data, old_key.data());
                if (memcmp(cur_key.data(), old_key.data(), index.col_tot_len) != 0) {
                    ih->delete_entry(cur_key.data(), context->txn_);
                    ih->insert_entry(old_key.data(), rid, context->txn_);
                }
            }
            fh->update_record(rid, old_rec.data, context);
            break;
        }
        default:
            throw InternalError("Unexpected WriteRecord type");
    }
}