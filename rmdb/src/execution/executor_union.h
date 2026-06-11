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

#include <unordered_set>

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "system/sm.h"

/* UNION集合算子：合并各分支查询的输出并去重。
 * 各分支对应列做公共超类型提升：INT+FLOAT=>FLOAT，CHAR(n)+CHAR(m)=>CHAR(max(n,m)) */
class UnionExecutor : public AbstractExecutor {
   private:
    std::vector<std::unique_ptr<AbstractExecutor>> children_;
    std::vector<ColMeta> cols_;  // 提升后的输出schema，列名继承第一个分支
    size_t len_;
    std::vector<std::unique_ptr<RmRecord>> results_;
    size_t pos_;

   public:
    explicit UnionExecutor(std::vector<std::unique_ptr<AbstractExecutor>> children) {
        children_ = std::move(children);
        pos_ = 0;
        // 数据模式检验与公共超类型提升
        auto &first_cols = children_[0]->cols();
        size_t num_cols = first_cols.size();
        for (auto &child : children_) {
            if (child->cols().size() != num_cols) {
                throw InternalError("UNION queries must have the same number of columns");
            }
        }
        size_t curr_offset = 0;
        for (size_t j = 0; j < num_cols; j++) {
            ColType type = first_cols[j].type;
            int len = first_cols[j].len;
            for (auto &child : children_) {
                auto &col = child->cols()[j];
                if (col.type == type) {
                    len = std::max(len, col.len);
                    continue;
                }
                bool both_num = (col.type == TYPE_INT || col.type == TYPE_FLOAT) &&
                                (type == TYPE_INT || type == TYPE_FLOAT);
                if (!both_num) {
                    throw IncompatibleTypeError(coltype2str(type), coltype2str(col.type));
                }
                // INT与FLOAT提升为FLOAT
                type = TYPE_FLOAT;
                len = sizeof(float);
            }
            ColMeta out_col;
            out_col.tab_name = "";
            out_col.name = first_cols[j].name;
            out_col.type = type;
            out_col.len = len;
            out_col.offset = curr_offset;
            curr_offset += len;
            cols_.push_back(out_col);
        }
        len_ = curr_offset;
    }

    void beginTuple() override {
        results_.clear();
        pos_ = 0;
        std::unordered_set<std::string> seen;
        for (auto &child : children_) {
            auto &child_cols = child->cols();
            for (child->beginTuple(); !child->is_end(); child->nextTuple()) {
                auto rec = child->Next();
                // 转换到提升后的schema
                auto out = std::make_unique<RmRecord>(len_);
                memset(out->data, 0, len_);
                for (size_t j = 0; j < cols_.size(); j++) {
                    auto &src = child_cols[j];
                    auto &dst = cols_[j];
                    if (dst.type == TYPE_FLOAT && src.type == TYPE_INT) {
                        *(float *)(out->data + dst.offset) = (float)(*(const int *)(rec->data + src.offset));
                    } else {
                        memcpy(out->data + dst.offset, rec->data + src.offset, src.len);
                    }
                }
                // 按整行字节去重，保留首次出现的元组
                std::string key(out->data, len_);
                if (seen.insert(key).second) {
                    results_.push_back(std::move(out));
                }
            }
        }
        emitted_rows_ = results_.size();
    }

    void nextTuple() override { pos_++; }

    bool is_end() const override { return pos_ >= results_.size(); }

    size_t tupleLen() const override { return len_; }

    const std::vector<ColMeta> &cols() const override { return cols_; }

    std::string getType() override { return "UnionExecutor"; }

    std::unique_ptr<RmRecord> Next() override {
        return std::make_unique<RmRecord>(*results_[pos_]);
    }

    Rid &rid() override { return _abstract_rid; }
};
