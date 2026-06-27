/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "execution_manager.h"

#include <sys/stat.h>

#include "executor_delete.h"
#include "executor_index_scan.h"
#include "executor_insert.h"
#include "executor_nestedloop_join.h"
#include "executor_projection.h"
#include "executor_seq_scan.h"
#include "executor_update.h"
#include "common/output_file.h"
#include "common/plan_cache.h"
#include "explain_printer.h"
#include "index/ix.h"
#include "record_printer.h"

const char *help_info = "Supported SQL syntax:\n"
                   "  command ;\n"
                   "command:\n"
                   "  CREATE TABLE table_name (column_name type [, column_name type ...])\n"
                   "  DROP TABLE table_name\n"
                   "  CREATE INDEX table_name (column_name)\n"
                   "  DROP INDEX table_name (column_name)\n"
                   "  INSERT INTO table_name VALUES (value [, value ...])\n"
                   "  DELETE FROM table_name [WHERE where_clause]\n"
                   "  UPDATE table_name SET column_name = value [, column_name = value ...] [WHERE where_clause]\n"
                   "  SELECT selector FROM table_name [WHERE where_clause]\n"
                   "type:\n"
                   "  {INT | FLOAT | CHAR(n)}\n"
                   "where_clause:\n"
                   "  condition [AND condition ...]\n"
                   "condition:\n"
                   "  column op {column | value}\n"
                   "column:\n"
                   "  [table_name.]column_name\n"
                   "op:\n"
                   "  {= | <> | < | > | <= | >=}\n"
                   "selector:\n"
                   "  {* | column [, column ...]}\n";

// 主要负责执行DDL语句
void QlManager::run_mutli_query(std::shared_ptr<Plan> plan, Context *context){
    // 任何DDL使全部连接的计划缓存失效（表结构/索引选择可能改变）
    PlanCache::bump_ddl_version();
    if (auto x = std::dynamic_pointer_cast<DDLPlan>(plan)) {
        switch(x->tag) {
            case T_CreateTable:
            {
                sm_manager_->create_table(x->tab_name_, x->cols_, context);
                break;
            }
            case T_DropTable:
            {
                sm_manager_->drop_table(x->tab_name_, context);
                break;
            }
            case T_CreateIndex:
            {
                sm_manager_->create_index(x->tab_name_, x->tab_col_names_, context);
                break;
            }
            case T_DropIndex:
            {
                sm_manager_->drop_index(x->tab_name_, x->tab_col_names_, context);
                break;
            }
            default:
                throw InternalError("Unexpected field type");
                break;  
        }
    }
}

// 执行help; show tables; desc table; begin; commit; abort;语句
void QlManager::run_cmd_utility(std::shared_ptr<Plan> plan, txn_id_t *txn_id, Context *context) {
    if (auto x = std::dynamic_pointer_cast<OtherPlan>(plan)) {
        switch(x->tag) {
            case T_Help:
            {
                memcpy(context->data_send_ + *(context->offset_), help_info, strlen(help_info));
                *(context->offset_) = strlen(help_info);
                break;
            }
            case T_ShowTable:
            {
                sm_manager_->show_tables(context);
                break;
            }
            case T_ShowIndex:
            {
                sm_manager_->show_index(x->tab_name_, context);
                break;
            }
            case T_DescTable:
            {
                sm_manager_->desc_table(x->tab_name_, context);
                break;
            }
            case T_Transaction_begin:
            {
                // 显示开启一个事务
                context->txn_->set_txn_mode(true);
                break;
            }  
            case T_Transaction_commit:
            {
                context->txn_ = txn_mgr_->get_transaction(*txn_id);
                txn_mgr_->commit(context->txn_, context->log_mgr_);
                break;
            }    
            case T_Transaction_rollback:
            {
                context->txn_ = txn_mgr_->get_transaction(*txn_id);
                txn_mgr_->abort(context->txn_, context->log_mgr_);
                break;
            }    
            case T_Transaction_abort:
            {
                context->txn_ = txn_mgr_->get_transaction(*txn_id);
                txn_mgr_->abort(context->txn_, context->log_mgr_);
                break;
            }
            case T_CreateStaticCheckpoint:
            {
                // 静态检查点：
                // (1) quiesce——阻塞新事务、等待活跃事务终结后再做检查点。
                //     并发负载下若不静止，未提交写会被刷盘且其undo日志在检查点之前被
                //     恢复跳过，崩溃后出现半截事务（t_crash_concurrent.py曾抓出此bug）
                txn_mgr_->quiesce_begin(context->txn_);
                // (2) 把仍保留在日志缓冲区中的内容写入日志文件
                context->log_mgr_->flush_log_to_disk();
                // (3) 把当前数据库缓冲区中的内容（脏页/文件头/元数据）写入数据库
                sm_manager_->flush_all();
                // (4) 在日志文件中写入一个检查点记录并刷盘
                CheckpointLogRecord ckpt_log;
                context->log_mgr_->add_log_to_buffer(&ckpt_log);
                context->log_mgr_->flush_log_to_disk();
                // (5) 把日志文件中检查点记录之后的位置写入重新启动文件
                struct stat st;
                int log_size = (stat(LOG_FILE_NAME.c_str(), &st) == 0) ? (int)st.st_size : 0;
                std::ofstream restart_file("checkpoint.meta", std::ios::out | std::ios::trunc);
                restart_file << log_size;
                restart_file.close();
                txn_mgr_->quiesce_end();
                break;
            }
            default:
                throw InternalError("Unexpected field type");
                break;
        }

    } else if(auto x = std::dynamic_pointer_cast<SetKnobPlan>(plan)) {
        switch (x->set_knob_type_)
        {
        case ast::SetKnobType::EnableNestLoop: {
            planner_->set_enable_nestedloop_join(x->bool_value_);
            break;
        }
        case ast::SetKnobType::EnableSortMerge: {
            planner_->set_enable_sortmerge_join(x->bool_value_);
            break;
        }
        default: {
            throw RMDBError("Not implemented!\n");
            break;
        }
        }
    }
}

// 执行select语句，select语句的输出除了需要返回客户端外，还需要写入output.txt文件中
void QlManager::select_from(std::unique_ptr<AbstractExecutor> executorTreeRoot, std::vector<TabCol> sel_cols,
                            Context *context, bool compact_float) {
    std::vector<std::string> captions;
    captions.reserve(sel_cols.size());
    for (auto &sel_col : sel_cols) {
        // 有as别名时显示别名
        captions.push_back(sel_col.alias.empty() ? sel_col.col_name : sel_col.alias);
    }

    // Print header into buffer
    RecordPrinter rec_printer(sel_cols.size());
    rec_printer.print_separator(context);
    rec_printer.print_record(captions, context);
    rec_printer.print_separator(context);
    // print header into file（语句级累积，结束时单次写入持久流）
    std::string out_buf;
    out_buf += "|";
    for(size_t i = 0; i < captions.size(); ++i) {
        out_buf += " ";
        out_buf += captions[i];
        out_buf += " |";
    }
    out_buf += "\n";

    // Print records
    size_t num_rec = 0;
    // 执行query_plan
    for (executorTreeRoot->beginTuple(); !executorTreeRoot->is_end(); executorTreeRoot->nextTuple()) {
        auto Tuple = executorTreeRoot->Next();
        std::vector<std::string> columns;
        for (auto &col : executorTreeRoot->cols()) {
            std::string col_str;
            char *rec_buf = Tuple->data + col.offset;
            if (col.type == TYPE_INT) {
                col_str = std::to_string(*(int *)rec_buf);
            } else if (col.type == TYPE_FLOAT) {
                if (compact_float) {
                    // UNION输出采用紧凑格式：560而非560.000000
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%g", *(float *)rec_buf);
                    col_str = buf;
                } else {
                    col_str = std::to_string(*(float *)rec_buf);
                }
            } else if (col.type == TYPE_STRING) {
                col_str = std::string((char *)rec_buf, col.len);
                col_str.resize(strlen(col_str.c_str()));
            }
            columns.push_back(col_str);
        }
        // print record into buffer
        rec_printer.print_record(columns, context);
        // print record into file
        out_buf += "|";
        for(size_t i = 0; i < columns.size(); ++i) {
            out_buf += " ";
            out_buf += columns[i];
            out_buf += " |";
        }
        out_buf += "\n";
        num_rec++;
    }
    OutputFile::write(out_buf);
    // Print footer into buffer
    rec_printer.print_separator(context);
    // Print record count into buffer
    RecordPrinter::print_record_count(num_rec, context);
}

// 执行DML语句
void QlManager::run_dml(std::unique_ptr<AbstractExecutor> exec){
    exec->Next();
}

// EXPLAIN ANALYZE：执行整棵执行器树以收集运行时统计，输出优化后的计划树与rows统计
void QlManager::explain_select(std::unique_ptr<AbstractExecutor> executorTreeRoot, std::shared_ptr<DMLPlan> plan,
                               Context *context) {
    // 完整执行查询（不输出结果集），收集每个节点的运行时行数
    for (executorTreeRoot->beginTuple(); !executorTreeRoot->is_end(); executorTreeRoot->nextTuple()) {
        executorTreeRoot->Next();
    }
    // 渲染计划树
    std::vector<TabCol> all_sel_cols;
    if (auto p = std::dynamic_pointer_cast<ProjectionPlan>(plan->subplan_)) {
        all_sel_cols = p->sel_cols_;
    } else if (auto sp = std::dynamic_pointer_cast<SortPlan>(plan->subplan_)) {
        if (auto p2 = std::dynamic_pointer_cast<ProjectionPlan>(sp->subplan_)) {
            all_sel_cols = p2->sel_cols_;
        }
    }
    std::vector<Condition> all_join_conds;
    ExplainPrinter::collect_join_conds(plan->subplan_.get(), all_join_conds);
    ExplainPrinter printer(plan->tab_to_alias_, plan->is_select_star_, all_sel_cols, all_join_conds);
    std::string text = printer.print(plan->subplan_.get(), executorTreeRoot.get());

    // 输出到客户端buffer
    memcpy(context->data_send_ + *(context->offset_), text.c_str(), text.length());
    *(context->offset_) += text.length();
    // 输出到output.txt
    OutputFile::write(text);
}