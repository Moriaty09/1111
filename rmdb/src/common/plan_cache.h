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

#include <atomic>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/common.h"
#include "optimizer/plan.h"

/**
 * 语句模板计划缓存（服务端prepared statement等价物）。
 *
 * 动机：TPC-C负载是固定SQL模板+变化字面量，每条都全量yyparse(全局锁)+analyze+plan
 * 是单语句路径的最大可削减项。评测驱动发送已代入参数的文本，无协议层prepare——
 * 因此在服务端做文本模板化：
 *   1) 轻量tokenizer把字面量替换为'?'得到指纹，并按出现顺序抽出字面量；
 *   2) 指纹命中缓存则把新字面量回填进缓存计划树的Value槽位，跳过parse/analyze/plan；
 *   3) 未命中走全量路径，成功后收集计划树中的Value槽位并做【槽值==文本字面量】逐位校验，
 *      全部吻合才建缓存项——任何analyze期的常量折叠/条件重排都会导致校验失败而拒缓存，
 *      这是positional mapping的安全阀；
 *   4) 任何DDL令全局版本号+1，旧缓存项失效；
 *   5) 缓存按连接私有（无锁、无跨会话共享计划的并发回填问题）。
 *
 * 回退开关：环境变量 RMDB_PLAN_CACHE=0 全局禁用。
 *
 * tokenizer与flex词法严格同构的关键点：'+'/'-'后紧跟数字时按带符号字面量整体吞入
 * （flex的maximal munch行为），前一字符为标识符成分时数字属于标识符不算字面量。
 */
class PlanCache {
public:
    struct Token {
        enum Kind { INT, FLOAT, STR } kind;
        std::string text;
    };

    struct Slot {
        Value *val = nullptr;  // 指向缓存计划树内的Value槽
        int *iptr = nullptr;   // 或指向int槽（LIMIT）
    };

    struct Entry {
        std::shared_ptr<Plan> plan;
        std::vector<Slot> slots;
        uint64_t ddl_version;
    };

    static std::atomic<uint64_t> &ddl_version() {
        static std::atomic<uint64_t> v{0};
        return v;
    }
    static void bump_ddl_version() { ddl_version().fetch_add(1); }

    static bool enabled() {
        static int on = [] {
            const char *e = getenv("RMDB_PLAN_CACHE");
            return (e == nullptr || atoi(e) != 0) ? 1 : 0;
        }();
        return on != 0;
    }

    /* 指纹化：返回(模板, 字面量序列)。不可处理的输入返回空模板 */
    static std::string fingerprint(const char *sql, std::vector<Token> &tokens) {
        std::string tpl;
        tokens.clear();
        size_t n = strlen(sql);
        tpl.reserve(n);
        auto is_ident = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        };
        size_t i = 0;
        char prev = '\0';  // 模板中上一个有效字符
        while (i < n) {
            char c = sql[i];
            if (c == '\'') {
                // 字符串字面量
                size_t j = i + 1;
                while (j < n && sql[j] != '\'') j++;
                if (j >= n) return "";  // 未闭合
                tokens.push_back({Token::STR, std::string(sql + i + 1, j - i - 1)});
                tpl += '?';
                prev = '?';
                i = j + 1;
                continue;
            }
            bool sign_lit = (c == '+' || c == '-') && i + 1 < n && sql[i + 1] >= '0' && sql[i + 1] <= '9';
            bool digit_start = (c >= '0' && c <= '9') && !is_ident(prev);
            if (sign_lit || digit_start) {
                size_t j = i + (sign_lit ? 1 : 0);
                bool is_float = false;
                while (j < n && sql[j] >= '0' && sql[j] <= '9') j++;
                if (j < n && sql[j] == '.') {
                    is_float = true;
                    j++;
                    while (j < n && sql[j] >= '0' && sql[j] <= '9') j++;
                }
                tokens.push_back({is_float ? Token::FLOAT : Token::INT, std::string(sql + i, j - i)});
                tpl += '?';
                prev = '?';
                i = j;
                continue;
            }
            tpl += c;
            prev = c;
            i++;
        }
        return tpl;
    }

    /* 收集计划树的参数槽位（按文本字面量出现的规范顺序）。返回false=该计划不可缓存 */
    static bool collect_slots(const std::shared_ptr<Plan> &plan, std::vector<Slot> &out) {
        auto dml = std::dynamic_pointer_cast<DMLPlan>(plan);
        if (dml == nullptr || dml->is_explain_) {
            return false;
        }
        switch (dml->tag) {
            case T_select:
                return collect_subplan(dml->subplan_, out);
            case T_Update: {
                for (auto &sc : dml->set_clauses_) {
                    out.push_back({&sc.rhs, nullptr});
                }
                return collect_subplan(dml->subplan_, out);
            }
            case T_Delete:
                return collect_subplan(dml->subplan_, out);
            case T_Insert: {
                for (auto &v : dml->values_) {
                    out.push_back({&v, nullptr});
                }
                return true;
            }
            default:
                return false;
        }
    }

    /* 校验槽位当前值与文本字面量逐位吻合（positional mapping的安全阀） */
    static bool verify(const std::vector<Slot> &slots, const std::vector<Token> &tokens) {
        if (slots.size() != tokens.size()) {
            return false;
        }
        for (size_t i = 0; i < slots.size(); ++i) {
            const Slot &s = slots[i];
            const Token &t = tokens[i];
            if (s.iptr != nullptr) {
                if (t.kind != Token::INT || *s.iptr != atoi(t.text.c_str())) return false;
                continue;
            }
            Value *v = s.val;
            if (t.kind == Token::STR) {
                if (v->type != TYPE_STRING || v->str_val != t.text) return false;
                if (v->raw != nullptr && (int)t.text.size() > v->raw->size) return false;
            } else if (v->type == TYPE_INT) {
                if (t.kind != Token::INT || v->int_val != atoi(t.text.c_str())) return false;
            } else if (v->type == TYPE_FLOAT) {
                // analyze可能把int字面量提升为float；用同一conversion对比
                float f = (t.kind == Token::INT) ? (float)atoi(t.text.c_str()) : (float)atof(t.text.c_str());
                if (v->float_val != f) return false;
            } else {
                return false;
            }
        }
        return true;
    }

    /* 命中回填：把新字面量写入槽位（含共享raw的原地改写）。false=类型/长度不符，调用方走全量路径 */
    static bool refill(const Entry &e, const std::vector<Token> &tokens) {
        if (e.slots.size() != tokens.size()) {
            return false;
        }
        for (size_t i = 0; i < e.slots.size(); ++i) {
            const Slot &s = e.slots[i];
            const Token &t = tokens[i];
            if (s.iptr != nullptr) {
                if (t.kind != Token::INT) return false;
                *s.iptr = atoi(t.text.c_str());
                continue;
            }
            Value *v = s.val;
            if (v->type == TYPE_INT) {
                if (t.kind != Token::INT) return false;
                v->int_val = atoi(t.text.c_str());
                if (v->raw != nullptr) *(int *)(v->raw->data) = v->int_val;
            } else if (v->type == TYPE_FLOAT) {
                if (t.kind == Token::STR) return false;
                v->float_val = (t.kind == Token::INT) ? (float)atoi(t.text.c_str()) : (float)atof(t.text.c_str());
                if (v->raw != nullptr) *(float *)(v->raw->data) = v->float_val;
            } else if (v->type == TYPE_STRING) {
                if (t.kind != Token::STR) return false;
                if (v->raw != nullptr) {
                    if ((int)t.text.size() > v->raw->size) return false;
                    memset(v->raw->data, 0, v->raw->size);
                    memcpy(v->raw->data, t.text.data(), t.text.size());
                }
                v->str_val = t.text;
            } else {
                return false;
            }
        }
        return true;
    }

    /* —— 连接私有实例接口 —— */

    Entry *lookup(const std::string &tpl) {
        auto it = cache_.find(tpl);
        if (it == cache_.end()) {
            return nullptr;
        }
        if (it->second.ddl_version != ddl_version().load()) {
            cache_.erase(it);
            return nullptr;
        }
        return &it->second;
    }

    void insert(const std::string &tpl, std::shared_ptr<Plan> plan, std::vector<Slot> slots) {
        if (cache_.size() >= 128) {
            cache_.clear();  // 简单容量控制：TPC-C模板远少于128
        }
        cache_[tpl] = Entry{std::move(plan), std::move(slots), ddl_version().load()};
    }

    void erase(const std::string &tpl) { cache_.erase(tpl); }

private:
    static bool collect_subplan(const std::shared_ptr<Plan> &plan, std::vector<Slot> &out) {
        if (auto p = std::dynamic_pointer_cast<ProjectionPlan>(plan)) {
            return collect_subplan(p->subplan_, out);
        }
        if (auto p = std::dynamic_pointer_cast<ScanPlan>(plan)) {
            for (auto &cond : p->conds_) {
                if (cond.is_rhs_val) {
                    out.push_back({&cond.rhs_val, nullptr});
                }
            }
            return true;  // runtime_conds_为col-col连接条件，无字面量槽
        }
        if (auto p = std::dynamic_pointer_cast<JoinPlan>(plan)) {
            // 连接条件col-col无槽；左右子树各自收集，顺序是否与文本一致交由verify裁决
            return collect_subplan(p->left_, out) && collect_subplan(p->right_, out);
        }
        if (auto p = std::dynamic_pointer_cast<SortPlan>(plan)) {
            if (!collect_subplan(p->subplan_, out)) {
                return false;
            }
            if (p->limit_ >= 0) {
                out.push_back({nullptr, &p->limit_});
            }
            return true;
        }
        if (auto p = std::dynamic_pointer_cast<AggPlan>(plan)) {
            if (!collect_subplan(p->subplan_, out)) {
                return false;
            }
            for (auto &cond : p->havings_) {
                if (cond.is_rhs_val) {
                    out.push_back({&cond.rhs_val, nullptr});
                }
            }
            return true;
        }
        return false;  // UnionPlan等其他形态不缓存
    }

    std::unordered_map<std::string, Entry> cache_;
};
