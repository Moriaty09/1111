/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "log_recovery.h"

#include <fstream>

/**
 * @description: analyze阶段，需要获得脏页表（DPT）和未完成的事务列表（ATT）。
 * 本实现从重新启动文件记录的最近检查点位置开始扫描日志，
 * 把有commit日志的事务加入redo list，有begin但未提交的事务加入undo list。
 */
void RecoveryManager::analyze() {
    logs_.clear();
    committed_txns_.clear();
    undo_txns_.clear();

    // 从重新启动文件中找到最后一个检查点在日志文件中的位置（没有则从头开始）
    int start_offset = 0;
    {
        std::ifstream restart_file("checkpoint.meta");
        if (restart_file.good()) {
            restart_file >> start_offset;
            if (restart_file.fail() || start_offset < 0) {
                start_offset = 0;
            }
        }
    }

    // 从检查点开始扫描所有日志记录
    int offset = start_offset;
    while (true) {
        int bytes = disk_manager_->read_log(buffer_.buffer_, LOG_BUFFER_SIZE, offset);
        if (bytes <= 0) {
            break;
        }
        int pos = 0;
        while (pos + LOG_HEADER_SIZE <= bytes) {
            uint32_t tot_len = *reinterpret_cast<uint32_t *>(buffer_.buffer_ + pos + OFFSET_LOG_TOT_LEN);
            if (tot_len < (uint32_t)LOG_HEADER_SIZE || pos + (int)tot_len > bytes) {
                break;  // 不完整的记录（可能crash时写了一半），留到下一轮重读或终止
            }
            LogType type = *reinterpret_cast<LogType *>(buffer_.buffer_ + pos);
            std::unique_ptr<LogRecord> log;
            switch (type) {
                case LogType::begin: log = std::make_unique<BeginLogRecord>(); break;
                case LogType::commit: log = std::make_unique<CommitLogRecord>(); break;
                case LogType::ABORT: log = std::make_unique<AbortLogRecord>(); break;
                case LogType::INSERT: log = std::make_unique<InsertLogRecord>(); break;
                case LogType::DELETE: log = std::make_unique<DeleteLogRecord>(); break;
                case LogType::UPDATE: log = std::make_unique<UpdateLogRecord>(); break;
                case LogType::CHECKPOINT: log = std::make_unique<CheckpointLogRecord>(); break;
                default: log = nullptr; break;
            }
            if (log == nullptr) {
                pos = bytes;  // 未知类型，终止解析
                break;
            }
            log->deserialize(buffer_.buffer_ + pos);
            pos += tot_len;
            logs_.push_back(std::move(log));
        }
        if (pos == 0) {
            break;  // 无法继续推进（剩余字节不足一条记录头）
        }
        offset += pos;
    }

    // 构建redo list与undo list。
    // 有abort日志的事务必须从undo list剔除：其在线回滚已把补偿写完成（崩溃前未刷盘的
    // 前向写从未到达磁盘页），且回滚释放行锁后同一行可能已被更晚的事务提交新值——
    // 恢复期再按其日志旧值undo会覆盖掉后续已提交的写（并发死锁中止场景，
    // t_crash_concurrent.py的转账守恒曾抓出此bug）
    for (auto &log : logs_) {
        switch (log->log_type_) {
            case LogType::begin:
                undo_txns_.insert(log->log_tid_);
                break;
            case LogType::commit:
                undo_txns_.erase(log->log_tid_);
                committed_txns_.insert(log->log_tid_);
                break;
            case LogType::ABORT:
                undo_txns_.erase(log->log_tid_);
                break;
            default:
                break;
        }
    }
    std::cout << "recovery analyze: start_offset=" << start_offset << " logs=" << logs_.size()
              << " committed_txns=" << committed_txns_.size() << " undo_txns=" << undo_txns_.size() << "\n";
}

/**
 * @description: 重做所有未落盘的操作：按日志顺序重放已提交事务的写操作（操作幂等）
 */
void RecoveryManager::redo() {
    for (auto &log : logs_) {
        if (committed_txns_.count(log->log_tid_) == 0) {
            continue;
        }
        redo_log(log.get());
    }
}

/**
 * @description: 回滚未完成的事务：逆序撤销undo list中事务的写操作（操作幂等）
 */
void RecoveryManager::undo() {
    for (auto it = logs_.rbegin(); it != logs_.rend(); ++it) {
        if (undo_txns_.count((*it)->log_tid_) == 0) {
            continue;
        }
        undo_log(it->get());
    }
    // 数据恢复完成后重建所有索引并刷盘，保证重启后立即处于一致状态
    rebuild_indexes();
    sm_manager_->flush_all();
}

void RecoveryManager::ensure_page_exists(RmFileHandle* fh, int page_no) {
    while (fh->get_file_hdr().num_pages <= page_no) {
        RmPageHandle page_handle = fh->create_new_page_handle();
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), true);
    }
}

void RecoveryManager::redo_log(LogRecord* log) {
    if (log->log_type_ == LogType::INSERT) {
        auto *x = static_cast<InsertLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        ensure_page_exists(fh, x->rid_.page_no);
        fh->insert_record(x->rid_, x->insert_value_.data);
    } else if (log->log_type_ == LogType::DELETE) {
        auto *x = static_cast<DeleteLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        if (x->rid_.page_no < fh->get_file_hdr().num_pages && fh->is_record(x->rid_)) {
            fh->delete_record(x->rid_, nullptr);
        }
    } else if (log->log_type_ == LogType::UPDATE) {
        auto *x = static_cast<UpdateLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        ensure_page_exists(fh, x->rid_.page_no);
        fh->insert_record(x->rid_, x->new_value_.data);  // 指定位置写入（幂等覆盖）
    }
}

void RecoveryManager::undo_log(LogRecord* log) {
    if (log->log_type_ == LogType::INSERT) {
        auto *x = static_cast<InsertLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        if (x->rid_.page_no < fh->get_file_hdr().num_pages && fh->is_record(x->rid_)) {
            fh->delete_record(x->rid_, nullptr);
        }
    } else if (log->log_type_ == LogType::DELETE) {
        auto *x = static_cast<DeleteLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        ensure_page_exists(fh, x->rid_.page_no);
        fh->insert_record(x->rid_, x->delete_value_.data);
    } else if (log->log_type_ == LogType::UPDATE) {
        auto *x = static_cast<UpdateLogRecord *>(log);
        std::string tab(x->table_name_, x->table_name_size_);
        if (sm_manager_->fhs_.count(tab) == 0) return;
        auto fh = sm_manager_->fhs_.at(tab).get();
        ensure_page_exists(fh, x->rid_.page_no);
        fh->insert_record(x->rid_, x->old_value_.data);  // 恢复旧值（幂等覆盖）
    }
}

void RecoveryManager::rebuild_indexes() {
    for (auto &entry : sm_manager_->db_.get_tables()) {
        auto &tab = entry.second;
        if (tab.indexes.empty()) {
            continue;
        }
        // 收集索引列名后删除并重建（索引文件在crash后可能不一致）
        std::vector<std::vector<std::string>> index_col_names;
        for (auto &index : tab.indexes) {
            std::vector<std::string> col_names;
            for (auto &col : index.cols) {
                col_names.push_back(col.name);
            }
            index_col_names.push_back(std::move(col_names));
        }
        for (auto &col_names : index_col_names) {
            sm_manager_->drop_index(tab.name, col_names, nullptr);
        }
        for (auto &col_names : index_col_names) {
            sm_manager_->create_index(tab.name, col_names, nullptr);
        }
    }
}
