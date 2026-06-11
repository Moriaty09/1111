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

class NestedLoopJoinExecutor : public AbstractExecutor {
   private:
    std::unique_ptr<AbstractExecutor> left_;    // 左儿子节点（需要join的表）
    std::unique_ptr<AbstractExecutor> right_;   // 右儿子节点（需要join的表）
    size_t len_;                                // join后获得的每条记录的长度
    std::vector<ColMeta> cols_;                 // join后获得的记录的字段

    std::vector<Condition> fed_conds_;          // join条件
    bool isend;

    std::unique_ptr<RmRecord> left_rec_;        // 当前外表（左儿子）记录
    std::unique_ptr<RmRecord> current_;         // 当前已匹配的连接记录

   public:
    NestedLoopJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right, 
                            std::vector<Condition> conds) {
        left_ = std::move(left);
        right_ = std::move(right);
        len_ = left_->tupleLen() + right_->tupleLen();
        cols_ = left_->cols();
        auto right_cols = right_->cols();
        for (auto &col : right_cols) {
            col.offset += left_->tupleLen();
        }

        cols_.insert(cols_.end(), right_cols.begin(), right_cols.end());
        isend = false;
        fed_conds_ = std::move(conds);

    }

    void beginTuple() override {
        isend = false;
        left_->beginTuple();
        if (left_->is_end()) {
            isend = true;
            return;
        }
        left_rec_ = left_->Next();
        right_->feed(left_->cols(), left_rec_.get());
        right_->beginTuple();
        find_next_match();
    }

    void nextTuple() override {
        if (isend) {
            return;
        }
        right_->nextTuple();
        find_next_match();
    }

    bool is_end() const override { return isend; }

    size_t tupleLen() const override { return len_; }

    const std::vector<ColMeta> &cols() const override { return cols_; }

    std::string getType() override { return "NestedLoopJoinExecutor"; }

    std::unique_ptr<RmRecord> Next() override {
        return std::make_unique<RmRecord>(*current_);
    }

    Rid &rid() override { return _abstract_rid; }

   private:
    // 左儿子为外表，右儿子为内表；从当前内外表位置开始（含当前位置）寻找下一个满足连接条件的组合
    void find_next_match() {
        while (true) {
            // 内表扫描结束，外表前进一条并重新扫描内表
            while (right_->is_end()) {
                left_->nextTuple();
                if (left_->is_end()) {
                    isend = true;
                    return;
                }
                left_rec_ = left_->Next();
                right_->feed(left_->cols(), left_rec_.get());
                right_->beginTuple();
            }
            auto right_rec = right_->Next();
            auto rec = std::make_unique<RmRecord>(len_);
            memcpy(rec->data, left_rec_->data, left_->tupleLen());
            memcpy(rec->data + left_->tupleLen(), right_rec->data, right_->tupleLen());
            if (fed_conds_.empty() || eval_conds(cols_, fed_conds_, rec.get())) {
                current_ = std::move(rec);
                emitted_rows_++;
                return;
            }
            right_->nextTuple();
        }
    }

   public:
    AbstractExecutor *get_child(size_t i) override {
        if (i == 0) return left_.get();
        if (i == 1) return right_.get();
        return nullptr;
    }
};