/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "lock_manager.h"

#include <algorithm>
#include <unordered_set>

/* 兼容矩阵（行=已授予，列=申请）：IS/IX/S/X/SIX 标准矩阵 */
bool LockManager::compatible(LockMode a, LockMode b) {
    using M = LockMode;
    switch (a) {
        case M::INTENTION_SHARED:
            return b != M::EXLUCSIVE;
        case M::INTENTION_EXCLUSIVE:
            return b == M::INTENTION_SHARED || b == M::INTENTION_EXCLUSIVE;
        case M::SHARED:
            return b == M::INTENTION_SHARED || b == M::SHARED;
        case M::S_IX:
            return b == M::INTENTION_SHARED;
        case M::EXLUCSIVE:
            return false;
    }
    return false;
}

/* held是否已蕴含want（无需任何动作） */
bool LockManager::covers(LockMode held, LockMode want) {
    using M = LockMode;
    if (held == want) return true;
    switch (held) {
        case M::EXLUCSIVE: return true;
        case M::S_IX: return want == M::SHARED || want == M::INTENTION_EXCLUSIVE || want == M::INTENTION_SHARED;
        case M::SHARED: return want == M::INTENTION_SHARED;
        case M::INTENTION_EXCLUSIVE: return want == M::INTENTION_SHARED;
        case M::INTENTION_SHARED: return false;
    }
    return false;
}

/* 最小上界：升级目标模式 */
LockManager::LockMode LockManager::lub(LockMode a, LockMode b) {
    using M = LockMode;
    if (a == b) return a;
    if (a == M::EXLUCSIVE || b == M::EXLUCSIVE) return M::EXLUCSIVE;
    auto has = [&](M m) { return a == m || b == m; };
    if (has(M::S_IX)) return M::S_IX;
    if (has(M::SHARED) && has(M::INTENTION_EXCLUSIVE)) return M::S_IX;
    if (has(M::SHARED)) return M::SHARED;            // S + IS
    if (has(M::INTENTION_EXCLUSIVE)) return M::INTENTION_EXCLUSIVE;  // IX + IS
    return M::INTENTION_SHARED;
}

/* FIFO前缀授予：按队列顺序授予与所有已授予请求兼容的请求，遇到第一个不能授予的即停止。
 * 有升级请求挂起时暂停新授予（升级优先）。调用方需持有shard锁 */
void LockManager::try_grant(LockRequestQueue& q) {
    if (q.upgrading_ != INVALID_TXN_ID) return;
    for (auto& r : q.request_queue_) {
        if (r.granted_) continue;
        bool ok = true;
        for (auto& g : q.request_queue_) {
            if (&g != &r && g.granted_ && !compatible(g.lock_mode_, r.lock_mode_)) {
                ok = false;
                break;
            }
        }
        if (!ok) break;
        r.granted_ = true;
    }
}

void LockManager::wfg_set_edges(txn_id_t waiter, std::vector<txn_id_t>&& blockers) {
    std::lock_guard<std::mutex> lk(wfg_mtx_);
    if (blockers.empty()) {
        wfg_.erase(waiter);
    } else {
        wfg_[waiter] = std::move(blockers);
    }
}

void LockManager::wfg_clear(txn_id_t waiter) {
    std::lock_guard<std::mutex> lk(wfg_mtx_);
    wfg_.erase(waiter);
}

/* 从start出发DFS等待图，回到start即为环。图规模=当前阻塞事务数，极小 */
bool LockManager::wfg_has_cycle_from(txn_id_t start) {
    std::lock_guard<std::mutex> lk(wfg_mtx_);
    std::unordered_set<txn_id_t> visited;
    std::vector<txn_id_t> stack;
    auto it0 = wfg_.find(start);
    if (it0 == wfg_.end()) return false;
    for (auto t : it0->second) stack.push_back(t);
    while (!stack.empty()) {
        txn_id_t cur = stack.back();
        stack.pop_back();
        if (cur == start) return true;
        if (!visited.insert(cur).second) continue;
        auto it = wfg_.find(cur);
        if (it == wfg_.end()) continue;
        for (auto t : it->second) stack.push_back(t);
    }
    return false;
}

/**
 * 加锁主路径。返回true表示持有锁（含重入/已蕴含）。
 * 阻塞时维护等待图做环检测，环上中止请求者（抛TransactionAbortException走abort通道）；
 * 等待超时按死锁处理。
 */
bool LockManager::acquire(Transaction* txn, const LockDataId& id, LockMode mode) {
    txn_id_t my_id = txn->get_transaction_id();
    if (txn->get_state() == TransactionState::SHRINKING) {
        throw TransactionAbortException(my_id, AbortReason::LOCK_ON_SHIRINKING);
    }
    if (txn->get_state() == TransactionState::DEFAULT) {
        txn->set_state(TransactionState::GROWING);
    }

    Shard& sh = shard_for(id);
    std::unique_lock<std::mutex> lk(sh.mtx);
    LockRequestQueue& q = sh.table[id];

    // 重入/升级检查
    auto mine = q.request_queue_.end();
    for (auto it = q.request_queue_.begin(); it != q.request_queue_.end(); ++it) {
        if (it->txn_id_ == my_id) {
            mine = it;
            break;
        }
    }
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(LOCK_TIMEOUT_MS);

    if (mine != q.request_queue_.end() && mine->granted_) {
        if (covers(mine->lock_mode_, mode)) {
            return true;
        }
        LockMode target = lub(mine->lock_mode_, mode);
        // 升级路径：等待其他granted持有者全部与target兼容（即冲突者离场）；升级优先于排队请求
        if (q.upgrading_ != INVALID_TXN_ID && q.upgrading_ != my_id) {
            // 同一资源上已有另一个升级等待者：经典升级死锁形态，直接中止本请求者
            throw TransactionAbortException(my_id, AbortReason::UPGRADE_CONFLICT);
        }
        q.upgrading_ = my_id;
        while (true) {
            std::vector<txn_id_t> blockers;
            for (auto& g : q.request_queue_) {
                if (g.txn_id_ != my_id && g.granted_ && !compatible(g.lock_mode_, target)) {
                    blockers.push_back(g.txn_id_);
                }
            }
            if (blockers.empty()) break;
            wfg_set_edges(my_id, std::move(blockers));
            if (wfg_has_cycle_from(my_id)) {
                wfg_clear(my_id);
                q.upgrading_ = INVALID_TXN_ID;
                try_grant(q);
                q.cv_.notify_all();
                throw TransactionAbortException(my_id, AbortReason::DEADLOCK_PREVENTION);
            }
            if (q.cv_.wait_until(lk, deadline) == std::cv_status::timeout) {
                wfg_clear(my_id);
                q.upgrading_ = INVALID_TXN_ID;
                try_grant(q);
                q.cv_.notify_all();
                throw TransactionAbortException(my_id, AbortReason::DEADLOCK_PREVENTION);
            }
        }
        wfg_clear(my_id);
        mine->lock_mode_ = target;
        q.upgrading_ = INVALID_TXN_ID;
        try_grant(q);
        q.cv_.notify_all();
        return true;  // lock_set中已含此id
    }

    // 新请求入队（FIFO尾部）
    q.request_queue_.emplace_back(my_id, mode);
    auto it = std::prev(q.request_queue_.end());
    try_grant(q);
    while (!it->granted_) {
        // 我等待的对象：所有在我之前的请求中，已授予且与我冲突的，以及尚未授予的（FIFO挡在我前面）
        std::vector<txn_id_t> blockers;
        for (auto r = q.request_queue_.begin(); r != it; ++r) {
            if (r->granted_ ? !compatible(r->lock_mode_, mode) : true) {
                blockers.push_back(r->txn_id_);
            }
        }
        if (q.upgrading_ != INVALID_TXN_ID && q.upgrading_ != my_id) {
            blockers.push_back(q.upgrading_);
        }
        wfg_set_edges(my_id, std::move(blockers));
        if (wfg_has_cycle_from(my_id)) {
            wfg_clear(my_id);
            q.request_queue_.erase(it);
            try_grant(q);
            q.cv_.notify_all();
            throw TransactionAbortException(my_id, AbortReason::DEADLOCK_PREVENTION);
        }
        if (q.cv_.wait_until(lk, deadline) == std::cv_status::timeout && !it->granted_) {
            wfg_clear(my_id);
            q.request_queue_.erase(it);
            try_grant(q);
            q.cv_.notify_all();
            throw TransactionAbortException(my_id, AbortReason::DEADLOCK_PREVENTION);
        }
        try_grant(q);
    }
    wfg_clear(my_id);
    txn->get_lock_set()->insert(id);
    return true;
}

bool LockManager::lock_shared_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, rid, LockDataType::RECORD), LockMode::SHARED);
}

bool LockManager::lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, rid, LockDataType::RECORD), LockMode::EXLUCSIVE);
}

bool LockManager::try_lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    txn_id_t my_id = txn->get_transaction_id();
    if (txn->get_state() == TransactionState::DEFAULT) {
        txn->set_state(TransactionState::GROWING);
    }
    LockDataId id(tab_fd, rid, LockDataType::RECORD);
    Shard& sh = shard_for(id);
    std::lock_guard<std::mutex> lk(sh.mtx);
    auto it = sh.table.find(id);
    if (it == sh.table.end()) {
        LockRequestQueue& q = sh.table[id];
        q.request_queue_.emplace_back(my_id, LockMode::EXLUCSIVE);
        q.request_queue_.back().granted_ = true;
        txn->get_lock_set()->insert(id);
        return true;
    }
    LockRequestQueue& q = it->second;
    // 仅本事务的请求时可立即授予/升级；存在任何其他事务的请求则放弃
    for (auto& r : q.request_queue_) {
        if (r.txn_id_ != my_id) {
            return false;
        }
    }
    if (q.upgrading_ != INVALID_TXN_ID && q.upgrading_ != my_id) {
        return false;
    }
    for (auto& r : q.request_queue_) {
        if (r.txn_id_ == my_id && r.granted_) {
            r.lock_mode_ = lub(r.lock_mode_, LockMode::EXLUCSIVE);
            return true;
        }
    }
    q.request_queue_.emplace_back(my_id, LockMode::EXLUCSIVE);
    q.request_queue_.back().granted_ = true;
    txn->get_lock_set()->insert(id);
    return true;
}

bool LockManager::lock_shared_on_table(Transaction* txn, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, LockDataType::TABLE), LockMode::SHARED);
}

bool LockManager::lock_exclusive_on_table(Transaction* txn, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, LockDataType::TABLE), LockMode::EXLUCSIVE);
}

bool LockManager::lock_IS_on_table(Transaction* txn, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, LockDataType::TABLE), LockMode::INTENTION_SHARED);
}

bool LockManager::lock_IX_on_table(Transaction* txn, int tab_fd) {
    return acquire(txn, LockDataId(tab_fd, LockDataType::TABLE), LockMode::INTENTION_EXCLUSIVE);
}

/* 释放事务在某数据项上的锁：移除其请求并推进授予。由commit/abort统一调用 */
bool LockManager::unlock(Transaction* txn, LockDataId lock_data_id) {
    txn_id_t my_id = txn->get_transaction_id();
    Shard& sh = shard_for(lock_data_id);
    std::lock_guard<std::mutex> lk(sh.mtx);
    auto qit = sh.table.find(lock_data_id);
    if (qit == sh.table.end()) {
        return true;
    }
    LockRequestQueue& q = qit->second;
    for (auto it = q.request_queue_.begin(); it != q.request_queue_.end();) {
        if (it->txn_id_ == my_id) {
            it = q.request_queue_.erase(it);
        } else {
            ++it;
        }
    }
    if (q.upgrading_ == my_id) {
        q.upgrading_ = INVALID_TXN_ID;
    }
    if (q.request_queue_.empty()) {
        sh.table.erase(qit);  // 队列空且无等待者（等待者必在队列中），可安全回收
        return true;
    }
    try_grant(q);
    q.cv_.notify_all();
    return true;
}
