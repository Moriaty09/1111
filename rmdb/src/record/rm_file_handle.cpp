/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "rm_file_handle.h"

#include "common/context.h"

/**
 * @description: 获取当前表中记录号为rid的记录
 * @param {Rid&} rid 记录号，指定记录的位置
 * @param {Context*} context
 * @return {unique_ptr<RmRecord>} rid对应的记录对象指针
 */
/**
 * @description: 把记录读入调用方提供的缓冲（扫描热路径用，免每行make_unique+扩容）
 * @return {bool} 记录存在且已拷贝返回true；slot为空返回false
 */
bool RmFileHandle::get_record_into(const Rid& rid, RmRecord* out) const {
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        return false;
    }
    if (!out->allocated_ || out->size != file_hdr_.record_size) {
        if (out->allocated_) {
            delete[] out->data;
        }
        out->data = new char[file_hdr_.record_size];
        out->size = file_hdr_.record_size;
        out->allocated_ = true;
    }
    memcpy(out->data, page_handle.get_slot(rid.slot_no), file_hdr_.record_size);
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
    return true;
}

std::unique_ptr<RmRecord> RmFileHandle::get_record(const Rid& rid, Context* context) const {
    // 1. 获取指定记录所在的page handle
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        throw RecordNotFoundError(rid.page_no, rid.slot_no);
    }
    // 2. 初始化一个指向RmRecord的指针（赋值其内部的data和size）
    auto record = std::make_unique<RmRecord>(file_hdr_.record_size);
    memcpy(record->data, page_handle.get_slot(rid.slot_no), file_hdr_.record_size);
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
    return record;
}

/**
 * @description: 在当前表中插入一条记录，不指定插入位置
 * @param {char*} buf 要插入的记录的数据
 * @param {Context*} context
 * @return {Rid} 插入的记录的记录号（位置）
 */
Rid RmFileHandle::insert_record(char* buf, Context* context) {
    // 槽位分配涉及bitmap扫描+页头+first_free_page链的非原子修改，必须互斥
    // （并发insert曾出现两线程取得同一槽互相覆盖，见tpcc_bench N=16一致性检验）
    std::lock_guard<std::mutex> alloc_lock(alloc_latch_);
    bool locking = context != nullptr && context->lock_mgr_ != nullptr && context->txn_ != nullptr &&
                   !context->txn_->is_mvcc();
    // 1. 获取当前未满的page handle
    RmPageHandle page_handle = create_page_handle();
    // 2. 在page handle中找到空闲slot位置。
    // SS2PL：必须在置bitmap（行对扫描可见）之前持有该rid的X锁，消除"插入可见但未上锁"
    // 的窗口（并发聚合扫描曾借此读到未提交插入）。但持alloc_latch_期间绝不能阻塞等锁：
    // 刚被延迟释放的槽位其行X锁可能仍由提交/中止中的事务持有，而中止者回滚时又要拿
    // alloc_latch_，阻塞等待会构成互斥锁参与的死锁环——因此只try-lock，锁不到就换下一个
    // 空闲槽，整页都锁不到则直接开新页（新页槽位必然无锁）
    int slot_no = -1;
    for (int cand = Bitmap::next_bit(false, page_handle.bitmap, file_hdr_.num_records_per_page, -1);
         cand < file_hdr_.num_records_per_page;
         cand = Bitmap::next_bit(false, page_handle.bitmap, file_hdr_.num_records_per_page, cand)) {
        if (!locking || context->lock_mgr_->try_lock_exclusive_on_record(
                            context->txn_, Rid{page_handle.page->get_page_id().page_no, cand}, fd_)) {
            slot_no = cand;
            break;
        }
    }
    if (slot_no < 0) {
        // 本页空闲槽全部被未决事务锁定：换新页，并把旧页挂回空闲链避免其剩余槽位孤儿化
        page_id_t prev_free_page = page_handle.page->get_page_id().page_no;
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        page_handle = create_new_page_handle();
        page_handle.page_hdr->next_free_page_no = prev_free_page;
        slot_no = Bitmap::first_bit(false, page_handle.bitmap, file_hdr_.num_records_per_page);
        if (locking) {
            context->lock_mgr_->try_lock_exclusive_on_record(
                context->txn_, Rid{page_handle.page->get_page_id().page_no, slot_no}, fd_);
        }
    }
    if (slot_no >= file_hdr_.num_records_per_page) {
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        throw InternalError("RmFileHandle::insert_record Error: no free slot in free page");
    }
    // 3. 将buf复制到空闲slot位置
    memcpy(page_handle.get_slot(slot_no), buf, file_hdr_.record_size);
    // 4. 更新page_handle.page_hdr中的数据结构
    Bitmap::set(page_handle.bitmap, slot_no);
    page_handle.page_hdr->num_records++;
    // 注意考虑插入一条记录后页面已满的情况，需要更新file_hdr_.first_free_page_no
    if (page_handle.page_hdr->num_records == file_hdr_.num_records_per_page) {
        file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
    }
    Rid rid{page_handle.page->get_page_id().page_no, slot_no};
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), true);
    return rid;
}

/**
 * @description: 在当前表中的指定位置插入一条记录
 * @param {Rid&} rid 要插入记录的位置
 * @param {char*} buf 要插入记录的数据
 */
void RmFileHandle::insert_record(const Rid& rid, char* buf) {
    std::lock_guard<std::mutex> alloc_lock(alloc_latch_);
    // 在指定位置插入记录，主要用于事务回滚和故障恢复
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        Bitmap::set(page_handle.bitmap, rid.slot_no);
        page_handle.page_hdr->num_records++;
        // 插入后页面已满，更新文件头中的第一个空闲页面号
        if (page_handle.page_hdr->num_records == file_hdr_.num_records_per_page) {
            file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
        }
    }
    memcpy(page_handle.get_slot(rid.slot_no), buf, file_hdr_.record_size);
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), true);
}

/**
 * @description: 删除记录文件中记录号为rid的记录
 * @param {Rid&} rid 要删除的记录的记录号（位置）
 * @param {Context*} context
 */
void RmFileHandle::delete_record(const Rid& rid, Context* context) {
    // SS2PL事务路径：延迟释放（ghost record）——执行期只校验存在性，
    // 槽位到删除事务提交时才由free_slot真正释放。
    // 若执行期立即清bitmap，并发插入会取走该槽：删除者尚持有该rid的行锁导致插入者
    // 假阻塞/误中止；删除者若回滚还会把旧行写回同一槽覆盖新插入（双重灾难）。
    // 非事务上下文（恢复redo等）保持立即释放
    if (context != nullptr && context->txn_ != nullptr && context->lock_mgr_ != nullptr &&
        !context->txn_->is_mvcc()) {
        std::lock_guard<std::mutex> alloc_lock(alloc_latch_);
        RmPageHandle page_handle = fetch_page_handle(rid.page_no);
        bool ok = Bitmap::is_set(page_handle.bitmap, rid.slot_no);
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        if (!ok) {
            throw RecordNotFoundError(rid.page_no, rid.slot_no);
        }
        context->txn_->add_ghost(fd_, rid);
        return;
    }
    free_slot(rid);
}

/**
 * @description: 真正释放一个槽位（清bitmap+维护页头与空闲页链）。
 * 幂等：槽位已空时直接返回
 */
void RmFileHandle::free_slot(const Rid& rid) {
    std::lock_guard<std::mutex> alloc_lock(alloc_latch_);
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        return;
    }
    bool was_full = (page_handle.page_hdr->num_records == file_hdr_.num_records_per_page);
    Bitmap::reset(page_handle.bitmap, rid.slot_no);
    page_handle.page_hdr->num_records--;
    // 注意考虑删除一条记录后页面未满的情况，需要调用release_page_handle()
    if (was_full) {
        release_page_handle(page_handle);
    }
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), true);
}


/**
 * @description: 更新记录文件中记录号为rid的记录
 * @param {Rid&} rid 要更新的记录的记录号（位置）
 * @param {char*} buf 新记录的数据
 * @param {Context*} context
 */
void RmFileHandle::update_record(const Rid& rid, char* buf, Context* context) {
    // 1. 获取指定记录所在的page handle
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
        throw RecordNotFoundError(rid.page_no, rid.slot_no);
    }
    // 2. 更新记录
    memcpy(page_handle.get_slot(rid.slot_no), buf, file_hdr_.record_size);
    buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), true);
}

/**
 * 以下函数为辅助函数，仅提供参考，可以选择完成如下函数，也可以删除如下函数，在单元测试中不涉及如下函数接口的直接调用
*/
/**
 * @description: 获取指定页面的页面句柄
 * @param {int} page_no 页面号
 * @return {RmPageHandle} 指定页面的句柄
 */
RmPageHandle RmFileHandle::fetch_page_handle(int page_no) const {
    // if page_no is invalid, throw PageNotExistError exception
    if (page_no == INVALID_PAGE_ID || page_no >= file_hdr_.num_pages) {
        throw PageNotExistError(disk_manager_->get_file_name(fd_), page_no);
    }
    // 使用缓冲池获取指定页面，并生成page_handle返回给上层
    Page *page = buffer_pool_manager_->fetch_page(PageId{fd_, page_no});
    if (page == nullptr) {
        throw InternalError("RmFileHandle::fetch_page_handle Error: fetch_page failed");
    }
    return RmPageHandle(&file_hdr_, page);
}

/**
 * @description: 创建一个新的page handle
 * @return {RmPageHandle} 新的PageHandle
 */
RmPageHandle RmFileHandle::create_new_page_handle() {
    // 1.使用缓冲池来创建一个新page
    PageId page_id{fd_, INVALID_PAGE_ID};
    Page *page = buffer_pool_manager_->new_page(&page_id);
    if (page == nullptr) {
        throw InternalError("RmFileHandle::create_new_page_handle Error: new_page failed");
    }
    // 2.更新page handle中的相关信息
    RmPageHandle page_handle(&file_hdr_, page);
    page_handle.page_hdr->next_free_page_no = RM_NO_PAGE;
    page_handle.page_hdr->num_records = 0;
    Bitmap::init(page_handle.bitmap, file_hdr_.bitmap_size);
    // 3.更新file_hdr_
    file_hdr_.num_pages++;
    file_hdr_.first_free_page_no = page_id.page_no;
    return page_handle;
}

/**
 * @brief 创建或获取一个空闲的page handle
 *
 * @return RmPageHandle 返回生成的空闲page handle
 * @note pin the page, remember to unpin it outside!
 */
RmPageHandle RmFileHandle::create_page_handle() {
    // 1. 判断file_hdr_中是否还有空闲页
    if (file_hdr_.first_free_page_no == RM_NO_PAGE) {
        // 1.1 没有空闲页：使用缓冲池来创建一个新page；可直接调用create_new_page_handle()
        return create_new_page_handle();
    }
    // 1.2 有空闲页：直接获取第一个空闲页
    // 2. 生成page handle并返回给上层
    return fetch_page_handle(file_hdr_.first_free_page_no);
}

/**
 * @description: 当一个页面从没有空闲空间的状态变为有空闲空间状态时，更新文件头和页头中空闲页面相关的元数据
 */
void RmFileHandle::release_page_handle(RmPageHandle&page_handle) {
    // 当page从已满变成未满，将其插入空闲页面链表头部：
    // 1. page_handle.page_hdr->next_free_page_no
    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    // 2. file_hdr_.first_free_page_no
    file_hdr_.first_free_page_no = page_handle.page->get_page_id().page_no;
}