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

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <shared_mutex>
#include <unordered_map>

#include "transaction.h"
#include "watermark.h"
#include "recovery/log_manager.h"
#include "concurrency/lock_manager.h"
#include "system/sm_manager.h"
#include "common/exception.h"

/* 系统采用的并发控制算法，当前题目中要求两阶段封锁并发控制算法 */
enum class ConcurrencyMode { TWO_PHASE_LOCKING = 0, BASIC_TO, MVCC };

/// 版本链中的第一个撤销链接，将表堆元组链接到撤销日志。
struct VersionUndoLink {
    /** 版本链中的下一个版本。 */
    UndoLink prev_;
    bool in_progress_{false};

    friend auto operator==(const VersionUndoLink &a, const VersionUndoLink &b) {
        return a.prev_ == b.prev_ && a.in_progress_ == b.in_progress_;
    }

    friend auto operator!=(const VersionUndoLink &a, const VersionUndoLink &b) { return !(a == b); }

    inline static std::optional<VersionUndoLink> FromOptionalUndoLink(std::optional<UndoLink> undo_link) {
        if (undo_link.has_value()) {
            return VersionUndoLink{*undo_link};
        }
        return std::nullopt;
    }
};

class TransactionManager{
public:
    explicit TransactionManager(LockManager *lock_manager, SmManager *sm_manager,
                             ConcurrencyMode concurrency_mode = ConcurrencyMode::TWO_PHASE_LOCKING) {
        sm_manager_ = sm_manager;
        lock_manager_ = lock_manager;
        concurrency_mode_ = concurrency_mode;
    }
    
    ~TransactionManager() = default;

    Transaction* begin(Transaction* txn, LogManager* log_manager);

    // 静态检查点quiesce屏障：挡住新事务并等待活跃事务（除自身）排空/恢复
    void quiesce_begin(Transaction* self);
    void quiesce_end();

    void commit(Transaction* txn, LogManager* log_manager);

    void abort(Transaction* txn, LogManager* log_manager);

    ConcurrencyMode get_concurrency_mode() { return concurrency_mode_; }

    void set_concurrency_mode(ConcurrencyMode concurrency_mode) { concurrency_mode_ = concurrency_mode; }

    LockManager* get_lock_manager() { return lock_manager_; }

    /**
     * @description: 获取事务ID为txn_id的事务对象
     * @return {Transaction*} 事务对象的指针
     * @param {txn_id_t} txn_id 事务ID
     */    
    Transaction* get_transaction(txn_id_t txn_id) {
        if(txn_id == INVALID_TXN_ID) return nullptr;
        
        std::unique_lock<std::mutex> lock(latch_);
        assert(TransactionManager::txn_map.find(txn_id) != TransactionManager::txn_map.end());
        auto *res = TransactionManager::txn_map[txn_id];
        lock.unlock();
        assert(res != nullptr);
        assert(res->get_thread_id() == std::this_thread::get_id());

        return res;
    }

    static std::unordered_map<txn_id_t, Transaction *> txn_map;     // 全局事务表，存放事务ID与事务对象的映射关系
    std::shared_mutex txn_map_mutex_;

    /** ------------------------MVCC版本链与SSI（题目九）------------------------------------------*/

    // 一条记录的一个版本
    struct VersionEntry {
        timestamp_t commit_ts;  // 提交时间戳；未提交版本为INVALID_TS
        txn_id_t writer;        // 写该版本的事务
        bool is_deleted;        // 删除标记
        std::string data;       // 该版本的记录数据
    };
    using VersionKey = std::pair<std::string, std::pair<int, int>>;  // (表名, (page_no, slot_no))

    static VersionKey make_version_key(const std::string &tab, const Rid &rid) {
        return {tab, {rid.page_no, rid.slot_no}};
    }

    // 取得记录对事务可见的版本数据；不可见或已删除返回nullptr。
    // heap_data为堆中的当前数据（无版本链时即基础版本，视为对所有事务可见）。
    std::shared_ptr<RmRecord> mvcc_resolve(const std::string &tab, const Rid &rid,
                                           const RmRecord *heap_rec, Transaction *txn);

    // 写写冲突检测：记录的最新版本被未提交的其他事务修改，或已被本事务快照之后提交的事务修改时，
    // 抛出TransactionAbortException
    void mvcc_check_write_conflict(const std::string &tab, const Rid &rid, Transaction *txn);

    // 写入新版本（同一事务对同一记录的多次写会合并到链头）
    void mvcc_put_version(const std::string &tab, const Rid &rid, Transaction *txn,
                          bool is_deleted, const char *data, int size);

    // 更新/删除已有记录前调用：若该记录还没有版本链，先把写前的旧数据存为基础版本
    //（提交时间戳为0，对所有事务可见），保证旧快照读者仍能读到旧值
    void mvcc_ensure_base(const std::string &tab, const Rid &rid, const char *old_data, int old_size);

    // SER：记录一次记录读
    void ssi_record_read(const std::string &tab, const Rid &rid, Transaction *txn);
    // SER：记录一次谓词读（扫描范围/查询条件，空结果也记录）
    void ssi_record_predicate(const std::string &tab, const std::vector<Condition> &conds, Transaction *txn);
    // SER：读语句检测其他事务的不可见写入，建立 reader(txn)->rw writer 反依赖
    void ssi_check_read(const std::string &tab, const Rid &rid, const std::vector<Condition> &conds,
                        Transaction *txn);
    // SER：写语句检测其他事务的读集/谓词读，建立 reader->rw writer(txn) 反依赖。
    // old_data为写前数据（INSERT为nullptr），new_data为写后数据（DELETE为nullptr）。
    void ssi_check_write(const std::string &tab, const Rid &rid, const char *old_data,
                         const char *new_data, Transaction *txn);
    /** ------------------------以下函数仅可能在MVCC当中使用------------------------------------------*/

    /**
    * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来。
    * 在更新之前，将调用 `check` 函数以确保有效性。
    */
    bool UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                        std::function<bool(std::optional<UndoLink>)> &&check = nullptr);

    /**
     * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来。
     * 在更新之前，将调用 `check` 函数以确保有效性。
     */
    bool UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                           std::function<bool(std::optional<VersionUndoLink>)> &&check = nullptr);

    /** @brief 获取表堆元组的第一个撤销日志。 */
    std::optional<UndoLink> GetUndoLink(Rid rid);

    /** @brief 获取表堆元组的第一个撤销日志。*/
    std::optional<VersionUndoLink> GetVersionLink(Rid rid);

    /** @brief 访问事务撤销日志缓冲区并获取撤销日志。如果事务不存在，返回 nullopt。
     * 如果索引超出范围仍然会抛出异常。 */
    std::optional<UndoLog> GetUndoLogOptional(UndoLink link);

    /** @brief 访问事务撤销日志缓冲区并获取撤销日志。除非访问当前事务缓冲区，
     * 否则应该始终调用此函数以获取撤销日志，而不是手动检索事务 shared_ptr 并访问缓冲区。 */
    UndoLog GetUndoLog(UndoLink link);

    /** @brief 获取系统中的最低读时间戳。 */
    timestamp_t GetWatermark();

    /** @brief 垃圾回收。仅在所有事务都未访问时调用。 */
    void GarbageCollection();

    struct PageVersionInfo {
        std::shared_mutex mutex_;
        /** 存储所有槽的先前版本信息。注意：不要使用 `[x]` 来访问它，因为
         * 即使不存在也会创建新元素。请使用 `find` 来代替。
         */
        std::unordered_map<slot_offset_t, VersionUndoLink> prev_version_;
    };

    /** 保护版本信息 */
    std::shared_mutex version_info_mutex_;
    /** 存储表堆中每个元组的先前版本。 */
    std::unordered_map<page_id_t, std::shared_ptr<PageVersionInfo>> version_info_;


private:
    // 静态检查点：ckpt_gate_独占时新事务的begin被阻塞；active_txns_为未终结事务数
    std::shared_mutex ckpt_gate_;
    std::atomic<int> active_txns_{0};

    // 回滚单条写操作（同时维护索引）
    void rollback_write_record(WriteRecord* write_record, Context* context);

    // MVCC：提交/回滚事务的版本链处理
    void mvcc_commit_versions(Transaction *txn, timestamp_t commit_ts);
    void mvcc_abort_versions(Transaction *txn);
    // SER：版本对事务是否可见
    static bool version_visible(const VersionEntry &entry, Transaction *txn);
    // SER：在表的记录数据上求值条件集（用于谓词读匹配）
    bool eval_conds_on_data(const std::string &tab, const std::vector<Condition> &conds, const char *data);
    // SER：新增rw反依赖边并检测SSI危险结构，形成危险结构时回滚边的owner（当前语句所在事务）
    void ssi_add_edge_and_check(txn_id_t reader, txn_id_t writer, Transaction *current_txn);
    // 清理事务的SSI痕迹（回滚时调用）
    void ssi_erase_txn(txn_id_t txn_id);

    // MVCC状态（粗粒度锁保护，语句级并发足够）
    std::mutex mvcc_latch_;
    std::map<VersionKey, std::deque<VersionEntry>> version_chains_;          // 每条记录的版本链（front最新）
    std::unordered_map<txn_id_t, std::vector<VersionKey>> txn_versions_;     // 事务写过的版本链键
    // SSI读跟踪
    std::unordered_map<txn_id_t, std::set<VersionKey>> txn_read_records_;    // 记录读集
    std::unordered_map<txn_id_t, std::vector<std::pair<std::string, std::vector<Condition>>>> txn_predicates_;  // 谓词读集
    std::set<std::pair<txn_id_t, txn_id_t>> rw_edges_;                       // rw反依赖边 reader->writer

    ConcurrencyMode concurrency_mode_;      // 事务使用的并发控制算法，目前只需要考虑2PL
    std::atomic<txn_id_t> next_txn_id_{0};  // 用于分发事务ID
    std::atomic<timestamp_t> next_timestamp_{0};    // 用于分发事务时间戳
    std::mutex latch_;  // 用于txn_map的并发
    SmManager *sm_manager_;
    LockManager *lock_manager_;

    std::atomic<timestamp_t> last_commit_ts_{0};    // 最后提交的时间戳,仅用于MVCC
    Watermark running_txns_{0};             // 存储所有正在运行事务的读取时间戳，以便于垃圾回收，仅用于MVCC
};