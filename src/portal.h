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

#include <cerrno>
#include <cstring>
#include <string>
#include "optimizer/plan.h"
#include "execution/executor_abstract.h"
#include "execution/executor_nestedloop_join.h"
#include "execution/executor_projection.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_index_scan.h"
#include "execution/executor_update.h"
#include "execution/executor_insert.h"
#include "execution/executor_delete.h"
#include "execution/execution_sort.h"
#include "execution/executor_aggregation.h"
#include "execution/executor_union.h"
#include "common/common.h"

typedef enum portalTag{
    PORTAL_Invalid_Query = 0,
    PORTAL_ONE_SELECT,
    PORTAL_DML_WITHOUT_SELECT,
    PORTAL_MULTI_QUERY,
    PORTAL_CMD_UTILITY
} portalTag;


struct PortalStmt {
    portalTag tag;
    
    std::vector<TabCol> sel_cols;
    std::unique_ptr<AbstractExecutor> root;
    std::shared_ptr<Plan> plan;
    
    PortalStmt(portalTag tag_, std::vector<TabCol> sel_cols_, std::unique_ptr<AbstractExecutor> root_, std::shared_ptr<Plan> plan_) :
            tag(tag_), sel_cols(std::move(sel_cols_)), root(std::move(root_)), plan(std::move(plan_)) {}
};

class Portal
{
   private:
    SmManager *sm_manager_;
    

   public:
    Portal(SmManager *sm_manager) : sm_manager_(sm_manager){}
    ~Portal(){}

    // 将查询执行计划转换成对应的算子树
    std::shared_ptr<PortalStmt> start(std::shared_ptr<Plan> plan, Context *context)
    {
        // 这里可以将select进行拆分，例如：一个select，带有return的select等
        if (auto x = std::dynamic_pointer_cast<OtherPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(),plan);
        } else if(auto x = std::dynamic_pointer_cast<SetKnobPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan); 
        } else if (auto x = std::dynamic_pointer_cast<DDLPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_MULTI_QUERY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(),plan);
        } else if (auto x = std::dynamic_pointer_cast<DMLPlan>(plan)) {
            switch(x->tag) {
                case T_select:
                {
                    // SER事务的SELECT需要记录读集/谓词读
                    context->record_ssi_reads_ = true;
                    // 根节点可能是Projection/Agg/Union，或Sort(...)，从中取输出列标题
                    std::vector<TabCol> sel_cols;
                    std::shared_ptr<Plan> caption_plan = x->subplan_;
                    if (auto sp = std::dynamic_pointer_cast<SortPlan>(caption_plan)) {
                        caption_plan = sp->subplan_;
                    }
                    if (auto up = std::dynamic_pointer_cast<UnionPlan>(caption_plan)) {
                        // UNION输出列名继承第一个分支
                        caption_plan = up->subplans_[0];
                        if (auto sp2 = std::dynamic_pointer_cast<SortPlan>(caption_plan)) {
                            caption_plan = sp2->subplan_;
                        }
                    }
                    if (auto pp = std::dynamic_pointer_cast<ProjectionPlan>(caption_plan)) {
                        sel_cols = pp->sel_cols_;
                    } else if (auto ap = std::dynamic_pointer_cast<AggPlan>(caption_plan)) {
                        sel_cols = ap->sel_cols_;
                    }
                    std::unique_ptr<AbstractExecutor> root =
                        convert_plan_executor(x->subplan_, context, ScanLockHint::SELECT_POINT_X);
                    return std::make_shared<PortalStmt>(PORTAL_ONE_SELECT, std::move(sel_cols), std::move(root), plan);
                }

                case T_Update:
                {
                    std::unique_ptr<AbstractExecutor> scan =
                        convert_plan_executor(x->subplan_, context, ScanLockHint::DML_X);
                    std::vector<Rid> rids;
                    for (scan->beginTuple(); !scan->is_end(); scan->nextTuple()) {
                        rids.push_back(scan->rid());
                    }
                    std::unique_ptr<AbstractExecutor> root =std::make_unique<UpdateExecutor>(sm_manager_, 
                                                            x->tab_name_, x->set_clauses_, x->conds_, rids, context);
                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }
                case T_Delete:
                {
                    std::unique_ptr<AbstractExecutor> scan =
                        convert_plan_executor(x->subplan_, context, ScanLockHint::DML_X);
                    std::vector<Rid> rids;
                    for (scan->beginTuple(); !scan->is_end(); scan->nextTuple()) {
                        rids.push_back(scan->rid());
                    }

                    std::unique_ptr<AbstractExecutor> root =
                        std::make_unique<DeleteExecutor>(sm_manager_, x->tab_name_, x->conds_, rids, context);

                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }

                case T_Insert:
                {
                    std::unique_ptr<AbstractExecutor> root =
                            std::make_unique<InsertExecutor>(sm_manager_, x->tab_name_, x->values_, context);
            
                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }


                default:
                    throw InternalError("Unexpected field type");
                    break;
            }
        } else {
            throw InternalError("Unexpected field type");
        }
        return nullptr;
    }

    // 遍历算子树并执行算子生成执行结果
    void run(std::shared_ptr<PortalStmt> portal, QlManager* ql, txn_id_t *txn_id, Context *context){
        switch(portal->tag) {
            case PORTAL_ONE_SELECT:
            {
                auto dml = std::dynamic_pointer_cast<DMLPlan>(portal->plan);
                if (dml != nullptr && dml->is_explain_) {
                    ql->explain_select(std::move(portal->root), dml, context);
                } else {
                    // UNION查询的float输出采用紧凑格式（560而非560.000000）
                    bool compact_float = false;
                    if (dml != nullptr) {
                        std::shared_ptr<Plan> p = dml->subplan_;
                        if (auto sp = std::dynamic_pointer_cast<SortPlan>(p)) {
                            p = sp->subplan_;
                        }
                        compact_float = (std::dynamic_pointer_cast<UnionPlan>(p) != nullptr);
                    }
                    ql->select_from(std::move(portal->root), std::move(portal->sel_cols), context, compact_float);
                }
                break;
            }

            case PORTAL_DML_WITHOUT_SELECT:
            {
                ql->run_dml(std::move(portal->root));
                break;
            }
            case PORTAL_MULTI_QUERY:
            {
                ql->run_mutli_query(portal->plan, context);
                break;
            }
            case PORTAL_CMD_UTILITY:
            {
                ql->run_cmd_utility(portal->plan, txn_id, context);
                break;
            }
            default:
            {
                throw InternalError("Unexpected field type");
            }
        }
    }

    // 清空资源
    void drop(){}


    std::unique_ptr<AbstractExecutor> convert_plan_executor(std::shared_ptr<Plan> plan, Context *context,
                                                            ScanLockHint lock_hint = ScanLockHint::SELECT_S)
    {
        if(auto x = std::dynamic_pointer_cast<ProjectionPlan>(plan)){
            return std::make_unique<ProjectionExecutor>(convert_plan_executor(x->subplan_, context, lock_hint),
                                                        x->sel_cols_);
        } else if(auto x = std::dynamic_pointer_cast<ScanPlan>(plan)) {
            if(x->tag == T_SeqScan) {
                return std::make_unique<SeqScanExecutor>(sm_manager_, x->tab_name_, x->conds_, context, lock_hint);
            }
            else {
                // 索引扫描的条件包含普通谓词与INLJ运行时绑定的连接条件
                std::vector<Condition> all_conds = x->conds_;
                all_conds.insert(all_conds.end(), x->runtime_conds_.begin(), x->runtime_conds_.end());
                return std::make_unique<IndexScanExecutor>(sm_manager_, x->tab_name_, all_conds, x->index_col_names_,
                                                           context, lock_hint);
            }
        } else if(auto x = std::dynamic_pointer_cast<JoinPlan>(plan)) {
            // 连接子树的读一律S锁（保守X仅用于单表点查RMW形态）
            std::unique_ptr<AbstractExecutor> left = convert_plan_executor(x->left_, context, ScanLockHint::SELECT_S);
            std::unique_ptr<AbstractExecutor> right = convert_plan_executor(x->right_, context, ScanLockHint::SELECT_S);
            // 注意conds_只能拷贝不能move，EXPLAIN渲染计划树时还需要读取连接条件
            std::unique_ptr<AbstractExecutor> join = std::make_unique<NestedLoopJoinExecutor>(
                                std::move(left),
                                std::move(right), x->conds_);
            return join;
        } else if(auto x = std::dynamic_pointer_cast<SortPlan>(plan)) {
            return std::make_unique<SortExecutor>(convert_plan_executor(x->subplan_, context, lock_hint),
                                            x->sel_cols_, x->is_descs_, x->limit_);
        } else if(auto x = std::dynamic_pointer_cast<AggPlan>(plan)) {
            return std::make_unique<AggregationExecutor>(convert_plan_executor(x->subplan_, context, lock_hint),
                                            x->sel_cols_, x->group_bys_, x->havings_);
        } else if(auto x = std::dynamic_pointer_cast<UnionPlan>(plan)) {
            std::vector<std::unique_ptr<AbstractExecutor>> children;
            for (auto &subplan : x->subplans_) {
                children.push_back(convert_plan_executor(subplan, context, ScanLockHint::SELECT_S));
            }
            return std::make_unique<UnionExecutor>(std::move(children));
        }
        return nullptr;
    }

};