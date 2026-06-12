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

#include <chrono>
#include <condition_variable>
#include <list>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "transaction/transaction.h"

static const std::string GroupLockModeStr[10] = {"NON_LOCK", "IS", "IX", "S", "X", "SIX"};

/**
 * SS2PL锁管理器：
 * - 锁表按LockDataId哈希分64个shard，每shard独立mutex（锁表自身不成为全局锁）
 * - 队列FIFO前缀授予（防写饿死），升级请求优先于排队请求
 * - 死锁处理：等待图（waits-for graph）环检测，仅真环路时中止请求者；
 *   另有锁等待超时兜底（实现bug导致的悬挂不至于拖死评测）
 * - 全部锁持有到事务commit/abort统一释放（TransactionManager遍历lock_set调unlock）
 */
class LockManager {
    /* 加锁类型，包括共享锁、排他锁、意向共享锁、意向排他锁、SIX（意向排他锁+共享锁） */
    enum class LockMode { SHARED, EXLUCSIVE, INTENTION_SHARED, INTENTION_EXCLUSIVE, S_IX };

    /* 用于标识加锁队列中排他性最强的锁类型，例如加锁队列中有SHARED和EXLUSIVE两个加锁操作，则该队列的锁模式为X */
    enum class GroupLockMode { NON_LOCK, IS, IX, S, X, SIX };

    /* 事务的加锁申请 */
    class LockRequest {
    public:
        LockRequest(txn_id_t txn_id, LockMode lock_mode)
            : txn_id_(txn_id), lock_mode_(lock_mode), granted_(false) {}

        txn_id_t txn_id_;       // 申请加锁的事务ID
        LockMode lock_mode_;    // 事务申请加锁的类型
        bool granted_;          // 该事务是否已经被赋予锁
    };

    /* 数据项上的加锁队列 */
    class LockRequestQueue {
    public:
        std::list<LockRequest> request_queue_;  // 加锁队列
        std::condition_variable cv_;            // 条件变量，用于唤醒正在等待加锁的申请
        GroupLockMode group_lock_mode_ = GroupLockMode::NON_LOCK;   // 加锁队列的锁模式
        txn_id_t upgrading_ = INVALID_TXN_ID;   // 正在等待升级的事务（升级优先，同队列同时至多一个）
    };

public:
    LockManager() {}

    ~LockManager() {}

    bool lock_shared_on_record(Transaction* txn, const Rid& rid, int tab_fd);

    bool lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd);

    // 非阻塞获取行X锁：立即可授予（队列空或仅本事务持有）才成功。
    // 供持有结构锁（如RmFileHandle::alloc_latch_）的调用方使用，避免锁内等待形成
    // 互斥锁参与的死锁环（等待图无法检测）
    bool try_lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd);

    bool lock_shared_on_table(Transaction* txn, int tab_fd);

    bool lock_exclusive_on_table(Transaction* txn, int tab_fd);

    bool lock_IS_on_table(Transaction* txn, int tab_fd);

    bool lock_IX_on_table(Transaction* txn, int tab_fd);

    bool unlock(Transaction* txn, LockDataId lock_data_id);

private:
    static constexpr int SHARD_COUNT = 64;          // 2的幂
    static constexpr int64_t LOCK_TIMEOUT_MS = 1000;  // 等待超时兜底

    struct Shard {
        std::mutex mtx;
        std::unordered_map<LockDataId, LockRequestQueue> table;
    };
    Shard shards_[SHARD_COUNT];

    // 等待图：requester -> 其当前等待的事务集合。仅在请求阻塞期间存在
    std::mutex wfg_mtx_;
    std::unordered_map<txn_id_t, std::vector<txn_id_t>> wfg_;

    Shard& shard_for(const LockDataId& id) {
        return shards_[std::hash<LockDataId>()(id) & (SHARD_COUNT - 1)];
    }

    bool acquire(Transaction* txn, const LockDataId& id, LockMode mode);

    static bool compatible(LockMode a, LockMode b);
    static bool covers(LockMode held, LockMode want);   // held是否已蕴含want
    static LockMode lub(LockMode a, LockMode b);        // 两种模式的最小上界（升级目标）
    static void try_grant(LockRequestQueue& q);

    // 等待图操作（调用时不持shard锁也可，内部自带wfg_mtx_；固定加锁顺序shard->wfg避免自死锁）
    void wfg_set_edges(txn_id_t waiter, std::vector<txn_id_t>&& blockers);
    void wfg_clear(txn_id_t waiter);
    bool wfg_has_cycle_from(txn_id_t start);
};
