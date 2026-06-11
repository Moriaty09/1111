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
#include "common/common.h"
#include "index/ix.h"
#include "system/sm.h"

class AbstractExecutor {
   public:
    Rid _abstract_rid;

    Context *context_;

    size_t scanned_rows_ = 0;  // 运行时统计：扫描过的总行数（含不满足谓词的行，重复扫描累计）
    size_t emitted_rows_ = 0;  // 运行时统计：输出的总行数（重复执行累计）

    virtual ~AbstractExecutor() = default;

    // 获取第i个子执行器（用于EXPLAIN遍历执行器树），无子节点返回nullptr
    virtual AbstractExecutor *get_child(size_t i) { return nullptr; }

    // INLJ运行时绑定：把引用外表列的连接条件物化为以外表当前行取值的值条件
    virtual void feed(const std::vector<ColMeta> &outer_cols, const RmRecord *outer_rec) {}

    virtual size_t tupleLen() const { return 0; };

    virtual const std::vector<ColMeta> &cols() const {
        std::vector<ColMeta> *_cols = nullptr;
        return *_cols;
    };

    virtual std::string getType() { return "AbstractExecutor"; };

    virtual void beginTuple(){};

    virtual void nextTuple(){};

    virtual bool is_end() const { return true; };

    virtual Rid &rid() = 0;

    virtual std::unique_ptr<RmRecord> Next() = 0;

    virtual ColMeta get_col_offset(const TabCol &target) { return ColMeta();};

    std::vector<ColMeta>::const_iterator get_col(const std::vector<ColMeta> &rec_cols, const TabCol &target) {
        auto pos = std::find_if(rec_cols.begin(), rec_cols.end(), [&](const ColMeta &col) {
            return col.tab_name == target.tab_name && col.name == target.col_name;
        });
        if (pos == rec_cols.end()) {
            throw ColumnNotFoundError(target.tab_name + '.' + target.col_name);
        }
        return pos;
    }

    /**
     * @description: 比较两个字段值的大小，支持int/float数值混合比较与char字节序比较
     * @return {int} 小于返回负数，等于返回0，大于返回正数
     */
    static int compare_value(const char *lhs_data, ColType lhs_type, int lhs_len,
                             const char *rhs_data, ColType rhs_type, int rhs_len) {
        if (lhs_type == TYPE_STRING || rhs_type == TYPE_STRING) {
            if (lhs_type != rhs_type) {
                throw IncompatibleTypeError(coltype2str(lhs_type), coltype2str(rhs_type));
            }
            int min_len = std::min(lhs_len, rhs_len);
            int cmp = memcmp(lhs_data, rhs_data, min_len);
            if (cmp != 0) return cmp;
            // 前缀相同时，较长一方若还有非0字节则较大
            for (int i = min_len; i < lhs_len; i++) {
                if (lhs_data[i] != 0) return 1;
            }
            for (int i = min_len; i < rhs_len; i++) {
                if (rhs_data[i] != 0) return -1;
            }
            return 0;
        }
        // 数值类型统一提升为double比较
        double lhs = (lhs_type == TYPE_INT) ? *(const int *)lhs_data : *(const float *)lhs_data;
        double rhs = (rhs_type == TYPE_INT) ? *(const int *)rhs_data : *(const float *)rhs_data;
        if (lhs < rhs) return -1;
        if (lhs > rhs) return 1;
        return 0;
    }

    static bool op_satisfied(CompOp op, int cmp) {
        switch (op) {
            case OP_EQ: return cmp == 0;
            case OP_NE: return cmp != 0;
            case OP_LT: return cmp < 0;
            case OP_GT: return cmp > 0;
            case OP_LE: return cmp <= 0;
            case OP_GE: return cmp >= 0;
            default: throw InternalError("Unexpected CompOp");
        }
    }

    /**
     * @description: 判断记录是否满足单个条件，rec_cols为记录的字段元数据
     */
    bool eval_cond(const std::vector<ColMeta> &rec_cols, const Condition &cond, const RmRecord *rec) {
        auto lhs_col = get_col(rec_cols, cond.lhs_col);
        const char *lhs_data = rec->data + lhs_col->offset;
        const char *rhs_data;
        ColType rhs_type;
        int rhs_len;
        if (cond.is_rhs_val) {
            rhs_data = cond.rhs_val.raw->data;
            rhs_type = cond.rhs_val.type;
            rhs_len = cond.rhs_val.raw->size;
        } else {
            auto rhs_col = get_col(rec_cols, cond.rhs_col);
            rhs_data = rec->data + rhs_col->offset;
            rhs_type = rhs_col->type;
            rhs_len = rhs_col->len;
        }
        int cmp = compare_value(lhs_data, lhs_col->type, lhs_col->len, rhs_data, rhs_type, rhs_len);
        return op_satisfied(cond.op, cmp);
    }

    /**
     * @description: 判断记录是否满足全部条件
     */
    bool eval_conds(const std::vector<ColMeta> &rec_cols, const std::vector<Condition> &conds, const RmRecord *rec) {
        for (auto &cond : conds) {
            if (!eval_cond(rec_cols, cond, rec)) {
                return false;
            }
        }
        return true;
    }
};