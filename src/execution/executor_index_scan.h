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

#include <limits>

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"

class IndexScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;                      // 表名称
    TabMeta tab_;                               // 表的元数据
    std::vector<Condition> conds_;              // 扫描条件
    RmFileHandle *fh_;                          // 表的数据文件句柄
    std::vector<ColMeta> cols_;                 // 需要读取的字段
    size_t len_;                                // 选取出来的一条记录的长度
    std::vector<Condition> fed_conds_;          // 扫描条件，和conds_字段相同

    std::vector<std::string> index_col_names_;  // index scan涉及到的索引包含的字段
    IndexMeta index_meta_;                      // index scan涉及到的索引元数据

    Rid rid_;
    std::vector<Rid> rids_;   // beginTuple时在单次树闩内快照收集的区间rid（见range_scan_collect）
    size_t pos_ = 0;          // rids_中的当前位置
    bool ended_ = false;
    std::unique_ptr<RmRecord> cur_rec_;  // 当前位置的（MVCC可见版本）记录
    RmRecord scan_buf_;                  // 扫描复用缓冲（get_record_into目标，免每行堆分配）

    ScanLockHint lock_hint_;
    bool locking_ = false;  // 本扫描是否走SS2PL加锁路径（非MVCC且有事务上下文）
    bool lock_x_ = false;   // 命中行加X锁（DML收集扫描，或显式事务内唯一点查的保守X）

    SmManager *sm_manager_;

   public:
    IndexScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, std::vector<std::string> index_col_names,
                    Context *context, ScanLockHint lock_hint = ScanLockHint::SELECT_S) {
        sm_manager_ = sm_manager;
        context_ = context;
        tab_name_ = std::move(tab_name);
        tab_ = sm_manager_->db_.get_table(tab_name_);
        conds_ = std::move(conds);
        // index_no_ = index_no;
        index_col_names_ = index_col_names;
        index_meta_ = *(tab_.get_index_meta(index_col_names_));
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab_.cols;
        len_ = cols_.back().offset + cols_.back().len;
        std::map<CompOp, CompOp> swap_op = {
            {OP_EQ, OP_EQ}, {OP_NE, OP_NE}, {OP_LT, OP_GT}, {OP_GT, OP_LT}, {OP_LE, OP_GE}, {OP_GE, OP_LE},
        };

        for (auto &cond : conds_) {
            if (cond.lhs_col.tab_name != tab_name_) {
                // lhs is on other table, now rhs must be on this table
                assert(!cond.is_rhs_val && cond.rhs_col.tab_name == tab_name_);
                // swap lhs and rhs
                std::swap(cond.lhs_col, cond.rhs_col);
                cond.op = swap_op.at(cond.op);
            }
        }
        fed_conds_ = conds_;
        bind_conds(cols_, fed_conds_);

        lock_hint_ = lock_hint;
        locking_ = context_ != nullptr && context_->txn_ != nullptr && context_->lock_mgr_ != nullptr &&
                   !context_->txn_->is_mvcc() &&
                   context_->txn_->get_isolation_level() != IsolationLevel::READ_UNCOMMITTED;
        if (lock_hint_ == ScanLockHint::DML_X) {
            lock_x_ = true;
        } else if (lock_hint_ == ScanLockHint::SELECT_POINT_X && locking_ && context_->txn_->get_txn_mode()) {
            // 保守X锁启发式：显式事务内单表SELECT的索引扫描输出行直接取X，消灭S→X升级死锁窗口。
            // TPC-C显式事务内的索引读全部是写前读（点查RMW如d_next_o_id/c_balance，
            // 范围读如delivery的min(no_o_id)→delete、sum(ol_amount)→update）；
            // 连接子树（如new_order的customer×warehouse只读join）仍走S，不伤读并发
            lock_x_ = true;
        }
    }

    void beginTuple() override {
        // SER事务的SELECT记录谓词读（空结果也记录）
        if (is_ser_select()) {
            context_->txn_mgr_->ssi_record_predicate(tab_name_, fed_conds_, context_->txn_);
        }
        if (locking_) {
            if (lock_hint_ == ScanLockHint::DML_X) {
                context_->lock_mgr_->lock_IX_on_table(context_->txn_, fh_->GetFd());
            } else {
                context_->lock_mgr_->lock_IS_on_table(context_->txn_, fh_->GetFd());
            }
        }
        auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index_meta_.cols)).get();
        // 构造扫描区间的上下界key（最左前缀匹配：等值条件向后延伸，遇到第一个范围条件后停止）
        std::vector<char> lower_key(index_meta_.col_tot_len);
        std::vector<char> upper_key(index_meta_.col_tot_len);
        int offset = 0;
        bool lower_strict = false;  // 下界是否为严格大于
        bool upper_strict = false;  // 上界是否为严格小于
        bool stopped = false;       // 是否已遇到范围条件
        for (auto &col : index_meta_.cols) {
            if (!stopped) {
                // 等值条件
                const Condition *eq_cond = nullptr;
                for (auto &cond : fed_conds_) {
                    if (cond.is_rhs_val && cond.op == OP_EQ && cond.lhs_col.col_name == col.name &&
                        cond.rhs_val.type == col.type) {
                        eq_cond = &cond;
                        break;
                    }
                }
                if (eq_cond != nullptr) {
                    memcpy(lower_key.data() + offset, eq_cond->rhs_val.raw->data, col.len);
                    memcpy(upper_key.data() + offset, eq_cond->rhs_val.raw->data, col.len);
                    offset += col.len;
                    continue;
                }
                // 范围条件（同列可能有多个，取最紧的界）
                bool has_lower = false, has_upper = false;
                for (auto &cond : fed_conds_) {
                    if (!cond.is_rhs_val || cond.lhs_col.col_name != col.name ||
                        cond.rhs_val.type != col.type || cond.op == OP_EQ || cond.op == OP_NE) {
                        continue;
                    }
                    const char *val = cond.rhs_val.raw->data;
                    if (cond.op == OP_GT || cond.op == OP_GE) {
                        bool strict = (cond.op == OP_GT);
                        int cmp = has_lower ? ix_compare(val, lower_key.data() + offset, col.type, col.len) : 1;
                        if (!has_lower || cmp > 0 || (cmp == 0 && strict)) {
                            memcpy(lower_key.data() + offset, val, col.len);
                            lower_strict = strict;
                            has_lower = true;
                        }
                    } else {  // OP_LT / OP_LE
                        bool strict = (cond.op == OP_LT);
                        int cmp = has_upper ? ix_compare(val, upper_key.data() + offset, col.type, col.len) : -1;
                        if (!has_upper || cmp < 0 || (cmp == 0 && strict)) {
                            memcpy(upper_key.data() + offset, val, col.len);
                            upper_strict = strict;
                            has_upper = true;
                        }
                    }
                }
                if (!has_lower) {
                    fill_extreme(lower_key.data() + offset, col.type, col.len, false);
                }
                if (!has_upper) {
                    fill_extreme(upper_key.data() + offset, col.type, col.len, true);
                }
                offset += col.len;
                stopped = true;
            } else {
                // 已确定范围条件后的列：下界后缀方向取决于下界是否严格，上界同理
                fill_extreme(lower_key.data() + offset, col.type, col.len, lower_strict);
                fill_extreme(upper_key.data() + offset, col.type, col.len, !upper_strict);
                offset += col.len;
            }
        }
        // 扫描区间：[begin, end)，单次树闩内快照收集（杜绝迭代器在并发树变形下漂移）
        rids_.clear();
        pos_ = 0;
        ended_ = false;
        ih->range_scan_collect(lower_key.data(), lower_strict, upper_key.data(), upper_strict, &rids_);
        find_next_match();
    }

    void nextTuple() override {
        if (ended_) {
            return;
        }
        pos_++;
        find_next_match();
    }

    std::unique_ptr<RmRecord> Next() override {
        if (cur_rec_ != nullptr) {
            return std::make_unique<RmRecord>(*cur_rec_);
        }
        return fh_->get_record(rid_, context_);
    }

    bool is_end() const override { return ended_; }

    size_t tupleLen() const override { return len_; }

    const std::vector<ColMeta> &cols() const override { return cols_; }

    std::string getType() override { return "IndexScanExecutor"; }

    std::string tab_name() const { return tab_name_; }

    const IndexMeta &index_meta() const { return index_meta_; }

    // INLJ运行时绑定：把引用外表列的连接条件物化为以外表当前行取值的值条件
    void feed(const std::vector<ColMeta> &outer_cols, const RmRecord *outer_rec) override {
        fed_conds_ = conds_;
        for (auto &cond : fed_conds_) {
            if (cond.is_rhs_val || cond.rhs_col.tab_name == tab_name_) {
                continue;
            }
            auto outer_col = get_col(outer_cols, cond.rhs_col);
            Value val;
            val.type = outer_col->type;
            if (outer_col->type == TYPE_INT) {
                val.int_val = *(const int *)(outer_rec->data + outer_col->offset);
            } else if (outer_col->type == TYPE_FLOAT) {
                val.float_val = *(const float *)(outer_rec->data + outer_col->offset);
            } else {
                val.str_val = std::string(outer_rec->data + outer_col->offset, outer_col->len);
            }
            val.raw = std::make_shared<RmRecord>(outer_col->len, outer_rec->data + outer_col->offset);
            cond.is_rhs_val = true;
            cond.rhs_val = val;
        }
        bind_conds(cols_, fed_conds_);
    }

    Rid &rid() override { return rid_; }

   private:
    // 填充某一列的极值，is_max为true时填充最大值，否则填充最小值
    static void fill_extreme(char *dst, ColType type, int len, bool is_max) {
        if (type == TYPE_INT) {
            *(int *)dst = is_max ? INT32_MAX : INT32_MIN;
        } else if (type == TYPE_FLOAT) {
            *(float *)dst = is_max ? std::numeric_limits<float>::max() : std::numeric_limits<float>::lowest();
        } else {
            memset(dst, is_max ? 0xFF : 0x00, len);
        }
    }

    // 当前事务是否走MVCC读路径
    bool is_mvcc() const {
        return context_ != nullptr && context_->txn_ != nullptr && context_->txn_mgr_ != nullptr &&
               context_->txn_->is_mvcc();
    }

    // 当前语句是否为SER事务的SELECT
    bool is_ser_select() const {
        return is_mvcc() && context_->record_ssi_reads_ &&
               context_->txn_->get_isolation_level() == IsolationLevel::SERIALIZABLE;
    }

    // 从当前扫描位置开始（含当前位置）找到第一条满足全部谓词条件的记录。
    // 非匹配行经复用缓冲scan_buf_读取与求值（零堆分配），仅命中行物化一次
    void find_next_match() {
        bool mvcc = is_mvcc();
        bool ser_select = is_ser_select();
        while (pos_ < rids_.size()) {
            rid_ = rids_[pos_];
            if (locking_ && context_->txn_->is_ghost(fh_->GetFd(), rid_)) {
                pos_++;  // 本事务延迟删除的幽灵行
                continue;
            }
            if (!fh_->get_record_into(rid_, &scan_buf_)) {
                pos_++;  // 快照后被并发事务删除并释放的行
                continue;
            }
            scanned_rows_++;
            if (mvcc) {
                if (ser_select) {
                    context_->txn_mgr_->ssi_check_read(tab_name_, rid_, fed_conds_, context_->txn_);
                }
                auto visible = context_->txn_mgr_->mvcc_resolve(tab_name_, rid_, &scan_buf_, context_->txn_);
                if (visible == nullptr) {
                    pos_++;
                    continue;
                }
                auto rec = std::make_unique<RmRecord>(visible->size, visible->data);
                if (use_bound_conds_ ? eval_bound(rec.get()) : eval_conds(cols_, fed_conds_, rec.get())) {
                    if (ser_select) {
                        context_->txn_mgr_->ssi_record_read(tab_name_, rid_, context_->txn_);
                    }
                    cur_rec_ = std::move(rec);
                    emitted_rows_++;
                    return;
                }
                pos_++;
                continue;
            }
            if (use_bound_conds_ ? eval_bound(&scan_buf_) : eval_conds(cols_, fed_conds_, &scan_buf_)) {
                if (locking_) {
                    // SS2PL：锁定命中行，拿到锁后重读重验证（等待锁期间行可能已被并发事务修改或删除）
                    if (lock_x_) {
                        context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid_, fh_->GetFd());
                    } else {
                        context_->lock_mgr_->lock_shared_on_record(context_->txn_, rid_, fh_->GetFd());
                    }
                    if (!fh_->get_record_into(rid_, &scan_buf_)) {
                        pos_++;
                        continue;
                    }
                    if (!(use_bound_conds_ ? eval_bound(&scan_buf_) : eval_conds(cols_, fed_conds_, &scan_buf_))) {
                        pos_++;
                        continue;
                    }
                }
                cur_rec_ = std::make_unique<RmRecord>(scan_buf_);
                emitted_rows_++;
                return;
            }
            pos_++;
        }
        ended_ = true;
    }

    // 是否为唯一索引全列等值点查（每个索引列都有静态等值条件绑定）
    bool is_unique_point_query() const {
        for (auto &col : index_meta_.cols) {
            bool bound = false;
            for (auto &cond : conds_) {
                if (cond.is_rhs_val && cond.op == OP_EQ && cond.lhs_col.col_name == col.name &&
                    cond.rhs_val.type == col.type) {
                    bound = true;
                    break;
                }
            }
            if (!bound) return false;
        }
        return true;
    }
};