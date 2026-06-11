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

#include <unordered_map>

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "system/sm.h"

/* 聚合/分组算子：物化子算子的全部元组，按group by列分组并计算聚合值，再用having过滤 */
class AggregationExecutor : public AbstractExecutor {
   private:
    // 单个聚合项的累计状态
    struct AggState {
        bool inited = false;
        double num = 0;       // MAX/MIN的当前极值
        double sum = 0;       // SUM/AVG的累计和
        long long count = 0;  // COUNT/AVG的计数
    };
    // 一个分组的全部状态
    struct GroupState {
        std::unique_ptr<RmRecord> rep_rec;  // 组内第一条记录，用于取分组列的值
        std::vector<AggState> aggs;         // 与agg_items_一一对应
        long long row_count = 0;            // 组内行数（COUNT(*)）
    };

    std::unique_ptr<AbstractExecutor> prev_;
    std::vector<TabCol> sel_cols_;      // 输出列（普通分组列或聚合）
    std::vector<TabCol> group_bys_;     // 分组列
    std::vector<Condition> havings_;    // having条件

    std::vector<TabCol> agg_items_;     // 需要计算的全部聚合项（来自sel_cols_与havings_）
    std::vector<ColMeta> group_metas_;  // 分组列在子节点schema中的元数据
    std::vector<ColMeta> cols_;         // 输出schema
    size_t len_;

    std::vector<std::unique_ptr<RmRecord>> results_;  // 物化的输出行
    size_t pos_;

   public:
    AggregationExecutor(std::unique_ptr<AbstractExecutor> prev, std::vector<TabCol> sel_cols,
                        std::vector<TabCol> group_bys, std::vector<Condition> havings) {
        prev_ = std::move(prev);
        sel_cols_ = std::move(sel_cols);
        group_bys_ = std::move(group_bys);
        havings_ = std::move(havings);
        pos_ = 0;

        auto &prev_cols = prev_->cols();
        for (auto &group_col : group_bys_) {
            group_metas_.push_back(*get_col(prev_cols, group_col));
        }
        // 收集需要计算的聚合项
        for (auto &sel_col : sel_cols_) {
            if (sel_col.agg_type != AGG_NONE) {
                agg_items_.push_back(sel_col);
            }
        }
        for (auto &cond : havings_) {
            if (cond.lhs_col.agg_type != AGG_NONE) {
                agg_items_.push_back(cond.lhs_col);
            }
        }
        // 构造输出schema
        size_t curr_offset = 0;
        for (auto &sel_col : sel_cols_) {
            ColMeta col;
            if (sel_col.agg_type == AGG_NONE) {
                col = *get_col(prev_cols, sel_col);
            } else {
                col.tab_name = sel_col.tab_name;
                if (sel_col.agg_type == AGG_COUNT) {
                    col.type = TYPE_INT;
                    col.len = sizeof(int);
                } else if (sel_col.agg_type == AGG_AVG) {
                    col.type = TYPE_FLOAT;
                    col.len = sizeof(float);
                } else {
                    // MAX/MIN/SUM保持原列类型
                    auto src_col = get_col(prev_cols, sel_col);
                    col.type = src_col->type;
                    col.len = src_col->len;
                }
            }
            col.name = sel_col.alias.empty() ? sel_col.col_name : sel_col.alias;
            col.offset = curr_offset;
            curr_offset += col.len;
            cols_.push_back(col);
        }
        len_ = curr_offset;
    }

    void beginTuple() override {
        results_.clear();
        pos_ = 0;
        auto &prev_cols = prev_->cols();
        // 物化并分组
        std::vector<std::string> group_order;                 // 按出现顺序保存分组键
        std::unordered_map<std::string, GroupState> groups;
        for (prev_->beginTuple(); !prev_->is_end(); prev_->nextTuple()) {
            auto rec = prev_->Next();
            std::string key;
            for (auto &meta : group_metas_) {
                key.append(rec->data + meta.offset, meta.len);
            }
            auto it = groups.find(key);
            if (it == groups.end()) {
                GroupState state;
                state.rep_rec = std::make_unique<RmRecord>(*rec);
                state.aggs.resize(agg_items_.size());
                it = groups.emplace(key, std::move(state)).first;
                group_order.push_back(key);
            }
            GroupState &group = it->second;
            group.row_count++;
            for (size_t i = 0; i < agg_items_.size(); i++) {
                accumulate(group.aggs[i], agg_items_[i], prev_cols, rec.get());
            }
        }
        // 无group by且输入为空时，仍输出一行（如COUNT(*)=0）
        if (group_bys_.empty() && groups.empty()) {
            GroupState state;
            state.aggs.resize(agg_items_.size());
            groups.emplace("", std::move(state));
            group_order.push_back("");
        }
        // 计算输出行（按组的出现顺序）
        for (auto &key : group_order) {
            GroupState &group = groups.at(key);
            if (!eval_havings(group)) {
                continue;
            }
            auto out = std::make_unique<RmRecord>(len_);
            size_t agg_idx = 0;
            for (size_t i = 0; i < sel_cols_.size(); i++) {
                auto &sel_col = sel_cols_[i];
                auto &out_col = cols_[i];
                if (sel_col.agg_type == AGG_NONE) {
                    auto src_col = get_col(prev_->cols(), sel_col);
                    memcpy(out->data + out_col.offset, group.rep_rec->data + src_col->offset, out_col.len);
                } else {
                    write_agg_value(out->data + out_col.offset, out_col, sel_col.agg_type,
                                    group.aggs[agg_idx], group.row_count);
                    agg_idx++;
                }
            }
            results_.push_back(std::move(out));
        }
    }

    void nextTuple() override { pos_++; }

    bool is_end() const override { return pos_ >= results_.size(); }

    size_t tupleLen() const override { return len_; }

    const std::vector<ColMeta> &cols() const override { return cols_; }

    std::string getType() override { return "AggregationExecutor"; }

    AbstractExecutor *get_child(size_t i) override { return i == 0 ? prev_.get() : nullptr; }

    std::unique_ptr<RmRecord> Next() override {
        return std::make_unique<RmRecord>(*results_[pos_]);
    }

    Rid &rid() override { return _abstract_rid; }

   private:
    // 把一条记录累计到某个聚合状态中
    void accumulate(AggState &state, const TabCol &item, const std::vector<ColMeta> &prev_cols, const RmRecord *rec) {
        if (item.agg_type == AGG_COUNT) {
            state.count++;
            return;
        }
        auto col = get_col(prev_cols, item);
        double val = (col->type == TYPE_INT) ? *(const int *)(rec->data + col->offset)
                                             : *(const float *)(rec->data + col->offset);
        switch (item.agg_type) {
            case AGG_MAX:
                if (!state.inited || val > state.num) state.num = val;
                break;
            case AGG_MIN:
                if (!state.inited || val < state.num) state.num = val;
                break;
            case AGG_SUM:
            case AGG_AVG:
                state.sum += val;
                state.count++;
                break;
            default:
                break;
        }
        state.inited = true;
    }

    // 取某个聚合项的数值结果
    static double agg_result(AggFuncType agg_type, const AggState &state) {
        switch (agg_type) {
            case AGG_COUNT: return (double)state.count;
            case AGG_MAX:
            case AGG_MIN: return state.num;
            case AGG_SUM: return state.sum;
            case AGG_AVG: return state.count == 0 ? 0 : state.sum / state.count;
            default: return 0;
        }
    }

    // 把聚合结果写入输出记录
    void write_agg_value(char *dst, const ColMeta &out_col, AggFuncType agg_type,
                         const AggState &state, long long row_count) const {
        double val = agg_result(agg_type, state);
        if (out_col.type == TYPE_INT) {
            *(int *)dst = (int)val;
        } else {
            *(float *)dst = (float)val;
        }
    }

    // 对一个分组求值全部having条件
    bool eval_havings(const GroupState &group) {
        size_t agg_idx = 0;
        // 先数到sel_cols_中的聚合项个数，having的聚合项排在其后
        for (auto &sel_col : sel_cols_) {
            if (sel_col.agg_type != AGG_NONE) agg_idx++;
        }
        for (auto &cond : havings_) {
            double lhs;
            if (cond.lhs_col.agg_type != AGG_NONE) {
                lhs = agg_result(cond.lhs_col.agg_type, group.aggs[agg_idx]);
                agg_idx++;
            } else {
                // 非聚合列：从组内代表记录取值
                auto col = get_col(prev_->cols(), cond.lhs_col);
                if (col->type == TYPE_STRING) {
                    throw InternalError("string column in HAVING is not supported");
                }
                lhs = (col->type == TYPE_INT) ? *(const int *)(group.rep_rec->data + col->offset)
                                              : *(const float *)(group.rep_rec->data + col->offset);
            }
            if (!cond.is_rhs_val) {
                throw InternalError("column comparison in HAVING is not supported");
            }
            double rhs = (cond.rhs_val.type == TYPE_INT) ? (double)cond.rhs_val.int_val
                                                         : (double)cond.rhs_val.float_val;
            int cmp = (lhs < rhs) ? -1 : (lhs > rhs ? 1 : 0);
            if (!op_satisfied(cond.op, cmp)) {
                return false;
            }
        }
        return true;
    }
};
