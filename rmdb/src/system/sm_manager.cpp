/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sm_manager.h"

#include "common/output_file.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"

/**
 * @description: 判断是否为一个文件夹
 * @return {bool} 返回是否为一个文件夹
 * @param {string&} db_name 数据库文件名称，与文件夹同名
 */
bool SmManager::is_dir(const std::string& db_name) {
    struct stat st;
    return stat(db_name.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/**
 * @description: 创建数据库，所有的数据库相关文件都放在数据库同名文件夹下
 * @param {string&} db_name 数据库名称
 */
void SmManager::create_db(const std::string& db_name) {
    if (is_dir(db_name)) {
        throw DatabaseExistsError(db_name);
    }
    //为数据库创建一个子目录
    std::string cmd = "mkdir " + db_name;
    if (system(cmd.c_str()) < 0) {  // 创建一个名为db_name的目录
        throw UnixError();
    }
    if (chdir(db_name.c_str()) < 0) {  // 进入名为db_name的目录
        throw UnixError();
    }
    //创建系统目录
    DbMeta *new_db = new DbMeta();
    new_db->name_ = db_name;

    // 注意，此处ofstream会在当前目录创建(如果没有此文件先创建)和打开一个名为DB_META_NAME的文件
    std::ofstream ofs(DB_META_NAME);

    // 将new_db中的信息，按照定义好的operator<<操作符，写入到ofs打开的DB_META_NAME文件中
    ofs << *new_db;  // 注意：此处重载了操作符<<

    delete new_db;

    // 创建日志文件
    disk_manager_->create_file(LOG_FILE_NAME);

    // 回到根目录
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @description: 删除数据库，同时需要清空相关文件以及数据库同名文件夹
 * @param {string&} db_name 数据库名称，与文件夹同名
 */
void SmManager::drop_db(const std::string& db_name) {
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    std::string cmd = "rm -r " + db_name;
    if (system(cmd.c_str()) < 0) {
        throw UnixError();
    }
}

/**
 * @description: 打开数据库，找到数据库对应的文件夹，并加载数据库元数据和相关文件
 * @param {string&} db_name 数据库名称，与文件夹同名
 */
void SmManager::open_db(const std::string& db_name) {
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    // 进入数据库目录
    if (chdir(db_name.c_str()) < 0) {
        throw UnixError();
    }
    // 加载数据库元数据
    std::ifstream ifs(DB_META_NAME);
    ifs >> db_;
    // 打开所有表的数据文件和索引文件
    for (auto &entry : db_.tabs_) {
        auto &tab = entry.second;
        fhs_.emplace(tab.name, rm_manager_->open_file(tab.name));
        for (auto &index : tab.indexes) {
            auto index_name = ix_manager_->get_index_name(tab.name, index.cols);
            ihs_.emplace(index_name, ix_manager_->open_index(tab.name, index.cols));
        }
    }
}

/**
 * @description: 把数据库相关的元数据刷入磁盘中
 */
void SmManager::flush_meta() {
    // 默认清空文件
    std::ofstream ofs(DB_META_NAME);
    ofs << db_;
}

/**
 * @description: 关闭数据库并把数据落盘
 */
void SmManager::close_db() {
    // 元数据落盘
    flush_meta();
    // 关闭所有表的数据文件（close_file内部会把缓冲区刷盘）
    for (auto &entry : fhs_) {
        rm_manager_->close_file(entry.second.get());
    }
    fhs_.clear();
    // 关闭所有索引文件
    for (auto &entry : ihs_) {
        ix_manager_->close_index(entry.second.get());
    }
    ihs_.clear();
    // 清空内存中的元数据
    db_.name_.clear();
    db_.tabs_.clear();
    // 回到上级目录
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @description: 显示所有的表,通过测试需要将其结果写入到output.txt,详情看题目文档
 * @param {Context*} context 
 */
void SmManager::show_tables(Context* context) {
    std::string out_buf = "| Tables |\n";
    RecordPrinter printer(1);
    printer.print_separator(context);
    printer.print_record({"Tables"}, context);
    printer.print_separator(context);
    for (auto &entry : db_.tabs_) {
        auto &tab = entry.second;
        printer.print_record({tab.name}, context);
        out_buf += "| " + tab.name + " |\n";
    }
    printer.print_separator(context);
    OutputFile::write(out_buf);
}

/**
 * @description: 显示某个表上的全部索引，输出格式：| 表名 | unique | (字段1,字段2) |
 * @param {string&} tab_name 表名称
 * @param {Context*} context
 */
void SmManager::show_index(const std::string& tab_name, Context* context) {
    TabMeta &tab = db_.get_table(tab_name);
    std::string out_buf;
    RecordPrinter printer(3);
    for (auto &index : tab.indexes) {
        std::string cols_str = "(";
        for (size_t i = 0; i < index.cols.size(); ++i) {
            if (i > 0) {
                cols_str += ",";
            }
            cols_str += index.cols[i].name;
        }
        cols_str += ")";
        printer.print_record({tab_name, "unique", cols_str}, context);
        out_buf += "| " + tab_name + " | unique | " + cols_str + " |\n";
    }
    OutputFile::write(out_buf);
}

/**
 * @description: 显示表的元数据
 * @param {string&} tab_name 表名称
 * @param {Context*} context
 */
void SmManager::desc_table(const std::string& tab_name, Context* context) {
    TabMeta &tab = db_.get_table(tab_name);

    std::vector<std::string> captions = {"Field", "Type", "Index"};
    RecordPrinter printer(captions.size());
    // Print header
    printer.print_separator(context);
    printer.print_record(captions, context);
    printer.print_separator(context);
    // Print fields
    for (auto &col : tab.cols) {
        std::vector<std::string> field_info = {col.name, coltype2str(col.type), col.index ? "YES" : "NO"};
        printer.print_record(field_info, context);
    }
    // Print footer
    printer.print_separator(context);
}

/**
 * @description: 创建表
 * @param {string&} tab_name 表的名称
 * @param {vector<ColDef>&} col_defs 表的字段
 * @param {Context*} context 
 */
void SmManager::create_table(const std::string& tab_name, const std::vector<ColDef>& col_defs, Context* context) {
    if (db_.is_table(tab_name)) {
        throw TableExistsError(tab_name);
    }
    // Create table meta
    int curr_offset = 0;
    TabMeta tab;
    tab.name = tab_name;
    for (auto &col_def : col_defs) {
        ColMeta col = {.tab_name = tab_name,
                       .name = col_def.name,
                       .type = col_def.type,
                       .len = col_def.len,
                       .offset = curr_offset,
                       .index = false};
        curr_offset += col_def.len;
        tab.cols.push_back(col);
    }
    // Create & open record file
    int record_size = curr_offset;  // record_size就是col meta所占的大小（表的元数据也是以记录的形式进行存储的）
    rm_manager_->create_file(tab_name, record_size);
    db_.tabs_[tab_name] = tab;
    // fhs_[tab_name] = rm_manager_->open_file(tab_name);
    fhs_.emplace(tab_name, rm_manager_->open_file(tab_name));

    flush_meta();
}

/**
 * @description: 删除表
 * @param {string&} tab_name 表的名称
 * @param {Context*} context
 */
void SmManager::drop_table(const std::string& tab_name, Context* context) {
    TabMeta &tab = db_.get_table(tab_name);  // 表不存在时抛出TableNotFoundError
    // 先删除表上的所有索引（拷贝一份避免遍历时修改）
    auto indexes = tab.indexes;
    for (auto &index : indexes) {
        drop_index(tab_name, index.cols, context);
    }
    // 关闭并删除记录文件
    rm_manager_->close_file(fhs_.at(tab_name).get());
    fhs_.erase(tab_name);
    rm_manager_->destroy_file(tab_name);
    // 删除元数据
    db_.tabs_.erase(tab_name);
    flush_meta();
}

/**
 * @description: 创建索引
 * @param {string&} tab_name 表的名称
 * @param {vector<string>&} col_names 索引包含的字段名称
 * @param {Context*} context
 */
void SmManager::create_index(const std::string& tab_name, const std::vector<std::string>& col_names, Context* context) {
    TabMeta &tab = db_.get_table(tab_name);
    if (tab.is_index(col_names)) {
        throw IndexExistsError(tab_name, col_names);
    }
    // 收集索引字段元数据
    std::vector<ColMeta> index_cols;
    int col_tot_len = 0;
    for (auto &col_name : col_names) {
        auto col = tab.get_col(col_name);  // 列不存在时抛出ColumnNotFoundError
        index_cols.push_back(*col);
        col_tot_len += col->len;
    }
    // 创建并打开索引文件
    ix_manager_->create_index(tab_name, index_cols);
    auto ih = ix_manager_->open_index(tab_name, index_cols);
    // 把表中已有记录插入索引：先全表抽键排序再按序插入——
    // 有序插入始终命中最右叶且无页内搬移，是B+树自底装载的低风险等价形态
    auto fh = fhs_.at(tab_name).get();
    std::vector<std::pair<std::vector<char>, Rid>> entries;
    for (RmScan scan(fh); !scan.is_end(); scan.next()) {
        auto rec = fh->get_record(scan.rid(), context);
        std::vector<char> key(col_tot_len);
        int offset = 0;
        for (auto &col : index_cols) {
            memcpy(key.data() + offset, rec->data + col.offset, col.len);
            offset += col.len;
        }
        entries.emplace_back(std::move(key), scan.rid());
    }
    std::sort(entries.begin(), entries.end(), [&](const auto &a, const auto &b) {
        int offset = 0;
        for (auto &col : index_cols) {
            int cmp = ix_compare(a.first.data() + offset, b.first.data() + offset, col.type, col.len);
            if (cmp != 0) return cmp < 0;
            offset += col.len;
        }
        return false;
    });
    for (auto &entry : entries) {
        ih->insert_entry(entry.first.data(), entry.second, context == nullptr ? nullptr : context->txn_);
    }
    auto index_name = ix_manager_->get_index_name(tab_name, index_cols);
    ihs_.emplace(index_name, std::move(ih));
    // 更新表元数据
    IndexMeta index_meta = {.tab_name = tab_name,
                            .col_tot_len = col_tot_len,
                            .col_num = static_cast<int>(col_names.size()),
                            .cols = index_cols};
    tab.indexes.push_back(index_meta);
    // 同步字段上的索引标记（单列索引时desc table展示用）
    if (col_names.size() == 1) {
        tab.get_col(col_names[0])->index = true;
    }
    flush_meta();
}

/**
 * @description: 删除索引
 * @param {string&} tab_name 表名称
 * @param {vector<string>&} col_names 索引包含的字段名称
 * @param {Context*} context
 */
void SmManager::drop_index(const std::string& tab_name, const std::vector<std::string>& col_names, Context* context) {
    TabMeta &tab = db_.get_table(tab_name);
    if (!tab.is_index(col_names)) {
        throw IndexNotFoundError(tab_name, col_names);
    }
    auto index_meta = tab.get_index_meta(col_names);
    auto index_name = ix_manager_->get_index_name(tab_name, index_meta->cols);
    // 关闭并删除索引文件
    auto it = ihs_.find(index_name);
    if (it != ihs_.end()) {
        ix_manager_->close_index(it->second.get());
        ihs_.erase(it);
    }
    ix_manager_->destroy_index(tab_name, index_meta->cols);
    // 更新表元数据
    tab.indexes.erase(index_meta);
    if (col_names.size() == 1) {
        tab.get_col(col_names[0])->index = false;
    }
    flush_meta();
}

/**
 * @description: 删除索引
 * @param {string&} tab_name 表名称
 * @param {vector<ColMeta>&} 索引包含的字段元数据
 * @param {Context*} context
 */
void SmManager::drop_index(const std::string& tab_name, const std::vector<ColMeta>& cols, Context* context) {
    std::vector<std::string> col_names;
    col_names.reserve(cols.size());
    for (auto &col : cols) {
        col_names.push_back(col.name);
    }
    drop_index(tab_name, col_names, context);
}

/**
 * @description: 把所有表的文件头、索引文件头、缓冲区脏页和元数据刷盘（不关闭文件），用于静态检查点
 */
void SmManager::flush_all() {
    for (auto &entry : fhs_) {
        auto fh = entry.second.get();
        RmFileHdr file_hdr = fh->get_file_hdr();
        disk_manager_->write_page(fh->GetFd(), RM_FILE_HDR_PAGE, (char *)&file_hdr, sizeof(file_hdr));
        buffer_pool_manager_->flush_all_pages(fh->GetFd());
    }
    for (auto &entry : ihs_) {
        ix_manager_->flush_index(entry.second.get());
    }
    flush_meta();
}