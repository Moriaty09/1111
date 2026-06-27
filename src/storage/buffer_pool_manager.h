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
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cassert>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

#include "disk_manager.h"
#include "errors.h"
#include "page.h"
#include "replacer/lru_replacer.h"
#include "replacer/replacer.h"

class BufferPoolManager {
   private:
    /* 分片（lock striping，对标InnoDB buffer pool instances）：
     * 每个shard拥有独立的{latch, page_table, free_list, replacer}与一段静态划分的帧子集；
     * 页面按PageId哈希固定归属某shard，victim只在本shard内找，帧不跨shard迁移。
     * 小池（<1024，unit_test场景）退化为单shard，行为与未分片完全一致 */
    struct BpmShard {
        std::mutex latch;
        std::unordered_map<PageId, frame_id_t, PageIdHash> page_table;
        std::list<frame_id_t> free_list;
        std::unique_ptr<Replacer> replacer;
    };
    static constexpr int BPM_MAX_SHARDS = 16;  // 2的幂

    size_t pool_size_;      // buffer_pool中可容纳页面的个数，即帧的个数
    Page *pages_;           // buffer_pool中的Page对象数组，在构造空间中申请内存空间，在析构函数中释放，大小为BUFFER_POOL_SIZE
    std::unordered_map<PageId, frame_id_t, PageIdHash> page_table_; // （保留成员，分片后未使用）
    std::list<frame_id_t> free_list_;   // （保留成员，分片后未使用）
    DiskManager *disk_manager_;
    Replacer *replacer_;    // （保留成员，分片后未使用）
    std::mutex latch_;      // （保留成员，分片后未使用）
    bool use_mmap_ = true;  // pages_是否来自mmap（失败时回退new[]）
    int shard_cnt_ = 1;
    BpmShard shards_[BPM_MAX_SHARDS];

    BpmShard &shard_of(const PageId &id) {
        return shards_[PageIdHash()(id) & (shard_cnt_ - 1)];
    }

   public:
    BufferPoolManager(size_t pool_size, DiskManager *disk_manager)
        : pool_size_(pool_size), disk_manager_(disk_manager) {
        // 为buffer pool分配一块连续的内存空间。
        // 用mmap匿名映射替代new Page[]：内核按需零填充，避免启动期对全池(256MB)做memset。
        // 全零内存与Page构造后的状态等价（data_清零、is_dirty_=false、pin_count_=0）；
        // id_在帧被update_page分配前从不被读取，零值无影响。
        pages_ = static_cast<Page *>(mmap(nullptr, sizeof(Page) * pool_size_, PROT_READ | PROT_WRITE,
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (pages_ == MAP_FAILED) {
            pages_ = new Page[pool_size_];
            use_mmap_ = false;
        }
        replacer_ = new LRUReplacer(pool_size_);
        shard_cnt_ = pool_size_ >= 1024 ? BPM_MAX_SHARDS : 1;
        for (int s = 0; s < shard_cnt_; ++s) {
            shards_[s].replacer = std::make_unique<LRUReplacer>(pool_size_);
        }
        // 帧按round-robin静态划分给各shard
        for (size_t i = 0; i < pool_size_; ++i) {
            shards_[i % shard_cnt_].free_list.emplace_back(static_cast<frame_id_t>(i));
        }
    }

    ~BufferPoolManager() {
        if (use_mmap_) {
            munmap(pages_, sizeof(Page) * pool_size_);
        } else {
            delete[] pages_;
        }
        delete replacer_;
    }

    /**
     * @description: 将目标页面标记为脏页
     * @param {Page*} page 脏页
     */
    static void mark_dirty(Page* page) { page->is_dirty_ = true; }

   public: 
    Page* fetch_page(PageId page_id);

    bool unpin_page(PageId page_id, bool is_dirty);

    bool flush_page(PageId page_id);

    Page* new_page(PageId* page_id);

    bool delete_page(PageId page_id);

    void flush_all_pages(int fd);

   private:
    bool find_victim_page(frame_id_t* frame_id);  // （保留接口，分片后未使用）

    bool find_victim_page(BpmShard &shard, frame_id_t* frame_id);

    void update_page(Page* page, PageId new_page_id, frame_id_t new_frame_id);  // （保留接口，分片后未使用）

    void update_page(BpmShard &shard, Page* page, PageId new_page_id, frame_id_t new_frame_id);
};
