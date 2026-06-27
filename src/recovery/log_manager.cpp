/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include <cstring>
#include "log_manager.h"

/**
 * @description: 添加日志记录到日志缓冲区中，并返回日志记录号
 * @param {LogRecord*} log_record 要写入缓冲区的日志记录
 * @return {lsn_t} 返回该日志的日志记录号
 */
lsn_t LogManager::add_log_to_buffer(LogRecord* log_record) {
    std::scoped_lock lock{latch_};
    // 缓冲区放不下时先把已有内容刷盘
    if (log_buffer_.is_full(log_record->log_tot_len_)) {
        if (log_buffer_.offset_ > 0) {
            disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
            log_buffer_.offset_ = 0;
        }
    }
    log_record->lsn_ = global_lsn_++;
    log_record->serialize(log_buffer_.buffer_ + log_buffer_.offset_);
    log_buffer_.offset_ += log_record->log_tot_len_;
    return log_record->lsn_;
}

/**
 * @description: 把日志缓冲区的内容刷到磁盘中，由于目前只设置了一个缓冲区，因此需要阻塞其他日志操作
 */
void LogManager::flush_log_to_disk() {
    std::scoped_lock lock{latch_};
    if (log_buffer_.offset_ > 0) {
        disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
        log_buffer_.offset_ = 0;
        persist_lsn_.store(global_lsn_.load() - 1);
    }
}

/**
 * 组提交：保证lsn<=my_lsn的日志已落盘后返回。
 * 首个进入者作为leader执行一次合并刷盘（把缓冲中所有已入队的提交记录一并带下），
 * 刷盘期间到达的提交者在条件变量上等待，由下一任leader带下——
 * 并发提交的N次write()合并为~1次（对标InnoDB group commit）
 */
void LogManager::group_commit_flush(lsn_t my_lsn) {
    if (my_lsn == INVALID_LSN) {
        return;
    }
    std::unique_lock<std::mutex> lk(gc_mtx_);
    while (persist_lsn_.load() < my_lsn) {
        if (!gc_flushing_) {
            gc_flushing_ = true;
            lk.unlock();
            flush_log_to_disk();
            lk.lock();
            gc_flushing_ = false;
            gc_cv_.notify_all();
        } else {
            gc_cv_.wait(lk);
        }
    }
}
