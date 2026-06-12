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
#include <algorithm>

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"

/* 排序算子：物化子算子的全部元组后按多个排序键排序，支持limit */
class SortExecutor : public AbstractExecutor {
   private:
    std::unique_ptr<AbstractExecutor> prev_;
    std::vector<ColMeta> order_metas_;          // 排序键在子节点schema中的元数据
    std::vector<bool> is_descs_;                // 每个排序键是否降序
    int limit_;                                 // limit值，-1表示无limit
    static constexpr int TOPN_MAX = 1024;       // limit不超过此值时走top-N堆
    std::vector<std::unique_ptr<RmRecord>> tuples_;
    size_t pos_;

   public:
    SortExecutor(std::unique_ptr<AbstractExecutor> prev, const std::vector<TabCol> &sel_cols,
                 std::vector<bool> is_descs, int limit = -1) {
        prev_ = std::move(prev);
        is_descs_ = std::move(is_descs);
        limit_ = limit;
        pos_ = 0;
        for (auto &sel_col : sel_cols) {
            order_metas_.push_back(find_order_col(sel_col));
        }
    }

    void beginTuple() override {
        tuples_.clear();
        pos_ = 0;
        // 排序键比较：<0表示a排在b前
        auto key_cmp = [&](const RmRecord *a, const RmRecord *b) -> int {
            for (size_t i = 0; i < order_metas_.size(); i++) {
                auto &meta = order_metas_[i];
                int cmp = compare_value(a->data + meta.offset, meta.type, meta.len,
                                        b->data + meta.offset, meta.type, meta.len);
                if (cmp != 0) {
                    return is_descs_[i] ? -cmp : cmp;
                }
            }
            return 0;
        };
        if (limit_ >= 0 && limit_ <= TOPN_MAX) {
            // top-N堆：K大小的大顶堆（堆顶=保留集中最靠后的），N条输入只做O(N logK)。
            // (key,seq)复合比较保证与stable_sort一致的稳定序
            using HeapItem = std::pair<std::unique_ptr<RmRecord>, size_t>;
            auto before = [&](const HeapItem &a, const HeapItem &b) {
                int cmp = key_cmp(a.first.get(), b.first.get());
                return cmp != 0 ? cmp < 0 : a.second < b.second;
            };
            std::vector<HeapItem> heap;
            heap.reserve(limit_ + 1);
            size_t seq = 0;
            for (prev_->beginTuple(); !prev_->is_end(); prev_->nextTuple()) {
                if ((int)heap.size() < limit_) {
                    heap.emplace_back(prev_->Next(), seq++);
                    std::push_heap(heap.begin(), heap.end(), before);
                } else if (limit_ > 0) {
                    auto rec = prev_->Next();
                    HeapItem cand{std::move(rec), seq++};
                    if (before(cand, heap.front())) {
                        std::pop_heap(heap.begin(), heap.end(), before);
                        heap.back() = std::move(cand);
                        std::push_heap(heap.begin(), heap.end(), before);
                    }
                } else {
                    break;  // limit 0：无需消费剩余输入
                }
            }
            std::sort_heap(heap.begin(), heap.end(), before);
            tuples_.reserve(heap.size());
            for (auto &item : heap) {
                tuples_.push_back(std::move(item.first));
            }
            return;
        }
        for (prev_->beginTuple(); !prev_->is_end(); prev_->nextTuple()) {
            tuples_.push_back(prev_->Next());
        }
        std::stable_sort(tuples_.begin(), tuples_.end(),
                         [&](const std::unique_ptr<RmRecord> &a, const std::unique_ptr<RmRecord> &b) {
                             return key_cmp(a.get(), b.get()) < 0;
                         });
        if (limit_ >= 0 && tuples_.size() > (size_t)limit_) {
            tuples_.resize(limit_);
        }
    }

    void nextTuple() override { pos_++; }

    bool is_end() const override { return pos_ >= tuples_.size(); }

    size_t tupleLen() const override { return prev_->tupleLen(); }

    const std::vector<ColMeta> &cols() const override { return prev_->cols(); }

    std::string getType() override { return "SortExecutor"; }

    AbstractExecutor *get_child(size_t i) override { return i == 0 ? prev_.get() : nullptr; }

    std::unique_ptr<RmRecord> Next() override {
        return std::make_unique<RmRecord>(*tuples_[pos_]);
    }

    Rid &rid() override { return _abstract_rid; }

   private:
    // 在子节点schema中解析排序列：优先精确匹配(表名,列名)，
    // 表名为空时按列名匹配（聚合输出的别名列也在此匹配）
    ColMeta find_order_col(const TabCol &target) {
        auto &prev_cols = prev_->cols();
        for (auto &col : prev_cols) {
            if (!target.tab_name.empty()) {
                if (col.tab_name == target.tab_name && col.name == target.col_name) {
                    return col;
                }
            } else if (col.name == target.col_name) {
                return col;
            }
        }
        throw ColumnNotFoundError(target.tab_name + '.' + target.col_name);
    }
};
