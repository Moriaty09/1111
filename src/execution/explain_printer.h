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
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "executor_abstract.h"
#include "optimizer/plan.h"

/* EXPLAIN ANALYZE的计划树渲染器：同步遍历计划树与执行器树，
 * 输出谓词下推/投影下推后的规范化计划树与运行时rows统计 */
class ExplainPrinter {
   public:
    ExplainPrinter(const std::map<std::string, std::string> &tab_to_alias, bool is_select_star,
                   const std::vector<TabCol> &all_sel_cols, const std::vector<Condition> &all_join_conds)
        : tab_to_alias_(tab_to_alias),
          is_select_star_(is_select_star),
          all_sel_cols_(all_sel_cols),
          all_join_conds_(all_join_conds) {}

    // 渲染整棵计划树
    std::string print(Plan *plan, AbstractExecutor *exec) {
        std::ostringstream out;
        print_node(plan, exec, 0, false, out);
        return out.str();
    }

    // 收集计划树中的全部连接条件（构造时使用）
    static void collect_join_conds(Plan *plan, std::vector<Condition> &out) {
        if (auto x = dynamic_cast<JoinPlan *>(plan)) {
            for (auto &cond : x->conds_) {
                out.push_back(cond);
            }
            collect_join_conds(x->left_.get(), out);
            collect_join_conds(x->right_.get(), out);
        } else if (auto x = dynamic_cast<ProjectionPlan *>(plan)) {
            collect_join_conds(x->subplan_.get(), out);
        } else if (auto x = dynamic_cast<SortPlan *>(plan)) {
            collect_join_conds(x->subplan_.get(), out);
        } else if (auto x = dynamic_cast<AggPlan *>(plan)) {
            collect_join_conds(x->subplan_.get(), out);
        }
    }

   private:
    const std::map<std::string, std::string> &tab_to_alias_;
    bool is_select_star_;
    const std::vector<TabCol> &all_sel_cols_;       // 最终select的全部列
    const std::vector<Condition> &all_join_conds_;  // 全部连接条件（用于计算投影下推列）

    // 列前缀：有别名用别名，否则用表名
    std::string tab_prefix(const std::string &tab_name) const {
        auto it = tab_to_alias_.find(tab_name);
        return it != tab_to_alias_.end() ? it->second : tab_name;
    }

    std::string format_col(const TabCol &col) const { return tab_prefix(col.tab_name) + "." + col.col_name; }

    static std::string format_op(CompOp op) {
        switch (op) {
            case OP_EQ: return "=";
            case OP_NE: return "<>";
            case OP_LT: return "<";
            case OP_GT: return ">";
            case OP_LE: return "<=";
            case OP_GE: return ">=";
            default: return "?";
        }
    }

    // 值的输出与SQL字面量保持一致：整数值的float不带小数部分
    static std::string format_value(const Value &val) {
        if (val.type == TYPE_INT) {
            return std::to_string(val.int_val);
        }
        if (val.type == TYPE_FLOAT) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%g", val.float_val);
            return buf;
        }
        return "'" + val.str_val + "'";
    }

    std::string format_cond(const Condition &cond) const {
        std::string str = format_col(cond.lhs_col) + format_op(cond.op);
        if (cond.is_rhs_val) {
            str += format_value(cond.rhs_val);
        } else {
            str += format_col(cond.rhs_col);
        }
        return str;
    }

    // 把条件集合格式化为按字典序排序的"[c1, c2]"形式
    std::string format_conds(const std::vector<Condition> &conds) const {
        std::vector<std::string> strs;
        for (auto &cond : conds) {
            strs.push_back(format_cond(cond));
        }
        std::sort(strs.begin(), strs.end());
        return join_list(strs);
    }

    static std::string join_list(const std::vector<std::string> &strs) {
        std::string out = "[";
        for (size_t i = 0; i < strs.size(); i++) {
            if (i > 0) out += ", ";
            out += strs[i];
        }
        out += "]";
        return out;
    }

    static void collect_tables(Plan *plan, std::vector<std::string> &tables) {
        if (auto x = dynamic_cast<ScanPlan *>(plan)) {
            tables.push_back(x->tab_name_);
        } else if (auto x = dynamic_cast<JoinPlan *>(plan)) {
            collect_tables(x->left_.get(), tables);
            collect_tables(x->right_.get(), tables);
        } else if (auto x = dynamic_cast<ProjectionPlan *>(plan)) {
            collect_tables(x->subplan_.get(), tables);
        } else if (auto x = dynamic_cast<SortPlan *>(plan)) {
            collect_tables(x->subplan_.get(), tables);
        } else if (auto x = dynamic_cast<AggPlan *>(plan)) {
            collect_tables(x->subplan_.get(), tables);
        }
    }

    static std::string indent(int depth) { return std::string(depth, '\t'); }

    void print_node(Plan *plan, AbstractExecutor *exec, int depth, bool under_join, std::ostringstream &out) {
        if (auto x = dynamic_cast<ProjectionPlan *>(plan)) {
            // 根投影节点
            std::string columns;
            if (is_select_star_) {
                columns = "[*]";
            } else {
                std::vector<std::string> col_strs;
                for (auto &col : x->sel_cols_) {
                    col_strs.push_back(format_col(col));
                }
                std::sort(col_strs.begin(), col_strs.end());
                columns = join_list(col_strs);
            }
            size_t rows = exec->get_child(0) != nullptr ? node_rows(exec->get_child(0)) : 0;
            out << indent(depth) << "Project(columns=" << columns << ", rows=" << rows << ")\n";
            print_node(x->subplan_.get(), exec->get_child(0), depth + 1, under_join, out);
        } else if (auto x = dynamic_cast<SortPlan *>(plan)) {
            // Sort节点不在题目规范中，直接透传子节点
            print_node(x->subplan_.get(), exec->get_child(0), depth, under_join, out);
        } else if (auto x = dynamic_cast<JoinPlan *>(plan)) {
            std::vector<std::string> tables;
            collect_tables(x, tables);
            std::sort(tables.begin(), tables.end());
            out << indent(depth) << "Join(tables=" << join_list(tables)
                << ", condition=" << format_conds(x->conds_) << ", rows=" << exec->emitted_rows_ << ")\n";
            // 左子树为外表，右子树为内表，按执行顺序输出
            print_node(x->left_.get(), exec->get_child(0), depth + 1, true, out);
            print_node(x->right_.get(), exec->get_child(1), depth + 1, true, out);
        } else if (auto x = dynamic_cast<ScanPlan *>(plan)) {
            print_scan(x, exec, depth, under_join, out);
        }
    }

    // 节点的输出行数：Join/Scan用emitted_rows_，Sort等不改变行数的节点透传子节点
    static size_t node_rows(AbstractExecutor *exec) {
        if (exec->getType() == "SortExecutor" && exec->get_child(0) != nullptr) {
            return node_rows(exec->get_child(0));
        }
        return exec->emitted_rows_;
    }

    void print_scan(ScanPlan *scan, AbstractExecutor *exec, int depth, bool under_join, std::ostringstream &out) {
        // 投影下推节点：多表查询且非select *时，在每个扫描叶子上保留需要的列
        if (under_join && !is_select_star_) {
            std::vector<std::string> col_strs;
            std::set<std::string> seen;
            auto add_col = [&](const TabCol &col) {
                if (col.tab_name != scan->tab_name_) {
                    return;
                }
                std::string str = format_col(col);
                if (seen.insert(str).second) {
                    col_strs.push_back(str);
                }
            };
            for (auto &col : all_sel_cols_) {
                add_col(col);
            }
            for (auto &cond : all_join_conds_) {
                add_col(cond.lhs_col);
                if (!cond.is_rhs_val) {
                    add_col(cond.rhs_col);
                }
            }
            std::sort(col_strs.begin(), col_strs.end());
            out << indent(depth) << "Project(columns=" << join_list(col_strs)
                << ", rows=" << exec->emitted_rows_ << ")\n";
            depth++;
        }
        // 谓词下推产生的Filter节点
        if (!scan->conds_.empty()) {
            out << indent(depth) << "Filter(condition=" << format_conds(scan->conds_)
                << ", rows=" << exec->emitted_rows_ << ")\n";
            depth++;
        }
        // Scan节点
        out << indent(depth) << "Scan(table=" << scan->tab_name_;
        if (scan->tag == T_IndexScan) {
            std::string index_cols;
            for (size_t i = 0; i < scan->index_col_names_.size(); i++) {
                if (i > 0) index_cols += ",";
                index_cols += scan->index_col_names_[i];
            }
            out << ", type=IndexScan, using_index=(" << index_cols << ")";
        } else {
            out << ", type=SeqScan";
        }
        out << ", rows=" << exec->scanned_rows_ << ")\n";
    }
};
