/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "ix_scan.h"

void IxScan::next() {
    // 树级共享锁：与插入/删除（独占）互斥，防止读到正在被memmove的结点内容
    std::shared_lock lock{ih_->root_latch_};
    assert(!is_end());
    // 栈上构造结点句柄，免每行一对new/delete
    Page *page = bpm_->fetch_page(PageId{ih_->fd_, iid_.page_no});
    IxNodeHandle node(ih_->file_hdr_, page);
    assert(node.is_leaf_page());
    assert(iid_.slot_no < node.get_size());
    // increment slot no
    iid_.slot_no++;
    if (iid_.page_no != ih_->file_hdr_->last_leaf_ && iid_.slot_no == node.get_size()) {
        // go to next leaf
        iid_.slot_no = 0;
        iid_.page_no = node.get_next_leaf();
    }
    bpm_->unpin_page(node.get_page_id(), false);
}

Rid IxScan::rid() const {
    return ih_->get_rid(iid_);
}