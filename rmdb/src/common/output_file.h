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

#include <cstdio>
#include <mutex>
#include <string>

/**
 * output.txt持久追加流：进程内首次使用时打开（此时已chdir进数据库目录），
 * 免去每条语句一对open/close系统调用与fstream构造析构。
 *
 * 红线（不可省略）：每条语句的输出在回复客户端之前必须fflush——
 * 评测端在服务运行期间增量读取output.txt，且crash命令exit(1)不经任何析构，
 * 未flush的用户态缓冲会丢失。fflush落到OS页缓存即可（crash为进程退出而非掉电）。
 *
 * 语句粒度单次write：并发语句的输出不会在行内交错。
 */
class OutputFile {
public:
    static void write(const std::string &s) {
        OutputFile &inst = instance();
        std::lock_guard<std::mutex> lk(inst.mtx_);
        if (inst.f_ == nullptr) {
            inst.f_ = fopen("output.txt", "a");
        }
        if (inst.f_ != nullptr) {
            fwrite(s.data(), 1, s.size(), inst.f_);
            fflush(inst.f_);
        }
    }

private:
    static OutputFile &instance() {
        static OutputFile inst;
        return inst;
    }
    OutputFile() = default;
    ~OutputFile() {
        if (f_ != nullptr) {
            fclose(f_);
        }
    }
    FILE *f_ = nullptr;
    std::mutex mtx_;
};
