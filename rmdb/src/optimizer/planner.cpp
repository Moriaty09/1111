/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "planner.h"

#include <memory>
#include <set>

#include "execution/executor_delete.h"
#include "execution/executor_index_scan.h"
#include "execution/executor_insert.h"
#include "execution/executor_nestedloop_join.h"
#include "execution/executor_projection.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_update.h"
#include "index/ix.h"
#include "record_printer.h"

// 索引匹配规则：最左前缀匹配。等值条件可以连续向后匹配，遇到第一个范围条件后终止；
// 自动调整where条件顺序（即条件顺序与索引字段顺序无关）；选取匹配字段数最多的索引。
bool Planner::get_index_cols(std::string tab_name, std::vector<Condition> curr_conds, std::vector<std::string>& index_col_names) {
    index_col_names.clear();
    if (curr_conds.empty()) {
        return false;
    }
    TabMeta& tab = sm_manager_->db_.get_table(tab_name);
    // 收集该表上以值为右操作数的等值/范围条件涉及的列名
    std::set<std::string> eq_cols;
    std::set<std::string> range_cols;
    for (auto& cond : curr_conds) {
        if (!cond.is_rhs_val || cond.lhs_col.tab_name.compare(tab_name) != 0 || cond.op == OP_NE) {
            continue;
        }
        // 值类型须与列类型一致（int字面量比较float列时analyze已完成转换）
        auto col = tab.get_col(cond.lhs_col.col_name);
        if (col->type != cond.rhs_val.type) {
            continue;
        }
        if (cond.op == OP_EQ) {
            eq_cols.insert(cond.lhs_col.col_name);
        } else {
            range_cols.insert(cond.lhs_col.col_name);
        }
    }
    if (eq_cols.empty() && range_cols.empty()) {
        return false;
    }
    // 在所有索引中选取最左前缀匹配字段数最多的
    int best_score = 0;
    IndexMeta* best_index = nullptr;
    for (auto& index : tab.indexes) {
        int score = 0;
        for (auto& col : index.cols) {
            if (eq_cols.count(col.name)) {
                score += 2;  // 等值匹配可继续向后延伸
                continue;
            }
            if (range_cols.count(col.name)) {
                score += 1;  // 范围匹配后终止
            }
            break;
        }
        if (score > best_score) {
            best_score = score;
            best_index = &index;
        }
    }
    if (best_index == nullptr) {
        return false;
    }
    for (auto& col : best_index->cols) {
        index_col_names.push_back(col.name);
    }
    return true;
}

// INLJ：判断内表的等值连接列上是否有可用索引（连接条件已规整为lhs=外表列、rhs=内表列）
bool Planner::get_join_index_cols(const std::string &tab_name, const std::vector<Condition> &join_conds,
                                  std::vector<std::string> &index_col_names) {
    index_col_names.clear();
    std::set<std::string> eq_cols;
    for (auto &cond : join_conds) {
        if (cond.op == OP_EQ && !cond.is_rhs_val && cond.rhs_col.tab_name == tab_name) {
            eq_cols.insert(cond.rhs_col.col_name);
        }
    }
    if (eq_cols.empty()) {
        return false;
    }
    TabMeta &tab = sm_manager_->db_.get_table(tab_name);
    int best_score = 0;
    IndexMeta *best_index = nullptr;
    for (auto &index : tab.indexes) {
        int score = 0;
        for (auto &col : index.cols) {
            if (eq_cols.count(col.name)) {
                score++;
            } else {
                break;
            }
        }
        if (score > best_score) {
            best_score = score;
            best_index = &index;
        }
    }
    if (best_index == nullptr) {
        return false;
    }
    for (auto &col : best_index->cols) {
        index_col_names.push_back(col.name);
    }
    return true;
}

/**
 * @brief 表算子条件谓词生成
 *
 * @param conds 条件
 * @param tab_names 表名
 * @return std::vector<Condition>
 */
std::vector<Condition> pop_conds(std::vector<Condition> &conds, std::string tab_names) {
    // auto has_tab = [&](const std::string &tab_name) {
    //     return std::find(tab_names.begin(), tab_names.end(), tab_name) != tab_names.end();
    // };
    std::vector<Condition> solved_conds;
    auto it = conds.begin();
    while (it != conds.end()) {
        // 单表条件：lhs属于该表且rhs是值，或lhs与rhs是同一张表（即该表）的两列
        if ((tab_names.compare(it->lhs_col.tab_name) == 0 && it->is_rhs_val) ||
            (!it->is_rhs_val && tab_names.compare(it->lhs_col.tab_name) == 0 &&
             it->lhs_col.tab_name.compare(it->rhs_col.tab_name) == 0)) {
            solved_conds.emplace_back(std::move(*it));
            it = conds.erase(it);
        } else {
            it++;
        }
    }
    return solved_conds;
}

int push_conds(Condition *cond, std::shared_ptr<Plan> plan)
{
    if(auto x = std::dynamic_pointer_cast<ScanPlan>(plan))
    {
        if(x->tab_name_.compare(cond->lhs_col.tab_name) == 0) {
            return 1;
        } else if(x->tab_name_.compare(cond->rhs_col.tab_name) == 0){
            return 2;
        } else {
            return 0;
        }
    }
    else if(auto x = std::dynamic_pointer_cast<JoinPlan>(plan))
    {
        int left_res = push_conds(cond, x->left_);
        // 条件已经下推到左子节点
        if(left_res == 3){
            return 3;
        }
        int right_res = push_conds(cond, x->right_);
        // 条件已经下推到右子节点
        if(right_res == 3){
            return 3;
        }
        // 左子节点或右子节点有一个没有匹配到条件的列
        if(left_res == 0 || right_res == 0) {
            return left_res + right_res;
        }
        // 左子节点匹配到条件的右边
        if(left_res == 2) {
            // 需要将左右两边的条件变换位置
            std::map<CompOp, CompOp> swap_op = {
                {OP_EQ, OP_EQ}, {OP_NE, OP_NE}, {OP_LT, OP_GT}, {OP_GT, OP_LT}, {OP_LE, OP_GE}, {OP_GE, OP_LE},
            };
            std::swap(cond->lhs_col, cond->rhs_col);
            cond->op = swap_op.at(cond->op);
        }
        x->conds_.emplace_back(std::move(*cond));
        return 3;
    }
    return false;
}

std::shared_ptr<Plan> pop_scan(int *scantbl, std::string table, std::vector<std::string> &joined_tables, 
                std::vector<std::shared_ptr<Plan>> plans)
{
    for (size_t i = 0; i < plans.size(); i++) {
        auto x = std::dynamic_pointer_cast<ScanPlan>(plans[i]);
        if(x->tab_name_.compare(table) == 0)
        {
            scantbl[i] = 1;
            joined_tables.emplace_back(x->tab_name_);
            return plans[i];
        }
    }
    return nullptr;
}


std::shared_ptr<Query> Planner::logical_optimization(std::shared_ptr<Query> query, Context *context)
{
    
    //TODO 实现逻辑优化规则

    return query;
}

std::shared_ptr<Plan> Planner::physical_optimization(std::shared_ptr<Query> query, Context *context)
{
    std::shared_ptr<Plan> plan = make_one_rel(query);
    
    // 其他物理优化

    // 处理orderby
    plan = generate_sort_plan(query, std::move(plan)); 

    return plan;
}



std::shared_ptr<Plan> Planner::make_one_rel(std::shared_ptr<Query> query)
{
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    std::vector<std::string> tables = query->tables;
    // // Scan table , 生成表算子列表tab_nodes
    std::vector<std::shared_ptr<Plan>> table_scan_executors(tables.size());
    for (size_t i = 0; i < tables.size(); i++) {
        auto curr_conds = pop_conds(query->conds, tables[i]);
        // int index_no = get_indexNo(tables[i], curr_conds);
        std::vector<std::string> index_col_names;
        bool index_exist = get_index_cols(tables[i], curr_conds, index_col_names);
        if (index_exist == false) {  // 该表没有索引
            index_col_names.clear();
            table_scan_executors[i] = 
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, tables[i], curr_conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors[i] =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, tables[i], curr_conds, index_col_names);
        }
    }
    // 只有一个表，不需要join。
    if(tables.size() == 1)
    {
        return table_scan_executors[0];
    }
    // 获取where条件
    auto conds = std::move(query->conds);

    // 按FROM子句顺序构建左深连接树：第一个表为初始外表/驱动表，
    // 每个新表作为内表，已连接的中间结果作为外表
    std::map<CompOp, CompOp> swap_op = {
        {OP_EQ, OP_EQ}, {OP_NE, OP_NE}, {OP_LT, OP_GT}, {OP_GT, OP_LT}, {OP_LE, OP_GE}, {OP_GE, OP_LE},
    };
    std::vector<std::string> joined_tables;
    joined_tables.push_back(tables[0]);
    std::shared_ptr<Plan> table_join_executors = table_scan_executors[0];
    for (size_t i = 1; i < tables.size(); i++) {
        // 收集连接条件：一侧在已连接表中、另一侧是当前新表
        std::vector<Condition> join_conds;
        auto is_joined = [&](const std::string &tab) {
            return std::find(joined_tables.begin(), joined_tables.end(), tab) != joined_tables.end();
        };
        auto it = conds.begin();
        while (it != conds.end()) {
            if (it->is_rhs_val) {
                it++;
                continue;
            }
            bool matched = false;
            if (is_joined(it->lhs_col.tab_name) && it->rhs_col.tab_name == tables[i]) {
                matched = true;
            } else if (is_joined(it->rhs_col.tab_name) && it->lhs_col.tab_name == tables[i]) {
                // 交换条件两侧，使lhs属于外表（已连接侧）
                std::swap(it->lhs_col, it->rhs_col);
                it->op = swap_op.at(it->op);
                matched = true;
            }
            if (matched) {
                join_conds.push_back(*it);
                it = conds.erase(it);
            } else {
                it++;
            }
        }
        PlanTag join_tag = T_NestLoop;
        if (!enable_nestedloop_join && enable_sortmerge_join) {
            join_tag = T_SortMerge;
        } else if (!enable_nestedloop_join && !enable_sortmerge_join) {
            throw RMDBError("No join executor selected!");
        }
        // INLJ优化：若新表（内表）的连接列上有可用索引，则内表改用索引扫描，连接条件运行时绑定
        std::shared_ptr<ScanPlan> inner_scan = std::dynamic_pointer_cast<ScanPlan>(table_scan_executors[i]);
        std::vector<std::string> inner_index_cols;
        if (join_tag == T_NestLoop && inner_scan != nullptr &&
            get_join_index_cols(tables[i], join_conds, inner_index_cols)) {
            auto index_scan = std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, tables[i],
                                                         inner_scan->conds_, inner_index_cols);
            // 连接条件作为运行时绑定条件挂在内表扫描上（不参与Filter渲染）
            index_scan->runtime_conds_ = join_conds;
            table_scan_executors[i] = index_scan;
        }
        table_join_executors = std::make_shared<JoinPlan>(join_tag, std::move(table_join_executors),
                                                          std::move(table_scan_executors[i]), join_conds);
        joined_tables.push_back(tables[i]);
    }
    // 剩余条件（涉及已连接表的其他条件）下推到连接树
    auto it = conds.begin();
    while (it != conds.end()) {
        push_conds(&(*it), table_join_executors);
        it = conds.erase(it);
    }

    return table_join_executors;

}


std::shared_ptr<Plan> Planner::generate_sort_plan(std::shared_ptr<Query> query, std::shared_ptr<Plan> plan)
{
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    if(!x->has_sort) {
        // 无排序但有limit时，也需要SortPlan来截断（空排序键保持原序）
        if (query->limit >= 0) {
            return std::make_shared<SortPlan>(T_Sort, std::move(plan), std::vector<TabCol>(),
                                              std::vector<bool>(), query->limit);
        }
        return plan;
    }
    std::vector<std::string> tables = query->tables;
    std::vector<ColMeta> all_cols;
    for (auto &sel_tab_name : tables) {
        // 这里db_不能写成get_db(), 注意要传指针
        const auto &sel_tab_cols = sm_manager_->db_.get_table(sel_tab_name).cols;
        all_cols.insert(all_cols.end(), sel_tab_cols.begin(), sel_tab_cols.end());
    }
    std::vector<TabCol> sel_cols;
    std::vector<bool> is_descs;
    for (auto &order_item : x->order->items) {
        TabCol sel_col = {.tab_name = order_item->cols->tab_name, .col_name = order_item->cols->col_name};
        if (sel_col.tab_name.empty()) {
            // 推断表名（聚合输出的别名列保持原样，由Sort执行器按列名解析）
            for (auto &col : all_cols) {
                if (col.name.compare(sel_col.col_name) == 0) {
                    sel_col.tab_name = col.tab_name;
                    break;
                }
            }
        }
        sel_cols.push_back(sel_col);
        is_descs.push_back(order_item->orderby_dir == ast::OrderBy_DESC);
    }
    return std::make_shared<SortPlan>(T_Sort, std::move(plan), std::move(sel_cols), std::move(is_descs),
                                      query->limit);
}


/**
 * @brief select plan 生成
 *
 * @param sel_cols select plan 选取的列
 * @param tab_names select plan 目标的表
 * @param conds select plan 选取条件
 */
std::shared_ptr<Plan> Planner::generate_select_plan(std::shared_ptr<Query> query, Context *context) {
    //逻辑优化
    query = logical_optimization(std::move(query), context);

    //物理优化
    auto sel_cols = query->cols;
    std::shared_ptr<Plan> plannerRoot = make_one_rel(query);
    if (query->has_agg || !query->group_bys.empty()) {
        // 聚合查询：聚合节点替代投影节点作为输出节点，排序作用在聚合结果之上
        plannerRoot = std::make_shared<AggPlan>(T_Agg, std::move(plannerRoot), sel_cols,
                                                query->group_bys, query->havings);
        plannerRoot = generate_sort_plan(query, std::move(plannerRoot));
    } else {
        // 普通查询：扫描/连接 -> 排序 -> 投影
        plannerRoot = generate_sort_plan(query, std::move(plannerRoot));
        plannerRoot = std::make_shared<ProjectionPlan>(T_Projection, std::move(plannerRoot),
                                                       std::move(sel_cols));
    }

    return plannerRoot;
}

// 生成DDL语句和DML语句的查询执行计划
std::shared_ptr<Plan> Planner::do_planner(std::shared_ptr<Query> query, Context *context)
{
    std::shared_ptr<Plan> plannerRoot;
    if (auto x = std::dynamic_pointer_cast<ast::CreateTable>(query->parse)) {
        // create table;
        std::vector<ColDef> col_defs;
        for (auto &field : x->fields) {
            if (auto sv_col_def = std::dynamic_pointer_cast<ast::ColDef>(field)) {
                ColDef col_def = {.name = sv_col_def->col_name,
                                  .type = interp_sv_type(sv_col_def->type_len->type),
                                  .len = sv_col_def->type_len->len};
                col_defs.push_back(col_def);
            } else {
                throw InternalError("Unexpected field type");
            }
        }
        plannerRoot = std::make_shared<DDLPlan>(T_CreateTable, x->tab_name, std::vector<std::string>(), col_defs);
    } else if (auto x = std::dynamic_pointer_cast<ast::DropTable>(query->parse)) {
        // drop table;
        plannerRoot = std::make_shared<DDLPlan>(T_DropTable, x->tab_name, std::vector<std::string>(), std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::CreateIndex>(query->parse)) {
        // create index;
        plannerRoot = std::make_shared<DDLPlan>(T_CreateIndex, x->tab_name, x->col_names, std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::DropIndex>(query->parse)) {
        // drop index
        plannerRoot = std::make_shared<DDLPlan>(T_DropIndex, x->tab_name, x->col_names, std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::InsertStmt>(query->parse)) {
        // insert;
        plannerRoot = std::make_shared<DMLPlan>(T_Insert, std::shared_ptr<Plan>(),  x->tab_name,  
                                                    query->values, std::vector<Condition>(), std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::DeleteStmt>(query->parse)) {
        // delete;
        // 生成表扫描方式
        std::shared_ptr<Plan> table_scan_executors;
        // 只有一张表，不需要进行物理优化了
        // int index_no = get_indexNo(x->tab_name, query->conds);
        std::vector<std::string> index_col_names;
        bool index_exist = get_index_cols(x->tab_name, query->conds, index_col_names);
        
        if (index_exist == false) {  // 该表没有索引
            index_col_names.clear();
            table_scan_executors = 
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        }

        plannerRoot = std::make_shared<DMLPlan>(T_Delete, table_scan_executors, x->tab_name,  
                                                std::vector<Value>(), query->conds, std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::UpdateStmt>(query->parse)) {
        // update;
        // 生成表扫描方式
        std::shared_ptr<Plan> table_scan_executors;
        // 只有一张表，不需要进行物理优化了
        // int index_no = get_indexNo(x->tab_name, query->conds);
        std::vector<std::string> index_col_names;
        bool index_exist = get_index_cols(x->tab_name, query->conds, index_col_names);

        if (index_exist == false) {  // 该表没有索引
        index_col_names.clear();
            table_scan_executors = 
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        }
        plannerRoot = std::make_shared<DMLPlan>(T_Update, table_scan_executors, x->tab_name,
                                                     std::vector<Value>(), query->conds, 
                                                     query->set_clauses);
    } else if (auto x = std::dynamic_pointer_cast<ast::UnionStmt>(query->parse)) {
        // UNION：为各分支生成子计划，外层套Union与可选的排序
        std::vector<std::shared_ptr<Plan>> subplans;
        for (auto &subq : query->union_queries) {
            subplans.push_back(generate_select_plan(subq, context));
        }
        std::shared_ptr<Plan> plan = std::make_shared<UnionPlan>(T_Union, std::move(subplans));
        if (!query->union_order_cols.empty()) {
            plan = std::make_shared<SortPlan>(T_Sort, std::move(plan), query->union_order_cols,
                                              query->union_order_descs, -1);
        }
        plannerRoot = std::make_shared<DMLPlan>(T_select, plan, std::string(), std::vector<Value>(),
                                                std::vector<Condition>(), std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse)) {

        std::shared_ptr<plannerInfo> root = std::make_shared<plannerInfo>(x);
        bool is_explain = query->is_explain;
        bool is_select_star = query->is_select_star;
        auto tab_to_alias = query->tab_to_alias;
        // 生成select语句的查询执行计划
        std::shared_ptr<Plan> projection = generate_select_plan(std::move(query), context);
        auto dml_plan = std::make_shared<DMLPlan>(T_select, projection, std::string(), std::vector<Value>(),
                                                    std::vector<Condition>(), std::vector<SetClause>());
        dml_plan->is_explain_ = is_explain;
        dml_plan->is_select_star_ = is_select_star;
        dml_plan->tab_to_alias_ = std::move(tab_to_alias);
        plannerRoot = dml_plan;
    } else {
        throw InternalError("Unexpected AST root");
    }
    return plannerRoot;
}