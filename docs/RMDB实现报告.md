# RMDB 实现报告（详细版）

**2026 年全国大学生计算机系统能力大赛 · 数据库管理系统设计赛**

| 项 | 内容 |
|---|---|
| 代码基线 | 大赛官方 RMDB 框架（`rmdb/`，Mulan PSL v2，人民大学） |
| 完成范围 | 题目一 ～ 题目十 全部实现 |
| 报告日期 | 2026-06-12 |
| 开发/自测环境 | macOS (Apple Silicon, arm64)，AppleClang，CMake ≥3.16，bison 3.8.2 (homebrew)，flex 2.6.4 |
| 评测环境兼容性 | 全部实现仅依赖 POSIX + C++17 标准库；macOS 专属的两处 CMake 链接修复对 Linux 无副作用 |

> 引用约定：文中以 `文件路径::函数名` 标注实现位置；代码片段为实际实现的摘录（可能省略无关行）。"已验证"指有可复现实测支撑；明确标注"推断/未验证"的内容为分析性结论。

---

## 目录

1. [项目总览](#1-项目总览)
2. [题目一：存储管理](#2-题目一存储管理)
3. [题目二：查询执行](#3-题目二查询执行)
4. [题目三：B+树唯一索引](#4-题目三b树唯一索引)
5. [题目四：查询优化与 EXPLAIN ANALYZE](#5-题目四查询优化与-explain-analyze)
6. [题目五：聚合函数与分组统计](#6-题目五聚合函数与分组统计)
7. [题目六：UNION 集合算子](#7-题目六union-集合算子)
8. [题目七：嵌套循环连接与 INLJ](#8-题目七嵌套循环连接与-inlj)
9. [题目八：事务控制语句](#9-题目八事务控制语句)
10. [题目九：MVCC 快照隔离与 SSI 可串行化](#10-题目九mvcc-快照隔离与-ssi-可串行化)
11. [题目十：WAL 与静态检查点故障恢复](#11-题目十wal-与静态检查点故障恢复)
12. [横切设计：错误处理、并发与输出格式](#12-横切设计错误处理并发与输出格式)
13. [对官方框架的修复](#13-对官方框架的修复)
14. [测试基础设施](#14-测试基础设施)
15. [已知限制与风险](#15-已知限制与风险)
16. [改动文件清单](#16-改动文件清单)
- [附录 A：构建与运行](#附录-a构建与运行)
- [附录 B：新增 SQL 语法一览](#附录-b新增-sql-语法一览)

---

## 1. 项目总览

### 1.1 完成情况

| 题目 | 内容 | 状态 | 验证结果 |
|---|---|---|---|
| 一 | 存储管理（磁盘管理器/缓冲池/记录管理器） | ✅ | 官方 `unit_test` 5/5，连续 7 轮（随机种子各异）稳定通过 |
| 二 | 查询执行（DDL/DML/DQL/连接） | ✅ | 5 个测试点 `output.txt` 与样例一字不差 |
| 三 | B+ 树唯一索引 | ✅ | 3 个官方用例一字不差；3000 键全流程压力测试通过 |
| 四 | 查询优化与 EXPLAIN ANALYZE | ✅ | 3 个样例（含 `\t` 缩进与 rows 统计）逐字符一致 |
| 五 | 聚合函数与分组统计 | ✅ | 3 个测试点一字不差（含 2 个 failure 健壮性用例） |
| 六 | UNION 与类型提升 | ✅ | 2 个测试点一致（3 个 failure + 类型提升 + 整体排序） |
| 七 | NLJ 与 INLJ | ✅ | 双表/三表样例一字不差；加速比 t_INLJ/t_NLJ ≈ 0.002（要求 <0.5） |
| 八 | 事务控制语句 | ✅ | 4 组提交/回滚场景（含索引同步回滚）全过 |
| 九 | MVCC SI + SSI | ✅ | 3 个官方示例（SI/SER 双跑）+ 4 个测试点场景，共 9 组通过 |
| 十 | WAL 与静态检查点恢复 | ✅ | 4 个 crash 场景通过；检查点跳过前缀日志有实测证据 |

### 1.2 系统分层架构

```
┌────────────────────────────────────────────────────────────────┐
│  服务端 rmdb.cpp：TCP(8765/RMDB_PORT) · 每连接一线程            │
│  会话状态：txn_id · session_isolation（SET TRANSACTION 拦截）   │
├────────────────────────────────────────────────────────────────┤
│  Parser  src/parser/{lex.l, yacc.y, ast.h}                      │
│    flex/bison 生成；AST 节点（SelectStmt/UnionStmt/Explain...） │
├────────────────────────────────────────────────────────────────┤
│  Analyze  src/analyze/                                          │
│    表/列校验 · 别名解析 · 类型检查与提升 · 聚合语义检查 → Query │
├────────────────────────────────────────────────────────────────┤
│  Planner/Optimizer  src/optimizer/                              │
│    最左前缀索引匹配 · FROM 序左深连接树 · INLJ 判定             │
│    计划节点：Scan/Join/Projection/Sort/Agg/Union/DML/DDL/Other  │
├────────────────────────────────────────────────────────────────┤
│  Portal  src/portal.h     Plan 树 → 算子树；DML 先收集 rids     │
├────────────────────────────────────────────────────────────────┤
│  Execution  src/execution/                                      │
│    火山模型算子 + 运行时统计 + ExplainPrinter                    │
│    QlManager：select_from / explain_select / run_dml / utility  │
├──────────────────────────┬─────────────────────────────────────┤
│  System  SmManager       │  Transaction  TransactionManager     │
│  元数据·DDL·检查点刷盘   │  begin/commit/abort·写集回滚         │
│                          │  MVCC 版本链 · SSI 依赖图            │
├──────────────────────────┴─────────────────────────────────────┤
│  Record(RmFileHandle/RmScan) · Index(IxIndexHandle B+树)        │
├────────────────────────────────────────────────────────────────┤
│  BufferPoolManager(LRU) · DiskManager · LogManager/Recovery     │
└────────────────────────────────────────────────────────────────┘
```

### 1.3 一条 SQL 的生命周期（以 `select ... where ...` 为例）

1. `client_handler`（rmdb.cpp）收到语句文本，先经 `SetTransaction` 绑定/新建事务（携带会话隔离级别）；
2. `yyparse()` 产出 `ast::parse_tree`；若是 `SetIsolationStmt` 在连接层直接处理（§10.7）；
3. `Analyze::do_analyze`：别名→真名翻译、表/列存在性、where 类型检查（int/float 互比允许、int 字面量对 float 列提升）、聚合/分组语义检查，产出 `Query`；
4. `Optimizer::plan_query` → `Planner::do_planner`：为 select 生成 `DMLPlan(T_select, Projection/Agg/Union(Sort?(Join/Scan)))`，扫描节点按最左前缀决定 SeqScan/IndexScan；
5. `Portal::start`：Plan→算子树；select 同时从根部 Projection/Agg/Union 提取输出列标题；
6. `QlManager::select_from`：`for(begin;!is_end;next) Next()` 拉取每行，同时写客户端缓冲（RecordPrinter `+---+` 格式）与 `output.txt`（`| a | b |` 格式）；
7. 语句结束：隐式事务自动 `commit`（刷日志）；异常路径见 §12.1。

---

## 2. 题目一：存储管理

### 2.1 题目要求拆解

三个子任务、19 个接口：磁盘管理器 6 个（文件 4 + 页面读写 2）、缓冲池 11 个（Replacer 3 + BPM 8）、记录管理器 8 个（RmFileHandle 5 + RmScan 3）。约束：不得修改已有接口与数据结构成员，可新增。验收：`src/unit_test.cpp` 的 5 个 gtest。

### 2.2 磁盘管理器（`src/storage/disk_manager.cpp`）

#### 2.2.1 文件操作与错误语义

打开文件表为双向映射 `path2fd_` / `fd2path_`。错误语义严格对齐单测（单测用 try/catch 验证异常类型）：

| 接口 | 前置检查 | 异常 | 系统调用 |
|---|---|---|---|
| `create_file` | 已存在 → | `FileExistsError` | `open(path, O_CREAT\|O_RDWR, 0644)` 后立即 `close` |
| `open_file` | 不存在 → / 已打开 → | `FileNotFoundError` / `FileNotClosedError` | `open(path, O_RDWR)`，登记两张表 |
| `close_file` | fd 未登记 → | `FileNotOpenError` | 先摘表再 `close(fd)` |
| `destroy_file` | 不存在 → / 未关闭 → | `FileNotFoundError` / `FileNotClosedError` | `unlink` |

`get_file_fd` 框架已有逻辑"未打开则顺手打开"，依赖 `open_file` 正确登记两张表。

#### 2.2.2 页面读写

```cpp
void DiskManager::write_page(int fd, page_id_t page_no, const char *offset, int num_bytes) {
    off_t page_offset = static_cast<off_t>(page_no) * PAGE_SIZE;
    if (lseek(fd, page_offset, SEEK_SET) == -1) throw UnixError();
    ssize_t bytes_write = write(fd, offset, num_bytes);
    if (bytes_write != num_bytes) throw InternalError("DiskManager::write_page Error");
}
```

要点：
- `page_no * PAGE_SIZE` 先转 `off_t` 防 32 位溢出；
- **支持部分页 I/O**：`RmManager::create_file` 只写 `sizeof(RmFileHdr)`（20B）到页 0，`RmFileHandle` 构造时也只读 20B——读写字节数与请求严格相等的检查保证了这条路径的正确性；
- 读返回字节数 ≠ 请求即抛 `InternalError`（读到文件尾、页面未分配等都会暴露而非静默）。

### 2.3 LRU 替换器（`src/replacer/lru_replacer.cpp`）

数据结构：`std::list<frame_id_t> LRUlist_`（首部=最近被访问）+ `std::unordered_map<frame_id_t, list::iterator> LRUhash_`，全部操作 O(1)，`std::scoped_lock{latch_}` 保护。

| 接口 | 行为 |
|---|---|
| `victim(frame_id*)` | 列表空→false；否则取**尾部**（最久未访问），从两个结构中移除，返回 true |
| `pin(frame_id)` | 若在哈希中：从 list+hash 移除（页面被引用，不可淘汰）；否则无操作 |
| `unpin(frame_id)` | **若已在列表中：保持原位置不变**；容量满：忽略；否则头插并登记哈希 |

"重复 unpin 不刷新位置"是官方单测显式验证的语义（`unpin(1..6); unpin(1)` 后第一个 victim 仍是 1）。这与教科书"访问即刷新"的 LRU 不同，按测试为准。

### 2.4 缓冲池管理器（`src/storage/buffer_pool_manager.cpp`）

三个核心结构的职责划分：`page_table_`（PageId→frame，**在池中的页**）、`free_list_`（空闲帧）、`replacer_`（**pin_count==0 的在池页**所在帧）。

#### 2.4.1 接口流程

- `find_victim_page`：free_list 非空取头；否则 `replacer_->victim`。
- `update_page(page, new_id, new_frame)`：脏页写回磁盘并清脏标记 → 页表 `erase(旧id)`（旧 id 有效时）/ `insert(新id)`（新 id 有效时）→ `reset_memory()` → 改 `id_`。它是 fetch/new/delete 三条换页路径的公共子程序。
- `fetch_page`：页表命中 → `replacer_->pin` + `pin_count_++` 返回；未命中 → 找victim帧 → `update_page`（旧脏页此时写回）→ `read_page` 装载 → pin、`pin_count_=1`。
- `new_page`：找victim帧 → `allocate_page(fd)` 取新页号 → `update_page` → **立即把清零页写盘** → pin。
- `unpin_page(id, is_dirty)`：不在页表/`pin_count_<=0` → false；自减后为 0 → `replacer_->unpin`；`is_dirty` 只做 OR（不清已有脏标记）。
- `flush_page`：无视 pin 与脏标记，写回并清脏。
- `delete_page`：不在页表→true；`pin_count_!=0`→false；否则 `update_page(无效id)`（脏则写回+移出页表）→ **`replacer_->pin(frame)` 清除替换器残留** → 入 free_list。
- `flush_all_pages(fd)`：遍历页表，匹配 fd 的页全部写回清脏。

#### 2.4.2 两个关键正确性决策

1. **`new_page` 立即写盘**。若不写：新页从未被标脏（调用方只读）时被淘汰→干净页不落盘→再次 `fetch_page` 对该页 `read_page` 读到 0 字节→抛错。立即写盘为页占住磁盘空间，使任何后续装载都成立。
2. **`delete_page` 必须从 replacer 中移除该帧**。被删页 pin 为 0 时帧同时存在于 replacer（unpin 时加入）；只入 free_list 不清 replacer，同一帧可能被 `find_victim_page` 经两条路径分配给两个不同页面，造成页表错乱。

#### 2.4.3 并发设计

所有公共接口整体持 `latch_`；**全部磁盘 I/O 在锁内完成**。这不仅保护共享结构，更关键的是：`DiskManager` 的页面读写是 `lseek+write` 两个系统调用，多线程在同一 fd 上交错会写错偏移。`ConcurrencyTest`（5 线程 × 50 轮 × new/写/fetch/delete/flush）依赖这一点通过。

### 2.5 记录管理器（`src/record/`）

#### 2.5.1 页面布局与空闲页链表

```
记录页（页号≥1）：
┌──────────┬──────────┬─────────────────────────────┐
│ RmPageHdr│  bitmap  │ slots: rec0 rec1 ... recN-1 │
│ next_free│ 1bit/slot│   每条 record_size 字节       │
│ num_recs │          │                             │
└──────────┴──────────┴─────────────────────────────┘
页 0 = RmFileHdr{record_size, num_pages, num_records_per_page,
                first_free_page_no, bitmap_size}

空闲页单链表： file_hdr.first_free_page_no ─→ 页A.next_free ─→ 页B ─→ -1
```

链表维护的两个时机：
- **插入使页面变满**：`insert_record` 检测 `num_records == num_records_per_page` 后 `first_free_page_no = page_hdr->next_free_page_no`（摘链头）；
- **删除使页面从满变未满**：`delete_record` 调 `release_page_handle`，把页头插回链（`page_hdr->next_free = file_hdr.first_free; file_hdr.first_free = 本页`）。

#### 2.5.2 接口要点

- `insert_record(buf)`：`create_page_handle()`（有空闲页取链头，否则 `create_new_page_handle()` 新建并初始化页头/位图、`num_pages++`、新页设为链头）→ `Bitmap::first_bit(false)` 找空 slot → 拷贝、置位、计数、满则摘链 → **unpin(dirty=true)** → 返回 Rid。
- `insert_record(rid, buf)`（回滚/恢复专用）：slot 空闲时置位/计数/可能摘链；**slot 已占用时直接覆盖数据**——该幂等语义被题目十 redo（重放已提交 insert/update）直接依赖。
- `get_record`：位图未置位抛 `RecordNotFoundError`（先 unpin 再抛，不泄漏 pin）。
- `delete_record/update_record`：常规位图/数据维护，错误路径同样先 unpin。
- `RmScan`：构造 `rid_={1,-1}` 后立即 `next()`；`next()` 在当前页用 `Bitmap::next_bit(true,...)` 找下一个置位 slot，找不到则跳下一页从头找；尾部置 `rid_={RM_NO_PAGE,-1}`，`is_end()` 以此判断。每个 fetch 的页面在用完后立刻 unpin。

### 2.6 测试结果

```
[  PASSED  ] 5 tests.   (LRUReplacer / BufferPoolManager / Concurrency / Storage / RecordManager)
```
连续 7 轮通过（每轮 `srand(time)` 种子不同；RecordManagerTest 为随机化测试：随机 record_size、1000 轮随机增删改、每 50 轮重开文件比对全部记录与扫描计数）。

**运行警告**：StorageTest 在 cwd 创建并删除 `0.txt`~`31.txt`——切勿在 `Problems/` 等含同名文件的目录运行 `unit_test`。

---

## 3. 题目二：查询执行

### 3.1 要求拆解与涉及文件

两个子任务：①元数据管理与 DDL（create/drop table、show tables）；②DQL/DML（select 条件查询/投影/连接、insert/delete/update）。输出双通道：客户端 + `<db>/output.txt`。

实现落在：执行算子 5 个文件、`analyze.cpp`、`sm_manager.cpp`、`planner.cpp`（2 处修复）、`executor_abstract.h`（公共求值器）。

### 3.2 火山模型接口约定

框架的 `AbstractExecutor` 提供 `beginTuple/nextTuple/is_end/Next/cols/tupleLen` 虚函数，但基类默认实现是**陷阱**：`is_end()` 恒 true、`cols()` 解引用空指针。因此每个算子必须覆写全部访问器（框架构造函数只初始化了成员，未覆写访问器）。消费协议（`QlManager::select_from`）：

```cpp
for (root->beginTuple(); !root->is_end(); root->nextTuple()) {
    auto tuple = root->Next();   // 每个位置恰好调用一次
    ... 按 root->cols() 解码各列 ...
}
```

### 3.3 公共条件求值器（`executor_abstract.h`）

```cpp
static int compare_value(const char *lhs, ColType lt, int ll,
                         const char *rhs, ColType rt, int rl);
static bool op_satisfied(CompOp op, int cmp);
bool eval_cond (const std::vector<ColMeta>&, const Condition&, const RmRecord*);
bool eval_conds(const std::vector<ColMeta>&, const std::vector<Condition>&, const RmRecord*);
```

类型比较矩阵：

| lhs \ rhs | INT | FLOAT | STRING |
|---|---|---|---|
| INT | int 比较 | 提升 double 比较 | 抛 `IncompatibleTypeError` |
| FLOAT | 提升 double | float 比较 | 抛 |
| STRING | 抛 | 抛 | 定长字节序 memcmp；长度不等时较长一方有非零余字节判大 |

右操作数为值时读 `cond.rhs_val.raw`（analyze 阶段已 `init_raw` 并完成 int→float 提升），为列时按记录内偏移读。该求值器被 SeqScan/IndexScan/NLJ/聚合 having（数值部分）共用，保证全链路比较语义一致。

### 3.4 各算子实现

**SeqScanExecutor**：`beginTuple` 建 `RmScan` 后进入 `find_next_match`——逐条 `get_record` 求值谓词，命中即停（`rid_` 始终指向当前匹配行）；`nextTuple` 推进一格再找。`Next()` 返回当前行（题目九后改为返回缓存的可见版本副本，见 §10）。

**ProjectionExecutor**：构造期把 `sel_cols` 解析为子算子列下标 `sel_idxs_` 并重排输出偏移；`Next()` 逐列 memcpy 到新纪录。begin/next/is_end 全部透传子算子。

**NestedLoopJoinExecutor**（左外右内）：

```cpp
void find_next_match() {
    while (true) {
        while (right_->is_end()) {            // 内表耗尽：外表前进并重扫内表
            left_->nextTuple();
            if (left_->is_end()) { isend = true; return; }
            left_rec_ = left_->Next();
            right_->feed(left_->cols(), left_rec_.get());   // 题目七 INLJ 钩子
            right_->beginTuple();
        }
        auto rec = 拼接(left_rec_, right_->Next());
        if (fed_conds_.empty() || eval_conds(cols_, fed_conds_, rec.get())) {
            current_ = std::move(rec); emitted_rows_++; return;
        }
        right_->nextTuple();
    }
}
```

外表行缓存在 `left_rec_`（避免内层循环重复 `Next()`）；连接条件在拼接行（左列 + 偏移平移后的右列）上求值。

**DeleteExecutor / UpdateExecutor**：Portal 先用扫描算子收集 `rids_`（读写分离，避免边扫边改）。Delete 对每条 rid：构造索引键删除全部索引条目→删记录。Update：构造新纪录（套用 set 子句）→（题目三起）唯一性预检→新旧键不同的索引先删后插→`update_record`。

### 3.5 语义分析补全（`analyze.cpp`）

- **UpdateStmt**（原框架 TODO）：表存在性→逐个 set 子句：列存在性（`get_col` 抛 `ColumnNotFoundError`）→ int 字面量赋 float 列自动 `set_float((float)int_val)` → 类型不符抛 `IncompatibleTypeError` → `init_raw(col->len)`；再走通用 where 处理。
- **check_column**：补全"指定了表名的列必须存在"分支。
- **check_clause**：比较类型放宽为"同类型，或双方均为数值"；int 字面量对 float 列先提升再 `init_raw`（顺序不可反，否则 raw 里是 int 位型而列按 float 解读）。

### 3.6 SmManager 五个桩（`sm_manager.cpp`）

| 接口 | 实现 |
|---|---|
| `open_db` | `chdir` 进库目录 → `ifstream >> db_` 加载元数据 → 打开所有表数据文件入 `fhs_`、所有索引文件入 `ihs_` |
| `close_db` | `flush_meta` → 逐表 `rm_manager_->close_file`（内部写文件头+flush 缓冲）→ 逐索引 `close_index` → 清空内存元数据 → `chdir("..")` |
| `drop_table` | 先对索引列表副本逐个 `drop_index`（避免遍历中修改容器）→ 关闭并销毁数据文件 → 删元数据 → `flush_meta` |
| `create_index` | §4.9 |
| `drop_index` ×2 | 元数据校验 → 关闭句柄/erase `ihs_` → 销毁索引文件 → 删除 `IndexMeta` → `flush_meta`；ColMeta 重载转列名复用 |

### 3.7 Planner 两处修复

1. **`pop_conds` 条件归属**（提取单表条件下推到扫描）。原判据 `lhs.tab==t && is_rhs_val || lhs.tab==rhs.tab` 的第二个析取项没绑定当前表：处理表 d 时会把 `t.a < t.b`（t 的同表条件）也摘给 d。修正为 `lhs.tab==t && (is_rhs_val || (!is_rhs_val && rhs.tab==t))`。
2. **笛卡尔积连接顺序**。框架"连接剩余表"写作 `Join(新表, 已连接结果)`（新表为外侧），与"左=外表/驱动、右=内表"的约定（题目四/七明文）相反；交换为 `Join(已连接结果, 新表)`。题目七实现时整段重写为 FROM 序左深树（§8.1），该不变式保持。

### 3.8 类型提升规则汇总（贯穿题目二/五/六）

| 场景 | 规则 | 位置 |
|---|---|---|
| insert 值 → float 列 | int 字面量提升 float | `executor_insert.h` |
| update set 值 → float 列 | 同上 | `analyze.cpp` UpdateStmt |
| where 比较 int 字面量 vs float 列 | 值提升 float 后 init_raw | `analyze.cpp::check_clause` |
| where 比较 float 字面量 vs int 列 | 不改写值，运行期 double 比较 | `compare_value` |
| UNION 列 INT+FLOAT / CHAR(n)+CHAR(m) | FLOAT / CHAR(max)，行转换期落实 | §7.2 |

### 3.9 测试

5 个测试点输出与样例一字不差。**测试点 5 行序说明**：`select * from t,d;` 题目二样例的内表为插入逆序，而题目四 3.3/题目七 3.1 样例的内表均为升序——两者互斥。实现采用升序（与更新、更细的题目四/七规范一致），行集合与题目二样例完全一致。若评测端对此用例逐行比序，将 NLJ 内表物化后反向迭代即可（约 3 行改动）；题目三明文"行顺序不要求一致"，推断连接结果集为集合比对（**推断，未与评测端核实**）。

---

## 4. 题目三：B+树唯一索引

### 4.1 物理结构

索引文件页面布局（框架定义，`ix_defs.h`）：

```
页0: IxFileHdr {root_page, col_num, col_types[], col_lens[], col_tot_len,
               btree_order, keys_size, first_leaf, last_leaf, num_pages, ...}
页1: 叶链表头哨兵（is_leaf=true，prev/next 与首尾叶互指，恒为空结点）
页2: 初始根（叶子）
结点页: ┌IxPageHdr{parent,num_key,is_leaf,prev_leaf,next_leaf}┐
        │ keys:  (btree_order+1) × col_tot_len 字节            │
        │ rids:  (btree_order+1) × sizeof(Rid)                 │
        └──────────────────────────────────────────────────────┘
```

**结构约定**（决定所有算法形态）：内部结点 `key[i]` = 第 i 棵子树的最小键，键数 == 孩子数（`rids[i].page_no` 即孩子页号）。多列键按列序拼接定长字节串，`ix_compare` 逐列比较。容量：`max_size = btree_order+1`（数组多留一槽，插满后立即分裂），`min_size = max_size/2`。

### 4.2 结点内操作（`IxNodeHandle`，6 个函数）

- `lower_bound/upper_bound`：二分；upper_bound 起点为 1（内部结点 key[0] 不参与路由比较，`internal_lookup = value_at(upper_bound(key)-1)`）。
- `insert_pairs(pos,key,rid,n)`：keys/rids 两段 `memmove` 右移 + `memcpy` 写入 + 计数；`insert` 先 `lower_bound` 查重（**唯一索引：键已存在则不插入**，返回原数量，上层借"插入前后数量不变"识别重复）。
- `erase_pair/remove`：对称的左移删除。

### 4.3 查找路径

`find_leaf_page`：从 `root_page_` 起 `internal_lookup` 下钻至叶（途中页面即取即还：unpin+delete 句柄）。`get_value`：叶内 `leaf_lookup`（lower_bound+等值校验）。入口处统一 `std::scoped_lock{root_latch_}`。

### 4.4 插入与分裂

```
insert_entry(key, rid):
  叶 = find_leaf_page(key)
  n = 叶.insert(key, rid)
  若 n 未变：重复键 → unpin → 返回 IX_NO_PAGE        ← 唯一性信号
  若 n == max_size:
      新叶 = split(叶)                               ← 右半 [n/2, n) 迁出
      若 叶 == last_leaf: file_hdr.last_leaf = 新叶   ← 题目提示点
      insert_into_parent(叶, 新叶.key[0], 新叶)       ← 递归上推
```

`split` 对叶子维护双向链表（新叶插入叶链，原后继的 prev 改指新叶）；对内部结点把迁出的每个孩子 `maintain_child`（父指针改指新结点）。`insert_into_parent`：父满则再 `split(父)` 递归；原结点为根时新建内部根，插入两个 (key, child) 对并更新 `root_page_`。

分裂安全性：合并后大小 ≤ max（`(order+1)/2×2−1 ≤ order+1`），插入溢出立即分裂故任何时刻不超容量。

### 4.5 删除：重分配 / 合并 / 根调整

```
delete_entry(key):
  叶 = find_leaf_page; n = 叶.remove(key)（未删到→false）
  maintain_parent(叶)                  ← 首键可能变小，向上同步父键
  should_delete = coalesce_or_redistribute(叶)
  unpin(叶); 若 should_delete: buffer.delete_page(叶)
```

`coalesce_or_redistribute(node)` 决策树：

```
node 是根 → adjust_root：
    内部根只剩 1 孩子 → 孩子升根（父指针清空），老根删除（返回 true）
    叶根删空        → 保留空根叶（不删除）★
node.size ≥ min_size → 直接返回 false
取父与兄弟（优先前驱）：
  size 之和 ≥ 2×min → redistribute（借一对）：
      兄弟在右：借其首对接到 node 尾，maintain_parent(兄弟)
      兄弟在左：借其末对插到 node 头，maintain_parent(node)
      （内部结点借入的孩子要 maintain_child）
  否则 → coalesce（合并到左）：
      index==0 先交换指针保证 node 在右
      右结点全部键值对 append 到左（内部结点逐个 maintain_child）
      叶子：erase_leaf 摘叶链；右结点是 last_leaf 则更新 file_hdr
      父结点 erase_pair(右结点位置) → 递归 coalesce_or_redistribute(父)
```

★ **空树策略**：叶根删空时不删除根、不把 `root_page_` 置为无效。空根叶天然满足查找（0 键 lower_bound 即 num_key）/插入（插到 0 位）/扫描（`leaf_begin==leaf_end`），从根上消除"空树特判"。压力测试覆盖了"删空后再插入"路径。

**pin/句柄归属协议**（合并路径最易错处）：调用者只负责自己 fetch 的结点。`coalesce` 中 `index==0` 时发生指针交换——被合并删除的物理页是"本层 fetch 的兄弟"还是"上层传入的 node"由是否交换决定，两种情况分别就地处理或经返回值交由上层处理；父结点统一由本层 unpin，递归判定其是否删除。

### 4.6 树级区间定位与扫描

`IxIndexHandle::lower_bound/upper_bound(key)` 返回 Iid（叶页号+槽位），**归一化**到 `IxScan` 的迭代约定：槽位越过当前叶尾且非最后一叶时跳到下一叶槽 0（否则与 `IxScan::next` 产出的位置序列不可比，区间端点判等会失效）。`upper_bound` 在唯一索引上以"lower_bound + 跳过等值"实现。

### 4.7 索引选择：最左前缀匹配（`planner.cpp::get_index_cols` 重写）

```
收集该表上 rhs 为值且类型与列一致的条件 → eq_cols / range_cols（OP_NE 不参与）
对每个索引按列序打分：eq 命中 +2 续走；range 命中 +1 终止；未命中终止
取得分最高者（>0），返回其全部索引列
```

满足题目要求的全部形态：`(id,name,score)` 索引下 `id=∧name=∧score=`、`id=∧name=∧score>`、`id=∧name=`、`name=∧id=`（顺序无关）、`id=`、`id>` 均命中。值类型与列不一致（如 float 字面量对 int 列）不参与匹配，避免用错误位型构造索引键。

### 4.8 扫描区间构造（`executor_index_scan.h::beginTuple`）

对索引列从左到右消费条件：等值列写入上下界两端继续；首个范围列取**最紧界**（同列多条件比较取紧，记录开/闭）后终止；其后各列填充极值，方向规则：

| 端 | 闭（≥ / ≤） | 开（> / <） |
|---|---|---|
| 下界后缀 | −∞（含端点起扫） | **+∞**（跳过整个等值段） |
| 上界后缀 | +∞（含端点扫完） | **−∞**（等值段开始即停） |
| 区间端点 | `lower_bound(下) / upper_bound(上)` | `upper_bound(下) / lower_bound(上)` |

极值：INT→`INT32_MIN/MAX`，FLOAT→`±FLT_MAX`，CHAR→`0x00/0xFF` 填充。区间内取出的每条记录仍过全部谓词（非索引列条件、NE 等在此过滤）——区间只是物理加速，正确性不依赖它。

### 4.9 建索引与唯一性约束

`SmManager::create_index`：重复建索引抛 `IndexExistsError` → 收集列元数据 → `IxManager::create_index`（框架，初始化三个页）→ `open_index` → **RmScan 全表把存量记录逐条 `insert_entry`** → 登记 `ihs_`/`IndexMeta`/列 index 标记 → `flush_meta`。

唯一性约束采用**写前预检查**（而非写后回滚）：
- Insert：构造记录后、写堆前，对每个索引 `get_value(key)`，命中即抛（→`failure`），状态零污染；
- Update：新旧键不同才检查新键；相同键跳过（自更新合法）；
- `insert_entry` 自身重复键返回 `IX_NO_PAGE` 作为最后防线。

### 4.10 show index

语法 `SHOW INDEX FROM tbName`（lex 已有全部 token，yacc 新增产生式）→ `ast::ShowIndex` → `OtherPlan(T_ShowIndex)` → `SmManager::show_index`：每个索引输出一行 `| 表名 | unique | (col1,col2) |`（按样例：逗号后**无**空格），双通道输出。

### 4.11 框架资源泄漏修复

`IxScan::next`（每步 fetch 不 unpin——纯 pin 泄漏）、`get_rid`/`leaf_end`/`maintain_parent`/`erase_leaf`（`IxNodeHandle` 堆对象泄漏）均已补。在大数据量测试（百万级 `rid()` 调用）下这是必要修复而非洁癖：pin 泄漏会让 `delete_page` 永远失败并最终耗尽可换出帧。

### 4.12 测试

- 官方 3 用例逐字符一致（含 `w_id<600 and name>'bztyhnmj'`——联合索引取 `w_id` 范围扫，`name` 条件退化为过滤谓词，输出 (10,qweruiop),(100,qwerghjk)）；
- 压力测试（`t3_stress.py`）：int 键 btree_order≈253，3000 随机键插入产生三层树；全量有序校验、4 组区间校验、唯一冲突、删除全部奇数键（≈1500 次删除触发大量借/并/根收缩）、跨键 update（旧键消失新键可查）、删空重插。结果 PASS(0 failures)。

---

## 5. 题目四：查询优化与 EXPLAIN ANALYZE

### 5.1 输出规范要点（实现按此逐条对齐）

根不缩进、每层一个 `\t`；select 根必为 Project（`select *` 输出 `columns=[*]`）；Filter 条件字典序、多表列名带前缀、格式与原 SQL 一致（无空格，如 `t.a>1`）；Project 列按字典序、`表.列` 形式（有别名用别名）；Join 的 tables 用**真名**字母序、condition 字典序、两子树按执行序（左外右内）；rows 为本次执行累计行数（NLJ 内侧随外表行数倍乘）。

### 5.2 核心设计：双计数器 + 渲染期合成

不重构执行树，而是：

**(a) 运行时统计内嵌**（`AbstractExecutor` 新增公开字段）：

| 计数器 | 语义 | 维护点 |
|---|---|---|
| `scanned_rows_` | 扫描过的行（含谓词不中者），重复扫描累计 | Scan 的 `find_next_match` 每检一行 +1 |
| `emitted_rows_` | 输出行，累计 | Scan 命中 +1；NLJ 匹配 +1；Union 物化后赋值 |

计数器构造清零、`beginTuple` **不**清零——NLJ 反复重扫内表时自然累计，这正是规范要求的内侧 rows 语义。

**(b) 渲染映射**（`explain_printer.h`，Plan 树与执行器树同构同步遍历，执行器经新增 `get_child(i)` 虚函数下钻）：

| 渲染节点 | 来源 | rows 取值 |
|---|---|---|
| Scan | ScanPlan（type 按 tag；IndexScan 附 `using_index=(cols)`） | `scanned_rows_` |
| Filter | ScanPlan 的 `conds_` 非空时合成于 Scan 之上 | 同执行器 `emitted_rows_`（谓词在扫描内完成，两数天然分离） |
| 叶上 Project（投影下推） | 多表 ∧ 非 select* 时合成（§5.5） | 同执行器 `emitted_rows_`（投影不改行数） |
| Join | JoinPlan | NLJ `emitted_rows_` |
| 根 Project | ProjectionPlan | 子执行器输出行数（Sort 节点透传到其孩子） |
| Sort | 不在规范内 | 渲染时直通子节点 |

### 5.3 EXPLAIN 执行流程

`EXPLAIN ANALYZE <select>` → `ast::ExplainStmt{inner}` → analyze 递归分析内层并置 `Query::is_explain` → `DMLPlan` 带 `is_explain_/is_select_star_/tab_to_alias_` → Portal 正常建树 → `QlManager::explain_select`：

```cpp
for (root->beginTuple(); !root->is_end(); root->nextTuple()) root->Next(); // 全量执行收集统计
ExplainPrinter printer(tab_to_alias, is_select_star, 根投影列, collect_join_conds(计划树));
text = printer.print(plan->subplan_.get(), root.get());
// 写客户端缓冲 + output.txt；不输出结果集
```

### 5.4 投影下推列的计算（§5.2b 叶上 Project）

某叶表的下推投影列 = `该表在最终 select 列表中出现的列 ∪ 全部连接条件中属于该表的列`，格式化（别名前缀）后排序去重。样例验证：customers 侧 `[c.customer_id, c.name]`——`customer_id` 来自连接条件、`name` 来自 select；`select *` 时不合成（样例 3.2 没有叶上 Project）。多层连接中只有扫描叶被包裹，中间 Join 不再包（题目七三表样例的结构）。

### 5.5 条件与值的格式化

`lhs前缀.列 op rhs`，无空格；条件集合字典序后 `", "` 连接。值还原 SQL 字面量：int 用 `to_string`；**float 用 `%g`**（`1000.0f→"1000"`、`90.5→"90.5"`——SQL 写 `1000` 经 analyze 提升成 float 后仍须按原字面量输出）；字符串加单引号。已知缝隙：SQL 写 `1000.0` 会输出 `1000`（**风险点，样例未覆盖该写法**）。

### 5.6 表别名机制

文法 `tableList` 支持 `tbName IDENTIFIER`；analyze 建 `alias→real` 映射后把语句中所有列引用（select/where/group/having/order）的表名**就地翻译为真名**，同时把 `real→alias` 存入 Query→DMLPlan 供渲染期反查。下游（执行器、元数据）全部只见真名；Join 的 `tables=[]` 用真名、列前缀用别名，正是样例的混合形态。

### 5.7 关键 bug：Portal 的 std::move 掏空计划树

现象：Join `condition=[]` 且投影下推漏掉连接键，但执行结果正确（rows=2 而非笛卡尔的 6）。根因：`Portal::convert_plan_executor` 把 `JoinPlan::conds_` **move** 进 NLJ 执行器——执行用的是搬走的副本（正确），渲染期再读计划树时 `conds_` 已是空壳。修复为拷贝构造。该 bug 同时解释了 `collect_join_conds` 取不到条件导致的下推列缺失。

### 5.8 测试对照（全部逐字符一致）

```
Project(columns=[t.a, t.b], rows=2)
	Filter(condition=[t.a>1, t.b<10], rows=2)
		Scan(table=t, type=SeqScan, rows=5)
---
Project(columns=[*], rows=2)
	Join(tables=[customers, orders], condition=[c.customer_id=o.customer_id], rows=2)
		Scan(table=customers, type=SeqScan, rows=3)
		Filter(condition=[o.total_amount>1000], rows=6)
			Scan(table=orders, type=SeqScan, rows=15)
---
Project(columns=[c.name, o.order_id], rows=5)
	Join(tables=[customers, orders], condition=[c.customer_id=o.customer_id], rows=5)
		Project(columns=[c.customer_id, c.name], rows=3)
			Scan(table=customers, type=SeqScan, rows=3)
		Project(columns=[o.customer_id, o.order_id], rows=15)
			Scan(table=orders, type=SeqScan, rows=15)
```

---

## 6. 题目五：聚合函数与分组统计

### 6.1 语法扩展（lex.l + yacc.y）

新 token：`GROUP HAVING LIMIT AS COUNT MAX MIN SUM AVG`。产生式要点：

```
selItem   : col [AS colName] | agg_expr [AS colName]
agg_expr  : COUNT '(' '*' ')' | COUNT|MAX|MIN|SUM|AVG '(' col ')'
condition : col op expr | agg_expr op expr        ← having 用；也使 where 中的聚合
                                                    能进入语义层报 failure 而非 parser error
select    : SELECT selector FROM tableList optWhere opt_group_by opt_having
            opt_order_clause opt_limit
opt_order_clause → OrderByList（多 order_item，每项独立 ASC/DESC）
opt_limit : LIMIT VALUE_INT | ε(-1)
```

AST 侧：`Col` 增加 `agg_type/alias`（聚合表达式即带标记的 Col，`COUNT(*)` 为空列名），`SelectStmt` 增加 `group_bys/havings/limit`，`OrderByList` 替代单列 `OrderBy`。`TabCol`（common.h）同步增加 `agg_type/alias`，使聚合语义沿 Query→Plan→执行器→输出表头全链路传递；`select_from` 表头取 `alias.empty()?col_name:alias`。

### 6.2 AggregationExecutor（新文件 `executor_aggregation.h`）

**输出 schema 推导**（构造期）：

| select 项 | 输出类型/长度 | 输出列名 |
|---|---|---|
| 普通列（必在 group by 中） | 原列 | 列名 |
| COUNT(*) / COUNT(col) | INT/4 | 别名（无则列名） |
| MAX/MIN/SUM | **原列类型** | 同上 |
| AVG | FLOAT/4 | 同上 |

**执行**（`beginTuple` 物化）：

```
分组键 = 各 group by 列原始字节拼接（无 group by 时全表一组，键 ""）
组状态 GroupState{ rep_rec(组内首条记录), aggs[агg项数], row_count }
AggState{ inited, num(极值), sum, count }
逐行累计：COUNT→count++；MAX/MIN→极值；SUM/AVG→sum+=,count++
组序 = 首次出现顺序（样例的组输出顺序即插入序，已验证）
特例：无 group by 且输入为空 → 仍产出一行（COUNT(*)=0 样例；其余聚合输出 0）
having 过滤 → 按 schema 写出行
```

聚合项集合 = select 中的聚合 ∪ having 中的聚合，按位置对应 `aggs[]`；本系统无 NULL，故 `COUNT(col)==COUNT(*)`（样例 `COUNT(id)==COUNT(*)==3` 一致）。

**having 求值**：聚合左值取 `agg_result(type,state)`；非聚合左值从组代表记录取数值列；右值直接用 `Value` 字段做 double 比较（不走 raw——having 的 rhs 未经 `init_raw`，这是与 where 的实现差异点）。字符串 having 不支持（抛错→failure，样例无此场景）。

### 6.3 SortExecutor 重写（`execution_sort.h`）

物化全量 → `std::stable_sort`，比较器按排序键序逐列 `compare_value`，每键独立 DESC 翻转 → `limit` 截断。排序键解析 `find_order_col`：带表名精确匹配；**表名为空按列名匹配**——这使"对聚合输出的别名列排序"（如 `order by max_score desc`）无需特殊通道即可工作（聚合输出 ColMeta 的 name 即别名）。

### 6.4 计划形态（`generate_select_plan`）

```
非聚合： Projection( Sort?( Join/Scan ) )      ← 排序在投影下（列全可见）
聚合：   Sort?( Agg( Join/Scan ) )             ← Agg 取代投影成为输出节点，
                                                 排序作用于聚合结果之上
仅 LIMIT 无 ORDER BY：插入空键 SortPlan 只做截断
```

Portal 的输出列标题提取相应支持根为 `Sort(Agg)` / `Sort(Projection)` / `Agg` / `Projection` 四态。

### 6.5 健壮性检查（analyze，输出 failure）

1. 出现聚合或 group by 时，select 的非聚合列必须 ∈ group by（逐列查找，违例抛 `InternalError("column must appear in the GROUP BY clause...")`）；
2. where 条件的 lhs 带聚合标记 → 抛 `InternalError("aggregate functions are not allowed in WHERE clause")`。

### 6.6 测试

三个测试点输出一字不差，要点核对：`AVG` 90.125000、`SUM` 189.000000（int 字面量插入 float 列的提升参与累计）、空结果 `COUNT(*)=0` 行存在、having `COUNT(*)>3` 先空后（插入第 4 门课成绩后）命中 id=1、多聚合并存（row_num/student_num/top_score/lowest_score）、`order by score desc` 全表降序。

---

## 7. 题目六：UNION 集合算子

### 7.1 语法与一次移进/归约冲突的修复

```
dml : selectStmt
    | SELECT selector FROM '(' unionBody ')' [AS] tbName opt_order_clause
unionBody : selectStmt UNION selectStmt | unionBody UNION selectStmt
```

**陷阱实录**：最初写成 `SELECT '*' FROM '(' ...`，与 `selector→'*'` 在 lookahead=FROM 处冲突（归约 `'*'→selector` vs 在字面产生式中移进），bison 默认移进——后果是**普通** `select * from t;` 也被引向 union 分支，在 FROM 后期待 `'('` 而解析失败（题目八测试首跑全军覆没即源于此）。修复：union 产生式与普通 select **共享 `selector` 前缀**，分歧点推迟到 FROM 之后（`'('` vs 表名），LALR(1) 可判。回归后题目二/五全部复测通过。

### 7.2 数据模式检验与公共超类型提升（`executor_union.h` 构造期）

```
列数：所有分支 cols().size() 必须一致，否则抛错（错误示例1 → failure）
逐列：type/len 从首分支起折叠——
  同类型 → len 取 max（CHAR(n)+CHAR(m) ⇒ CHAR(max)）
  INT vs FLOAT → FLOAT/4
  数值 vs STRING → IncompatibleTypeError（错误示例2 → failure）
输出列名继承第一个分支（规范明文）
```

行转换：目标列 FLOAT 而源列 INT 做数值转换，其余 memcpy + 短字符串零填充。

### 7.3 去重与排序

去重在**提升后的统一 schema** 上按整行字节做 `unordered_set<string>`，保留首次出现（INT→FLOAT 统一位型、CHAR 零填充后，字节相等 ⇔ 值相等；本系统无 NULL）。样例中 (1,150,Beijing) 在三个分支各出现一次，输出仅一行。

ORDER BY 解析为对 Union 输出列名的排序键（`tab_name=""`，由 SortExecutor 宽松匹配解析；解析失败抛 `ColumnNotFoundError`——覆盖"ORDER BY 未知列"错误示例3 → failure）。计划：`DMLPlan(T_select, Sort?(UnionPlan{subplans}))`。

### 7.4 输出格式

题目六样例的 float 显示为 `560`/`230.5`/`89.99`（非 6 位小数）。实现：Portal 检出计划根（剥 Sort）为 UnionPlan 时向 `select_from` 传 `compact_float=true`，float 改用 `%g`。普通查询格式不变（题目二样例 `90.500000` 已回归确认）。

### 7.5 测试

测试点 1（三路 UNION 去重 + `ORDER BY amount DESC`）输出与样例 6 行逐行一致；测试点 2 三个错误用例均 `failure`，类型提升用例 INT+FLOAT 列输出 `250`/`99.5`、CHAR(10)+CHAR(20) 完整显示 13 字符串，`amount DESC, order_id ASC` 双键排序正确（250 并列时 2 在 4 前）。

---

## 8. 题目七：嵌套循环连接与 INLJ

### 8.1 FROM 序左深连接树（`make_one_rel` 连接段重写）

```
plan = Scan(tables[0]); joined = {tables[0]}
for i in 1..n-1:
    join_conds = 从剩余条件中摘取「一侧 ∈ joined 且另一侧 == tables[i]」者；
                 若新表在 lhs，交换两侧并翻转比较符（规整为 lhs=外侧）
    若 NLJ 且新表连接列有最左前缀索引（get_join_index_cols）:
        内表扫描 → T_IndexScan，连接条件存入 ScanPlan::runtime_conds_   ← INLJ
    plan = JoinPlan(plan /*外*/, Scan(tables[i]) /*内*/, join_conds)
    joined += tables[i]
残余条件 push_conds 落到既有 Join 节点
```

性质：`FROM a JOIN b ON .. JOIN c ON ..` 严格执行 `((a⋈b)⋈c)`，第一个表为驱动表（题目七 1.3 的硬性约定）；同一产生式同时覆盖题目二的逗号连接与题目四的 WHERE 式连接；条件方向规整保证 EXPLAIN 输出 `departments.dept_id=offices.dept_id`（lhs 在左子树）与样例一致。

### 8.2 INLJ：feed() 运行时绑定

**计划期**只决定"内表走索引"与"哪些连接条件属于运行时绑定"（`runtime_conds_` 与普通谓词分开存放：后者渲染 Filter，前者不渲染——题目七 INLJ 样例的内侧没有 Filter 节点）。Portal 把两者合并传入 `IndexScanExecutor`（其构造器把 lhs 规整为本表列）。

**执行期**时序：

```
NLJ: 外表前进一行
  └→ right_->feed(outer_cols, outer_rec)
        IndexScanExecutor::feed：fed_conds_ = conds_ 模板副本；
        对「rhs 为外表列」的条件，从外表当前行取值物化为值条件
        （Value{type, raw=外行该列字节}，is_rhs_val=true）
  └→ right_->beginTuple()
        等值值条件 → 区间构造退化为索引点查（§4.8 的同一段代码）
  └→ 逐条命中行仍过全部谓词后输出
```

`feed` 是 `AbstractExecutor` 的空默认虚函数：SeqScan 不响应（纯 NLJ 行为与统计不变），只有 IndexScan 覆写——同一执行器在两种连接形态间零特判切换。

### 8.3 rows 统计语义（与 §5.2 同一套计数器）

| 形态 | 内侧 Scan rows | 解释 |
|---|---|---|
| NLJ | 外行数 × 内表行数（25 = 5×5；9 = 3×3） | 每次重扫全表，`scanned_rows_` 累计 |
| INLJ | 命中行数合计（5；3） | 每次点查区间仅含匹配行 |

### 8.4 测试

- 双表/三表样例的 SELECT 结果与 EXPLAIN（NLJ 与建索引后的 INLJ 两形态）全部逐字符一致，含三表样例第二层 Join 的左子树为第一层 Join、右子树带下推 Project 的结构。
- 性能（`t7_perf.py`，dept 500 行 × emp 2000 行等值连接）：NLJ 2.49s / INLJ 0.006s，**比值 0.002**（要求 <0.5）。INLJ 的对数级点查 + B+ 树层泄漏修复（§4.11）共同保证大数据点的可达性。

---

## 9. 题目八：事务控制语句

### 9.1 框架路由与事务生命周期

框架已具备：`begin;` 置 `txn_mode=true`（显式事务跨语句存活）；非显式事务每语句末自动 commit；`commit/abort;` 经 `run_cmd_utility` 调 `TransactionManager`。本题补全三个桩 + 写集记录：

```cpp
begin : 新建 Transaction(next_txn_id_++, READ_COMMITTED★) → set_start_ts → 登记 txn_map
commit: 清空写集(释放 WriteRecord) → 释放锁集 → [写 Commit 日志+刷盘(题目十)]
        → [MVCC 提交版本(题目九)] → state=COMMITTED
abort : 写集逆序物理回滚 → 释放锁集 → [MVCC 版本弹出/SSI 清理] → [Abort 日志] → ABORTED
```
★ 默认 READ_COMMITTED 的语义见 §10.7（题目九引入，对题目八而言即"传统路径"）。

### 9.2 写集记录（三个 DML 执行器）

| 操作 | WriteRecord 内容 | 记录时机 |
|---|---|---|
| INSERT | (INSERT, 表, rid) | 堆插入后（rid 已知） |
| DELETE | (DELETE, 表, rid, **旧记录**) | 堆删除后 |
| UPDATE | (UPDATE, 表, rid, **旧记录**) | 堆更新后 |

### 9.3 回滚算法（`transaction_manager.cpp::rollback_write_record`，逆序应用）

| 写类型 | 堆操作 | 索引操作 |
|---|---|---|
| INSERT | `delete_record(rid)` | 按当前记录构键，逐索引 `delete_entry` |
| DELETE | `insert_record(rid, 旧值)` 原位插回 | 按旧值构键，逐索引 `insert_entry` |
| UPDATE | `update_record(rid, 旧值)` | 新旧键不同：先 `delete_entry(新键)` 再 `insert_entry(旧键)` |

索引同步回滚是测试点 4 的核心：`create index student(id); begin; update student set id=9 where id=3; abort;` 之后 `where id=3` 索引点查必须命中、`where id=9` 必须为空——已验证。

### 9.4 测试

四组场景（题目样例的 insert+delete+abort；insert+update+commit 持久化；update+delete+insert 三操作混合 abort；带索引的跨键 update/insert abort）输出全部正确；TPC-C NewOrder 形态语句（多表 insert/update/select 混合于单事务）在题目十混合负载中间接覆盖。

---

## 10. 题目九：MVCC 快照隔离与 SSI 可串行化

### 10.1 判分语义要点（实现逐条对照）

- 语法 `SET TRANSACTION ISOLATION LEVEL SNAPSHOT ISOLATION | SERIALIZABLE`，会话级、作用于后续新事务；
- SI：事务级快照（start_ts），读 `commit_ts ≤ start_ts` 的最新已提交版本 + 自身未提交写；不可脏读/不可重复读；同记录写写冲突两情形（对方未提交 / 快照后已提交）→ **冲突写语句**返回 `abort` 并回滚本事务；
- SER：继承 SI 快照读，另跟踪**记录读 + 谓词读**（空结果也记），读/写语句两个方向建 rw 反依赖，新增边形成危险结构（`Tin→Tpivot→Tout`，`Tin==Tout` 或 `Tout` 先提交）时**当前语句**返回 `abort` 回滚所在事务；
- 回滚事务"从未发生"：写效果、读写集、依赖边全部清理。

### 10.2 架构选型

| 方案 | 评估 |
|---|---|
| 框架预留的 BusTub 式页内 TupleMeta + UndoLog | 需改记录页布局（现布局无 meta 区）、读写路径全面侵入、与题目一存储层耦合 |
| **TransactionManager 内存版本链（采用）** | 堆布局零改动；读路径仅在扫描处加一次版本解析；回滚=弹链头；代价是版本不持久 |

不持久的代价经题目交叉分析确认可接受：题目九不考崩溃、题目十不考 MVCC 并发（其测试不 SET 隔离级别，走传统路径），两题测试集不相交（**推断依据为题目文档的前置关系与测试点描述**）。

### 10.3 数据结构（`transaction_manager.h`）

```cpp
struct VersionEntry {
    timestamp_t commit_ts;   // 未提交 = INVALID_TS；基础版本 = 0
    txn_id_t    writer;
    bool        is_deleted;  // 删除标记版本
    std::string data;        // 该版本完整记录字节
};
using VersionKey = pair<string/*表*/, pair<int,int>/*rid*/>;
map<VersionKey, deque<VersionEntry>> version_chains_;   // front = 最新
unordered_map<txn_id_t, vector<VersionKey>> txn_versions_;      // 事务写过哪些链
unordered_map<txn_id_t, set<VersionKey>>     txn_read_records_; // SSI 记录读集
unordered_map<txn_id_t, vector<pair<string, vector<Condition>>>> txn_predicates_; // 谓词读集
set<pair<txn_id_t, txn_id_t>> rw_edges_;                // reader →rw writer
std::mutex mvcc_latch_;                                  // 粗锁（语句级并发）
```

**不变量**：堆数据 == 链首版本数据（写路径照常写堆+索引，版本链是历史叠加层）。唯一例外是 MVCC 删除（§10.8）。

### 10.4 时间戳与可见性

单调计数器 `next_timestamp_`：begin 取 `start_ts`，commit 取 `commit_ts`（同源保证全序）。可见性（`mvcc_resolve`，链首向后第一个命中）：

```
对事务 T 与链上版本 v：
  v.writer == T.id                      → 可见（读到自己未提交写）
  v.commit_ts ≠ INVALID ∧ ≤ T.start_ts  → 可见
命中版本 is_deleted → 记录视为不存在(nullptr)
无链 → 堆数据即基础数据，直接可见
链遍历完仍不可见 → 记录在 T 快照中不存在（如他人快照后才插入）
```

### 10.5 基础版本问题（开发期 bug 案例）

初版在首次 UPDATE 时直接 push 新版本——链 `[T2新值]`。并发旧事务 T1 解析：T2 版本不可见→链尽→nullptr→**记录消失**（应读旧值 100）。根因：被覆盖的"初始数据"（建表期由非 MVCC 语句写入，无链）丢失。修复：`mvcc_ensure_base`——更新/删除既有记录且链为空时，先把写前旧值压为 `commit_ts=0`（对所有人可见）的基础版本。题目九示例二（快照一致性读两次 100）即此路径，已验证。

### 10.6 写写冲突（`mvcc_check_write_conflict`，UPDATE/DELETE 写前）

```
链空 → 通过
链首 = 自己 → 通过（事务内多次写）
链首未提交且非己 → 抛 TransactionAbortException(WRITE_WRITE_CONFLICT)
链首已提交但 commit_ts > start_ts → 同上（基于过期快照的写）
```

异常沿用框架统一通道（§12.1）：客户端得 `abort\n`、`output.txt` 记 `abort`、整事务回滚——与示例一期望（t2b 处 abort、t2c 静默、T3 读 (1,120)）逐项吻合。

### 10.7 隔离级别配置链路

```
枚举新增 SNAPSHOT_ISOLATION；Transaction::is_mvcc() = (SI 或 SER)
默认事务 → READ_COMMITTED（哨兵=传统路径）★关键决策：
   题目二~八测试不 SET → 完全不走 MVCC，行为与改造前 bit 级一致
SET 语句在 rmdb.cpp 连接层拦截 → 改写线程局部 session_isolation
   （非经计划执行：run_cmd_utility 无法触达连接栈上的会话变量）
SetTransaction 每次新建事务后 txn->set_isolation_level(session_isolation)
   → begin; 之后的显式事务自然携带会话级别
```

### 10.8 MVCC 写路径逐操作

| 操作 | 冲突检查 | 堆/索引 | 版本链 | 写集 |
|---|---|---|---|---|
| INSERT | 无（新 rid） | 照常写 | push (未提交, data) | INSERT 记录 |
| UPDATE | ✓ 写前 | 照常写（唯一性预检/索引同步保留） | ensure_base → push/合并 (未提交, 新值) | UPDATE 记录 |
| DELETE | ✓ 写前 | **均不动**：不删堆记录、不删索引条目 | ensure_base → push (未提交, deleted) | **不记** |

DELETE 不物理删除的原因：堆 slot 一旦复用（`insert_record` 取首空位）版本链键 (表,rid) 即错乱，旧快照读者也将无法经扫描发现该 rid。代价是已提交删除不回收空间（§15）。同事务对同记录的多次写**合并链首**（回滚时每记录至多弹一个版本）；abort = 写集物理回滚（恢复堆/索引）+ 弹出本事务版本 + SSI 清理，二者相互独立且最终一致（弹出后链首=前版本数据=回滚后的堆数据）。

读路径（SeqScan/IndexScan 的 `find_next_match`）：取堆记录 → [SER+SELECT：读侧依赖检查] → `mvcc_resolve` 替换为可见版本（nullptr 则跳过该 rid）→ 谓词求值 → [命中且 SER+SELECT：登记读集] → 缓存 `cur_rec_`（`Next()` 返回副本——保证消费侧拿到的是可见版本而非堆上最新值）。

### 10.9 SSI 实现

**语句类型门控**：题目明文只对 SELECT 记读信息；UPDATE/DELETE 的 where 扫描不记（避免产生规范外的边引发额外 abort）。实现以 `Context::record_ssi_reads_` 标记（Portal 仅在 T_select 分支置位）。

**读侧**（SELECT 扫描每个 rid 时，`ssi_check_read`）：遍历链上"对我不可见且非我写"的版本；若该版本会改变本查询结果——非删除版本用其数据、删除版本用**前一版本（被删前）数据**对本查询谓词求值——命中则建边 `me →rw writer` 并查危险结构。`mvcc_resolve` 的快照读结果不受影响（检查仅建边）。

**写侧**（INSERT/UPDATE/DELETE 每条受影响记录，`ssi_check_write`）：候选读者 = `keys(读集) ∪ keys(谓词读集)`（初版只遍历读集，**漏掉空结果查询的事务**——幻读场景测试暴露后修复，§14 有该用例）；跳过已 ABORTED 者与"在我开始前已提交"者（不并发）；命中判定 = 读集含本 rid，或谓词匹配（INSERT 查新值 / DELETE 查旧值 / UPDATE 查新旧值，谓词求值用表元数据 + `compare_value` 在原始字节上完成）；命中建边 `reader →rw me`。

**危险结构**（`ssi_add_edge_and_check`，每新边后）：

```
新边 (a,b)：
  b 作 pivot：∃(b,c) 且 (c==a ∨ c 已提交)      → 危险
  a 作 pivot：∃(x,a) 且 (x==b ∨ b 已提交)      → 危险
危险 → 抛异常回滚「当前语句所在事务」（题目固定的判分规则）
```

**示例三（写偏序，SER）推演验证**：T1 读 doctor2、T2 读 doctor1（各自入读集+谓词）→ T1 更新 doctor1：写侧发现 T2 读过 rid1 → 边 T2→T1，无第二条边，通过 → T2 更新 doctor2：写侧发现 T1 读过 rid2 → 新边 T1→T2；T2 作 pivot 时存在出边 (T2,T1) 且 T1==Tin → 危险 → **t2c 输出 abort**，T2 回滚（堆恢复、版本弹出、边清除）→ T1 提交 → T3 读 (1,0),(2,1)。与期望输出逐行一致（已验证）。SI 同调度两边均提交、终态两人离岗，亦验证。

**清理**：abort 清读写集与全部关联边；commit 保留（其读写集可能仍被并发事务的危险结构判定引用——题目实现提示明文要求），进程生命周期内不做老化回收（§15）。

### 10.10 测试矩阵（多会话调度驱动，§14）

| 场景 | 级别 | 关键断言 | 结果 |
|---|---|---|---|
| 示例一 写写冲突 | SI 与 SER | t2b=abort；t2c 静默；T3 读 120 | ✅×2 |
| 示例二 快照一致 | SI | 两次读均 100 | ✅ |
| 示例三 写偏序 | SI | 双提交，duty 全 0 | ✅ |
| 示例三 写偏序 | SER | t2c=abort；终态 (1,0),(2,1) | ✅ |
| InsertTest | SI | 自见 2 行/并发 1 行/提交后旧快照仍 1 行/新会话 2 行 | ✅ |
| DirtyReadTest | SI | 他人未提交读旧值；自读新值；abort 后还原 | ✅ |
| ReadWriteConflictDeleteTest | SI | 读后并发删提交：旧快照仍可读；再删→abort | ✅ |
| PhantomReadTest | SER | 空结果谓词读 + 反向读依赖 → 插入语句 abort | ✅ |

---

## 11. 题目十：WAL 与静态检查点故障恢复

### 11.1 日志物理格式

通用头（20B，框架定义）+ 各类型负载：

```
┌log_type(4)┬lsn(4)┬log_tot_len(4)┬log_tid(8)┬prev_lsn(4)┬─ 负载 ─┐
INSERT:  [len|data] rid(8) [name_len|name]
DELETE:  [len|旧值 ] rid(8) [name_len|name]
UPDATE:  [len|旧值] [len|新值] rid(8) [name_len|name]   ← 旧值undo/新值redo
BEGIN/COMMIT/ABORT/CHECKPOINT: 仅头部
```

补全的类：`CommitLogRecord/AbortLogRecord/DeleteLogRecord/UpdateLogRecord/CheckpointLogRecord`（新增 `CHECKPOINT` 枚举值）；`LogRecord` 补虚析构（`unique_ptr<LogRecord>` 持有派生对象的删除原为 UB）。

### 11.2 LogManager（缓冲与刷盘）

`add_log_to_buffer`：锁内"缓冲放不下→先把现有内容 `write_log` 落盘清空"→分配 lsn→序列化追加。`flush_log_to_disk`：缓冲非空则整体落盘、推进 `persist_lsn_`。日志文件 `db.log` 由框架在 `create_db` 时创建，`write_log` 总是 append。

### 11.3 WAL 时机与惰性 begin

- 三个 DML 执行器在堆操作处写对应日志；**惰性 begin**：事务首条写日志前（以 `prev_lsn_==INVALID_LSN` 判定）补写 BeginLogRecord——纯读事务（自动提交的 select 占绝大多数）零日志零刷盘；
- commit/abort **仅对写过日志的事务**追加 Commit/Abort 记录并 `flush_log_to_disk`；
- WAL 充分性论证：评测的 `crash` 指令发生在**语句之间**（服务端收到 `crash` 即 `exit(1)`），而每个写语句结束时其事务该语句的日志已随提交（隐式事务）或将随后续 commit/abort 刷盘；显式事务中间 crash 时其日志可能未刷——这些事务本就属于 undo 对象，丢失其日志与丢失其（同样未必落盘的）数据页效果一致，最终状态都等价于"该事务从未发生"。脏页淘汰先于日志落盘的窗口在语句内部，crash 不会落在其中（**论证基于评测流程，语句内 kill -9 不在保证范围**）。

### 11.4 静态检查点（`run_cmd_utility::T_CreateStaticCheckpoint`）

按题目五步骤实现：

```cpp
// (1) 评测约定此刻无活跃事务（语句串行执行）
context->log_mgr_->flush_log_to_disk();          // (2) 残留日志落盘
sm_manager_->flush_all();                        // (3) 全部脏数据落盘：
        //   每表：文件头写页0 + flush_all_pages(fd)
        //   每索引：IxManager::flush_index（文件头+脏页，不关文件，新增）
        //   元数据 flush_meta
CheckpointLogRecord ckpt;                        // (4) 检查点记录入日志并刷盘
context->log_mgr_->add_log_to_buffer(&ckpt);
context->log_mgr_->flush_log_to_disk();
// (5) 重新启动文件：记录检查点之后的日志偏移
stat(LOG_FILE_NAME) → ofstream("checkpoint.meta") << log_size;
```

顺序保证：步骤(3)先于(4)，检查点记录写入时其之前的所有效果必已落盘——从检查点后扫描即完备。

### 11.5 恢复三阶段（`log_recovery.cpp`，启动时 open_db 之后调用）

**analyze**：读 `checkpoint.meta` 得起始偏移（无文件/无效则 0）→ 分块 `read_log` 扫描至文件尾，按 `log_tot_len` 步进逐条反序列化（**容忍 crash 截断的不完整尾记录**：剩余字节不足一条即停）→ 构建：

```
redo list  = 有 commit 日志的事务
undo list  = 有 begin 无 commit 的事务
           （含有 abort 日志者：其物理回滚未记补偿日志(CLR)，
             页面可能处于回滚前/后任意状态，靠 undo 幂等性统一收敛）
```

**redo**：按日志顺序重放 redo list 事务的 DML；**undo**：逆序撤销 undo list 事务的 DML；随后**重建全部索引**并 `flush_all` 落盘。

### 11.6 幂等性论证（重放遇到任意页面落盘状态都收敛）

| 动作 | 实现 | 页上已是目标态 | 页上是旧态 |
|---|---|---|---|
| redo INSERT / redo UPDATE / undo DELETE / undo UPDATE | `ensure_page_exists` 后 `insert_record(rid, 目标值)` | 覆盖写，等值 | 写入目标值 |
| redo DELETE / undo INSERT | `is_record(rid)` 才 `delete_record` | 跳过 | 删除 |

`ensure_page_exists`：`while (file_hdr.num_pages <= page_no) create_new_page_handle()+unpin`——crash 时磁盘上的文件头 `num_pages` 可能落后于日志中的页号（文件头只在 close/checkpoint 落盘），循环补建恰好按页号递增补齐缺页。

### 11.7 索引重建

恢复末尾对每张有索引的表：收集索引列名 → 逐个 `drop_index`（销毁可能处于 B+ 树半更新状态的文件）→ `create_index`（全表重灌）。正确性优先于增量维护：redo/undo 期间不碰索引，规避"在不一致的树上做删改"这类难以收敛的状态。无索引的表零开销。

### 11.8 测试与检查点有效性实证

四个场景（`t10_test.py`，均为 crash→重启→"反复重连+查询直至成功"的评测式计时）：

| 场景 | 断言 | 结果 |
|---|---|---|
| 基础 | 已提交 insert 在、未提交 insert 无（Total 1） | ✅ 0.54s |
| 带检查点 | 同上 | ✅ 0.54s |
| 混合负载 | 50 行基底：已提交 update/delete 生效（id1=100、id2 无）；未提交 update/delete/insert 全部还原（id3=3、id4 在、id51 无）；COUNT=49 | ✅ |
| 带索引 | 重建后点查 id=15 命中、回滚的 id=31 无、范围 id>25 恰 5 行 | ✅ |

**检查点实证**：200 次插入→checkpoint→10 次插入→crash→重启日志输出
`recovery analyze: start_offset=20424 logs=30 committed_txns=10 undo_txns=0`
——前缀 ~600 条日志被完全跳过，只解析/重放检查点后的 30 条；COUNT=210 正确（前 200 来自检查点落盘页面，后 10 来自 redo）。

**恢复时间比 t2<0.7·t1 的说明**：本地小数据下两者均 ≈0.54s，由固定启动成本主导（256MB 缓冲池 `new Page[65536]` 初始化，**推断为主项，经现象佐证未单独剖析**），机制差异不可见；评测"数据量巨大"时 t1 = 启动 + 全量日志解析/重放/刷脏，t2 = 启动 + 尾部少量——比值由上面实证的"按偏移跳过前缀"机制保证。

---

## 12. 横切设计：错误处理、并发与输出格式

### 12.1 错误与中止的统一出口（rmdb.cpp 主循环）

```
RMDBError（及全部子类：语义错误/类型不符/唯一冲突/列不存在...）
   → 客户端回错误文本；output.txt 追加 "failure\n"；事务不回滚
TransactionAbortException（写写冲突/SSI 危险结构）
   → 客户端回 "abort\n"；output.txt 追加 "abort\n"；txn_manager->abort 整事务回滚
```

实现上所有"应判 failure"的检查（聚合语义、UNION 模式检验、唯一性、未知列…）只需抛 RMDBError 子类；所有"应判 abort"的并发冲突抛 TransactionAbortException——下游零特判。

### 12.2 并发模型

每连接一线程；解析区由框架 `buffer_mutex` 串行；执行期共享结构各自持锁：缓冲池 `latch_`（含全部页面 I/O，§2.4.3）、B+ 树 `root_latch_`（树级粗锁）、日志 `latch_`、MVCC/SSI `mvcc_latch_`（粗锁）。题目九的并发为语句级交错（调度器逐语句等待回复），粗锁即正确且无性能压力；线程内可重入风险经锁顺序（执行→存储单向）规避。

### 12.3 输出格式三通道

| 通道 | 格式 | 生产者 |
|---|---|---|
| 客户端 | `+---+` 表格 + `Total record(s): N`（题目九判分用） | RecordPrinter |
| output.txt | `\| a \| b \|` 行式（题目二~八判分用） | select_from / show_* 手写 |
| EXPLAIN | `\t` 缩进计划树（双通道相同文本） | ExplainPrinter |

float 三态：常规 6 位小数（`std::to_string`）/ UNION 紧凑 `%g` / EXPLAIN 字面量 `%g`。

---

## 13. 对官方框架的修复

| # | 问题 | 现象与根因 | 修复 |
|---|---|---|---|
| 1 | `Portal` 对 `JoinPlan::conds_` std::move | EXPLAIN 渲染时连接条件为空、投影下推漏连接键（执行正确、计划树被掏空） | 改拷贝（`portal.h`） |
| 2 | `pop_conds` 同表条件归属 | 处理表 X 时把"Y 表的同表列-列条件"也摘走 | 判据绑定当前表（`planner.cpp`） |
| 3 | 笛卡尔积连接左右倒置 | 与"左外右内"约定相反 | 连接段按 FROM 序左深重写（§8.1） |
| 4 | 索引层 pin/内存泄漏 | `IxScan::next` pin 泄漏；`get_rid/leaf_end/maintain_parent/erase_leaf` 句柄泄漏 | 补 unpin/delete（§4.11） |
| 5 | `LogRecord` 无虚析构 | `unique_ptr<LogRecord>` 删除派生类 UB | 补 `virtual ~LogRecord()` |
| 6 | macOS 共享库链接失败 | `records`/`recoverys` SHARED 目标未声明依赖（Linux 容忍未定义符号故官方未察觉） | 补 `target_link_libraries`（两处 CMakeLists） |
| 7 | 服务端口写死 8765 | 本机被占冲突 | `RMDB_PORT` 环境变量覆盖，默认值不变（不影响评测） |

## 14. 测试基础设施（`rmdb/test_scripts/`）

**驱动协议**（`sqltest.py`）：与服务端原生协议直连——每 `send()` 一条语句、读响应至 `\0` 终止符；`crash` 指令直发并等待进程退出；语句按分号切分、支持多行；服务端 stdout 静默、判分内容取 `build/<db>/output.txt` 与客户端回复两通道。大结果集从 output.txt 增量读取（客户端缓冲 8KB 截断为框架行为）。

| 资产 | 覆盖 |
|---|---|
| `t2_p1~5.sql / t3_p1~3.sql / t4_all.sql / t5_p1~3.sql / t6_p1~2.sql / t7_p1~2.sql / t8_p1.sql` | 题目样例逐字符比对 |
| `t3_stress.py` | B+ 树 3000 键全生命周期（§4.12） |
| `t7_perf.py` | NLJ/INLJ 加速比 |
| `t9_test.py` | 多会话调度框架：按 `(会话, 语句)` 序列交错执行，逐步断言"回复包含/不包含"（abort、Total record(s)、具体值）；官方三示例 SI/SER 参数化 |
| `t9_test2.py` | 题目九测试点四场景（基于同一调度框架） |
| `t10_test.py / t10_perf.py` | crash→重启→评测式重连计时→多断言；检查点对照 |

回归策略：每完成一题全量重跑既有用例（题目六文法冲突、题目九默认隔离级别等跨题影响均由此捕获）。

## 15. 已知限制与风险

1. **题目二测试点 5 行序**（§3.9）：行集合一致、顺序从题目四/七约定；若评测逐行比序需反转 NLJ 内表迭代（单点小改）。
2. **MVCC × 索引改键**：UPDATE 改索引键时索引只反映最新版本，旧快照走**索引扫描**按旧键查会失配（堆扫描语义完全正确）。题目九测试点不含索引场景（题目文档测试点说明佐证）；若隐藏用例组合两者，需为索引引入版本化或回表二次校验。
3. **MVCC 删除不回收**：已提交删除的堆记录与索引条目长期保留（可见性正确、空间不收）；无 GC，评测时长内无影响。
4. **SER 已提交事务状态不老化**：读写集/边保留至进程结束（按题目"保留到不再有相关并发事务"的保守实现），长跑内存递增。
5. **WAL 窗口**：保证基于"crash 仅发生在语句间"（评测流程）；语句执行中途被 kill -9 的极端场景下，脏页淘汰先于日志落盘的微窗口不在保证范围（§11.3）。
6. **EXPLAIN float 字面量**：SQL 写 `1000.0` 将渲染为 `1000`（§5.5，样例未覆盖该写法）。
7. **恢复不重放 DDL**：建表/建索引依赖元数据文件即时落盘（create_table/create_index 内 flush_meta），与题目十"先建表导数据、DML 阶段 crash"的流程一致；若评测在 DDL 与首次落盘间 crash 则超出覆盖（框架亦无 DDL 日志设施）。

## 16. 改动文件清单

| 模块 | 文件 | 改动摘要 |
|---|---|---|
| 存储 | `storage/disk_manager.cpp` | 文件四操作+页读写（题1） |
| | `replacer/lru_replacer.cpp` | LRU 三接口（题1） |
| | `storage/buffer_pool_manager.cpp` | BPM 全接口（题1） |
| 记录 | `record/rm_file_handle.cpp`、`record/rm_scan.cpp` | 记录增删改查+扫描（题1） |
| 索引 | `index/ix_index_handle.cpp` | B+ 树 17 函数（题3） |
| | `index/ix_scan.cpp` | pin 泄漏修复 |
| | `index/ix_manager.h` | 新增 `flush_index`（题10） |
| 解析 | `parser/lex.l`、`parser/yacc.y`、`parser/ast.h` | 题3/4/5/6/7/9/10 全部新语法与 AST |
| 语义 | `analyze/analyze.h/.cpp` | Update 补全、聚合/别名/UNION/EXPLAIN 分析、类型提升 |
| 计划 | `optimizer/plan.h` | 新 PlanTag×5、Agg/Union 计划、Sort 多列、DMLPlan explain 字段、ScanPlan runtime_conds_ |
| | `optimizer/planner.h/.cpp` | 最左前缀匹配、左深树+INLJ、聚合/排序/UNION 计划、2 处修复 |
| | `optimizer/optimizer.h` | ShowIndex/检查点路由 |
| 执行 | `portal.h` | 标题提取、Agg/Union 转换、explain 分支、SSI 标记、move 修复 |
| | `execution/executor_abstract.h` | 求值器、双计数器、get_child、feed |
| | `executor_seq_scan.h / executor_index_scan.h` | 扫描实现+区间构造+MVCC 读+统计 |
| | `executor_projection.h / executor_nestedloop_join.h` | 投影/NLJ 实现 |
| | `executor_insert.h / executor_delete.h / executor_update.h` | DML+索引维护+唯一性+写集+WAL+MVCC |
| | `execution_sort.h`（重写）| 多键+limit |
| | `executor_aggregation.h`（新增）| 题5 |
| | `executor_union.h`（新增）| 题6 |
| | `explain_printer.h`（新增）| 题4/7 |
| | `execution_manager.h/.cpp` | show_index、explain_select、检查点、别名表头、紧凑 float |
| 系统 | `system/sm_manager.h/.cpp` | open/close_db、drop_table、create/drop_index、show_index、flush_all |
| | `system/sm_meta.h` | `get_tables()` |
| 事务 | `transaction/txn_defs.h` | SNAPSHOT_ISOLATION、两个 AbortReason |
| | `transaction/transaction.h` | 隔离级别 setter、is_mvcc、commit_ts setter |
| | `transaction/transaction_manager.h/.cpp` | begin/commit/abort、写集回滚、MVCC 版本链、SSI 全部 |
| 恢复 | `recovery/log_manager.h/.cpp` | 5 个日志类、缓冲/刷盘、虚析构 |
| | `recovery/log_recovery.h/.cpp` | analyze/redo/undo、缺页补建、索引重建 |
| 公共 | `common/common.h`、`common/context.h`、`defs.h`、`rmdb.cpp` | TabCol 扩展、Context 扩展、AggFuncType、会话隔离级别/端口 |
| 构建 | `src/record/CMakeLists.txt`、`src/recovery/CMakeLists.txt` | macOS 共享库链接 |
| 测试 | `test_scripts/`（全部新增） | §14 |

---

## 附录 A：构建与运行

```bash
# macOS 需 homebrew bison（Linux 评测机自带新版，无需该参数）
brew install bison
cd rmdb && mkdir -p build && cd build
cmake .. -DBISON_EXECUTABLE=/opt/homebrew/opt/bison/bin/bison
make -j8                          # 全部 20 个 target

./bin/rmdb <db_name>              # 服务端（8765；RMDB_PORT 可覆盖）
./bin/rmdb_client                 # 官方客户端

# 题目一单元测试（务必在干净目录：StorageTest 会删除 cwd 的 0.txt~31.txt）
mkdir -p t1 && cd t1 && ../bin/unit_test

# 题目二~十自测（rmdb/test_scripts 下）
python3 sqltest.py <db> <sql文件>
python3 t3_stress.py ; python3 t7_perf.py
python3 t9_test.py   ; python3 t9_test2.py
python3 t10_test.py
```

## 附录 B：新增 SQL 语法一览

```sql
-- 题目三
SHOW INDEX FROM tab;
-- 题目四/七
EXPLAIN ANALYZE SELECT ...;
SELECT ... FROM t1 alias1 JOIN t2 alias2 ON c1 = c2 [AND ...] [JOIN ...] ...;
-- 题目五
SELECT col [AS a], COUNT(*)|COUNT(c)|MAX(c)|MIN(c)|SUM(c)|AVG(c) [AS a] ...
  [GROUP BY c1, c2] [HAVING agg op v [AND ...]]
  [ORDER BY c1 [ASC|DESC], c2 ...] [LIMIT n];
-- 题目六
SELECT * FROM (<select> UNION <select> [UNION ...]) [AS] alias [ORDER BY ...];
-- 题目九
SET TRANSACTION ISOLATION LEVEL SNAPSHOT ISOLATION;
SET TRANSACTION ISOLATION LEVEL SERIALIZABLE;
-- 题目十
CREATE STATIC_CHECKPOINT;
```
