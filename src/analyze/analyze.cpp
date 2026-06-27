/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "analyze.h"

/**
 * @description: 分析器，进行语义分析和查询重写，需要检查不符合语义规定的部分
 * @param {shared_ptr<ast::TreeNode>} parse parser生成的结果集
 * @return {shared_ptr<Query>} Query 
 */
std::shared_ptr<Query> Analyze::do_analyze(std::shared_ptr<ast::TreeNode> parse)
{
    // EXPLAIN ANALYZE：分析内部语句并打上explain标记
    if (auto ex = std::dynamic_pointer_cast<ast::ExplainStmt>(parse)) {
        std::shared_ptr<Query> query = do_analyze(ex->inner);
        query->is_explain = true;
        return query;
    }
    // UNION：分析各分支子查询，检查列数一致性
    if (auto un = std::dynamic_pointer_cast<ast::UnionStmt>(parse)) {
        std::shared_ptr<Query> query = std::make_shared<Query>();
        query->is_union = true;
        for (auto &sel : un->selects) {
            query->union_queries.push_back(do_analyze(sel));
        }
        size_t num_cols = query->union_queries[0]->cols.size();
        for (auto &subq : query->union_queries) {
            if (subq->cols.size() != num_cols) {
                throw InternalError("UNION queries must have the same number of columns");
            }
        }
        if (un->order) {
            for (auto &item : un->order->items) {
                // 排序键按UNION输出列名（第一个分支的列名）解析
                query->union_order_cols.push_back(TabCol{.tab_name = "", .col_name = item->cols->col_name});
                query->union_order_descs.push_back(item->orderby_dir == ast::OrderBy_DESC);
            }
        }
        query->parse = std::move(parse);
        return query;
    }
    std::shared_ptr<Query> query = std::make_shared<Query>();
    if (auto x = std::dynamic_pointer_cast<ast::SelectStmt>(parse))
    {
        // 解析表别名：把语句中所有以别名引用的列翻译为真实表名
        std::map<std::string, std::string> alias_to_tab;
        for (size_t i = 0; i < x->tabs.size(); i++) {
            if (i < x->tab_aliases.size() && !x->tab_aliases[i].empty()) {
                alias_to_tab[x->tab_aliases[i]] = x->tabs[i];
                query->tab_to_alias[x->tabs[i]] = x->tab_aliases[i];
            }
        }
        auto resolve_alias = [&](std::string &tab_name) {
            auto it = alias_to_tab.find(tab_name);
            if (it != alias_to_tab.end()) {
                tab_name = it->second;
            }
        };
        for (auto &col : x->cols) {
            resolve_alias(col->tab_name);
        }
        for (auto &cond : x->conds) {
            resolve_alias(cond->lhs->tab_name);
            if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(cond->rhs)) {
                resolve_alias(rhs_col->tab_name);
            }
        }
        for (auto &group_col : x->group_bys) {
            resolve_alias(group_col->tab_name);
        }
        for (auto &cond : x->havings) {
            resolve_alias(cond->lhs->tab_name);
            if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(cond->rhs)) {
                resolve_alias(rhs_col->tab_name);
            }
        }
        if (x->order) {
            for (auto &item : x->order->items) {
                resolve_alias(item->cols->tab_name);
            }
        }
        query->is_select_star = x->is_select_star;
        // 处理表名
        query->tables = std::move(x->tabs);
        // 检查表是否存在
        for (auto &tab_name : query->tables) {
            if (!sm_manager_->db_.is_table(tab_name)) {
                throw TableNotFoundError(tab_name);
            }
        }

        // 处理target list，再target list中添加上表名，例如 a.id
        for (auto &sv_sel_col : x->cols) {
            TabCol sel_col = {.tab_name = sv_sel_col->tab_name,
                              .col_name = sv_sel_col->col_name,
                              .agg_type = sv_sel_col->agg_type,
                              .alias = sv_sel_col->alias};
            if (sel_col.agg_type != AGG_NONE) {
                query->has_agg = true;
            }
            query->cols.push_back(sel_col);
        }

        std::vector<ColMeta> all_cols;
        get_all_cols(query->tables, all_cols);
        if (query->cols.empty()) {
            // select all columns
            for (auto &col : all_cols) {
                TabCol sel_col = {.tab_name = col.tab_name, .col_name = col.name};
                query->cols.push_back(sel_col);
            }
        } else {
            // infer table name from column name
            for (auto &sel_col : query->cols) {
                // COUNT(*)没有列名，无需校验
                if (sel_col.agg_type == AGG_COUNT && sel_col.col_name.empty()) {
                    continue;
                }
                AggFuncType agg_type = sel_col.agg_type;
                std::string alias = sel_col.alias;
                sel_col = check_column(all_cols, sel_col);  // 列元数据校验
                sel_col.agg_type = agg_type;
                sel_col.alias = alias;
            }
        }
        //处理where条件
        get_clause(x->conds, query->conds);
        // where子句中不能使用聚合函数
        for (auto &cond : query->conds) {
            if (cond.lhs_col.agg_type != AGG_NONE) {
                throw InternalError("aggregate functions are not allowed in WHERE clause");
            }
        }
        check_clause(query->tables, query->conds);
        // 处理group by列
        for (auto &sv_group_col : x->group_bys) {
            TabCol group_col = {.tab_name = sv_group_col->tab_name, .col_name = sv_group_col->col_name};
            group_col = check_column(all_cols, group_col);
            query->group_bys.push_back(group_col);
        }
        // 处理having条件
        get_clause(x->havings, query->havings);
        for (auto &cond : query->havings) {
            if (cond.lhs_col.agg_type != AGG_NONE) {
                query->has_agg = true;
                // 校验聚合的目标列（COUNT(*)除外）
                if (!cond.lhs_col.col_name.empty()) {
                    AggFuncType agg_type = cond.lhs_col.agg_type;
                    cond.lhs_col = check_column(all_cols, cond.lhs_col);
                    cond.lhs_col.agg_type = agg_type;
                }
            } else {
                cond.lhs_col = check_column(all_cols, cond.lhs_col);
            }
            if (!cond.is_rhs_val) {
                cond.rhs_col = check_column(all_cols, cond.rhs_col);
            }
        }
        query->limit = x->limit;
        // 语义检查：有group by或聚合时，select列表中的非聚合列必须出现在group by子句中
        if (query->has_agg || !query->group_bys.empty()) {
            for (auto &sel_col : query->cols) {
                if (sel_col.agg_type != AGG_NONE) {
                    continue;
                }
                bool in_group_by = false;
                for (auto &group_col : query->group_bys) {
                    if (group_col.tab_name == sel_col.tab_name && group_col.col_name == sel_col.col_name) {
                        in_group_by = true;
                        break;
                    }
                }
                if (!in_group_by) {
                    throw InternalError("column must appear in the GROUP BY clause or be used in an aggregate function");
                }
            }
        }
    } else if (auto x = std::dynamic_pointer_cast<ast::UpdateStmt>(parse)) {
        // 检查表是否存在
        if (!sm_manager_->db_.is_table(x->tab_name)) {
            throw TableNotFoundError(x->tab_name);
        }
        query->tables = {x->tab_name};
        TabMeta &tab = sm_manager_->db_.get_table(x->tab_name);
        // 处理set子句：检查列存在性与类型兼容性，并生成右值的raw数据
        for (auto &sv_set_clause : x->set_clauses) {
            SetClause set_clause;
            set_clause.lhs = {.tab_name = x->tab_name, .col_name = sv_set_clause->col_name};
            auto col = tab.get_col(sv_set_clause->col_name);  // 列不存在时抛出ColumnNotFoundError
            set_clause.rhs = convert_sv_value(sv_set_clause->val);
            if (!sv_set_clause->rhs_col.empty()) {
                // 算术set子句：lhs = rhs_col <op> 常量。两侧列与常量都必须是数值类型
                set_clause.is_arith = true;
                set_clause.rhs_col = {.tab_name = x->tab_name, .col_name = sv_set_clause->rhs_col};
                auto rcol = tab.get_col(sv_set_clause->rhs_col);
                if ((col->type != TYPE_INT && col->type != TYPE_FLOAT) ||
                    (rcol->type != TYPE_INT && rcol->type != TYPE_FLOAT) ||
                    (set_clause.rhs.type != TYPE_INT && set_clause.rhs.type != TYPE_FLOAT)) {
                    throw IncompatibleTypeError(coltype2str(col->type), coltype2str(set_clause.rhs.type));
                }
                switch (sv_set_clause->op) {
                    case ast::SV_ARITH_ADD: set_clause.arith_op = ARITH_ADD; break;
                    case ast::SV_ARITH_SUB: set_clause.arith_op = ARITH_SUB; break;
                    case ast::SV_ARITH_MUL: set_clause.arith_op = ARITH_MUL; break;
                    case ast::SV_ARITH_DIV: set_clause.arith_op = ARITH_DIV; break;
                }
                query->set_clauses.push_back(set_clause);
                continue;
            }
            // int字面量赋值给float列时自动提升
            if (col->type == TYPE_FLOAT && set_clause.rhs.type == TYPE_INT) {
                set_clause.rhs.set_float(static_cast<float>(set_clause.rhs.int_val));
            }
            if (col->type != set_clause.rhs.type) {
                throw IncompatibleTypeError(coltype2str(col->type), coltype2str(set_clause.rhs.type));
            }
            set_clause.rhs.init_raw(col->len);
            query->set_clauses.push_back(set_clause);
        }
        // 处理where条件
        get_clause(x->conds, query->conds);
        check_clause({x->tab_name}, query->conds);
    } else if (auto x = std::dynamic_pointer_cast<ast::DeleteStmt>(parse)) {
        //处理where条件
        get_clause(x->conds, query->conds);
        check_clause({x->tab_name}, query->conds);        
    } else if (auto x = std::dynamic_pointer_cast<ast::InsertStmt>(parse)) {
        // 处理insert 的values值
        for (auto &sv_val : x->vals) {
            query->values.push_back(convert_sv_value(sv_val));
        }
    } else {
        // do nothing
    }
    query->parse = std::move(parse);
    return query;
}


TabCol Analyze::check_column(const std::vector<ColMeta> &all_cols, TabCol target) {
    if (target.tab_name.empty()) {
        // Table name not specified, infer table name from column name
        std::string tab_name;
        for (auto &col : all_cols) {
            if (col.name == target.col_name) {
                if (!tab_name.empty()) {
                    throw AmbiguousColumnError(target.col_name);
                }
                tab_name = col.tab_name;
            }
        }
        if (tab_name.empty()) {
            throw ColumnNotFoundError(target.col_name);
        }
        target.tab_name = tab_name;
    } else {
        // 检查目标列是否存在
        auto pos = std::find_if(all_cols.begin(), all_cols.end(), [&](const ColMeta &col) {
            return col.tab_name == target.tab_name && col.name == target.col_name;
        });
        if (pos == all_cols.end()) {
            throw ColumnNotFoundError(target.tab_name + '.' + target.col_name);
        }
    }
    return target;
}

void Analyze::get_all_cols(const std::vector<std::string> &tab_names, std::vector<ColMeta> &all_cols) {
    for (auto &sel_tab_name : tab_names) {
        // 这里db_不能写成get_db(), 注意要传指针
        const auto &sel_tab_cols = sm_manager_->db_.get_table(sel_tab_name).cols;
        all_cols.insert(all_cols.end(), sel_tab_cols.begin(), sel_tab_cols.end());
    }
}

void Analyze::get_clause(const std::vector<std::shared_ptr<ast::BinaryExpr>> &sv_conds, std::vector<Condition> &conds) {
    conds.clear();
    for (auto &expr : sv_conds) {
        Condition cond;
        cond.lhs_col = {.tab_name = expr->lhs->tab_name,
                        .col_name = expr->lhs->col_name,
                        .agg_type = expr->lhs->agg_type,
                        .alias = expr->lhs->alias};
        cond.op = convert_sv_comp_op(expr->op);
        if (auto rhs_val = std::dynamic_pointer_cast<ast::Value>(expr->rhs)) {
            cond.is_rhs_val = true;
            cond.rhs_val = convert_sv_value(rhs_val);
        } else if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(expr->rhs)) {
            cond.is_rhs_val = false;
            cond.rhs_col = {.tab_name = rhs_col->tab_name, .col_name = rhs_col->col_name};
        }
        conds.push_back(cond);
    }
}

void Analyze::check_clause(const std::vector<std::string> &tab_names, std::vector<Condition> &conds) {
    // auto all_cols = get_all_cols(tab_names);
    std::vector<ColMeta> all_cols;
    get_all_cols(tab_names, all_cols);
    // Get raw values in where clause
    for (auto &cond : conds) {
        // Infer table name from column name
        cond.lhs_col = check_column(all_cols, cond.lhs_col);
        if (!cond.is_rhs_val) {
            cond.rhs_col = check_column(all_cols, cond.rhs_col);
        }
        TabMeta &lhs_tab = sm_manager_->db_.get_table(cond.lhs_col.tab_name);
        auto lhs_col = lhs_tab.get_col(cond.lhs_col.col_name);
        ColType lhs_type = lhs_col->type;
        ColType rhs_type;
        if (cond.is_rhs_val) {
            // int字面量与float列比较时提升为float
            if (lhs_type == TYPE_FLOAT && cond.rhs_val.type == TYPE_INT) {
                cond.rhs_val.set_float(static_cast<float>(cond.rhs_val.int_val));
            }
            cond.rhs_val.init_raw(lhs_col->len);
            rhs_type = cond.rhs_val.type;
        } else {
            TabMeta &rhs_tab = sm_manager_->db_.get_table(cond.rhs_col.tab_name);
            auto rhs_col = rhs_tab.get_col(cond.rhs_col.col_name);
            rhs_type = rhs_col->type;
        }
        // 相同类型可比较，int与float之间可比较
        bool is_lhs_num = (lhs_type == TYPE_INT || lhs_type == TYPE_FLOAT);
        bool is_rhs_num = (rhs_type == TYPE_INT || rhs_type == TYPE_FLOAT);
        if (lhs_type != rhs_type && !(is_lhs_num && is_rhs_num)) {
            throw IncompatibleTypeError(coltype2str(lhs_type), coltype2str(rhs_type));
        }
    }
}


Value Analyze::convert_sv_value(const std::shared_ptr<ast::Value> &sv_val) {
    Value val;
    if (auto int_lit = std::dynamic_pointer_cast<ast::IntLit>(sv_val)) {
        val.set_int(int_lit->val);
    } else if (auto float_lit = std::dynamic_pointer_cast<ast::FloatLit>(sv_val)) {
        val.set_float(float_lit->val);
    } else if (auto str_lit = std::dynamic_pointer_cast<ast::StringLit>(sv_val)) {
        val.set_str(str_lit->val);
    } else {
        throw InternalError("Unexpected sv value type");
    }
    return val;
}

CompOp Analyze::convert_sv_comp_op(ast::SvCompOp op) {
    std::map<ast::SvCompOp, CompOp> m = {
        {ast::SV_OP_EQ, OP_EQ}, {ast::SV_OP_NE, OP_NE}, {ast::SV_OP_LT, OP_LT},
        {ast::SV_OP_GT, OP_GT}, {ast::SV_OP_LE, OP_LE}, {ast::SV_OP_GE, OP_GE},
    };
    return m.at(op);
}
