# RMDB 性能优化方案

**—— 面向决赛 TPC-C 负载与多线程一致性评测的工业级优化路线图（真并发主线）**

| 项 | 内容 |
|---|---|
| 文档性质 | 优化设计方案（规划文档，未实施；所有改动均为提案） |
| 代码基线 | 本仓库 `rmdb/`，十道赛题全部通过自测的版本（2026-06-12） |
| 负载依据 | `决赛性能测试SQL示例.pdf`（TPC-C 五事务）、`数据一致性检验规则.pdf`（4 组跨表不变式）、`测试说明文档2026.pdf`（评测流程与多线程测试点） |
| 主线决策 | **真并发**：行级锁接线 → 拆全局锁 → 单语句路径瘦身（用户拍板；备选"快串行"路线作为回退保留于 §5.3） |
| 证据纪律 | 每个热点结论带 `文件:行号` 锚点（已逐项与源码核对）；推断性内容显式标注【推断】 |

---

## 目录

1. [执行摘要](#1-执行摘要)
2. [评测负载与判分约束分析](#2-评测负载与判分约束分析)
3. [现状性能体检：热点证据卷](#3-现状性能体检热点证据卷)
4. [三个结构性发现](#4-三个结构性发现)
5. [总路线论证](#5-总路线论证)
6. [P0：正确性与功能门槛](#6-p0正确性与功能门槛)
7. [P1：并发主线——拆全局锁](#7-p1并发主线拆全局锁)
8. [P2：单语句路径瘦身](#8-p2单语句路径瘦身)
9. [P3：算法与定向优化](#9-p3算法与定向优化)
10. [测量与验证体系](#10-测量与验证体系)
11. [不建议做清单](#11-不建议做清单)
12. [风险登记册](#12-风险登记册)
13. [分阶段实施时间表](#13-分阶段实施时间表)
14. [附录](#14-附录)

---

## 1. 执行摘要

本方案回答一个问题：**以当前代码为起点，按工业级数据库的标准，决赛前应该做哪些优化、按什么顺序做、怎么验证不做坏。**

三个核心判断：

1. **并发正确性是性能优化的前提，且现在就被考**。全源码 `lock_mgr_->` 调用计数为 0（§4.1）——默认执行模式下没有任何行/表锁；而题目十的 `crash_recovery_multi_thread_test`/`crash_recovery_large_data_test` 是**多线程发送事务 + 事后跨表一致性检验**（测试说明文档2026.pdf p.29）。TPC-C new_order 的 `select d_next_o_id → update d_next_o_id` 是教科书式 read-modify-write：两个并发事务读到同一个 `d_next_o_id` 就会产生重复订单号，直接打破 `d_next_o_id−1 = max(o_id)` 不变式。**任何"拆锁提速"之前必须先把锁接上**，否则越快错得越快。
2. **单语句路径有 ≥50:1 的开销冗余**。一条命中联合索引的点查，当前要经过约 50+ 次堆分配、~20 次互斥锁、5+ 次系统调用、2×8KB memset，而"有用功"只是 ~3 个 B+ 树结点的二分查找加一次行拷贝（§3.2 逐段分解）。消除这些冗余与并发改造正交，二者收益相乘。
3. **决赛存在一个功能缺口**：payment/delivery 事务的 `update ... set w_ytd=w_ytd+:h_amount`、`set c_delivery_cnt=c_delivery_cnt+1` 需要**算术表达式 set 子句**，当前文法只支持 `col=常量`（`parser/yacc.y:461-475` 的 `setClause` 产生式）。不补上这一条，决赛读写事务直接报错，性能无从谈起。

预期量级（【推断】，以 §10 基准实测为准）：P0+P2 完成后单客户端点查延迟降至现状的 1/3 ～ 1/8；P1 完成后多客户端吞吐随核数扩展（受 TPC-C 热点行制约，4~8 客户端区间预计 2~4×）；题目十 t2/t1 比值通过"恢复优化与启动 lazy 化捆绑"策略保持 <0.7。

---

## 2. 评测负载与判分约束分析

### 2.1 决赛负载画像（TPC-C 五事务）

来源：决赛性能测试SQL示例.pdf。逐事务拆解执行特征：

| 事务 | 类型 | 语句构成 | 对引擎的压力点 |
|---|---|---|---|
| new_order | 读写 | 2×多列等值点查 select（含 customer×warehouse 两表连接）、1×update（district RMW）、3×insert、每个订单行还有 item/stock 点查+update+insert（×5~15 行） | 联合索引点查路径、**热点行 RMW**、insert 吞吐、唯一索引维护 |
| payment | 读写 | 2×算术 update（`w_ytd=w_ytd+:h`）、3×点查 select、1×update、1×insert | **算术 set 子句（功能缺口）**、warehouse 单行热点（所有 payment 都更新同一 w_id 行） |
| delivery | 读写 | 1×min 聚合、1×delete、2×update（含 `c_delivery_cnt=c_delivery_cnt+1`）、1×sum 聚合、1×点查 | 聚合（min/sum）走索引或全扫、delete 路径、算术 set |
| order_status | 只读 | count 聚合、order by c_first、3×点查/短范围 | 排序、二级查询模式（c_last 非唯一查找） |
| stock-level | 只读 | 1×点查、1×短范围扫描（`ol_o_id` 区间 20 个订单）、1×count | 范围扫描、count 聚合 |

负载结构性结论：
- **点查占绝对多数**：每个事务 5~15 条语句几乎全是多列等值条件，TPC-C 部署惯例会为 9 张表建联合唯一索引（如 `district(d_w_id,d_id)`、`stock(s_w_id,s_i_id)`）——现有最左前缀匹配（`optimizer/planner.cpp::get_index_cols`）可命中全部模式；
- **写热点高度集中**：payment 43%（TPC-C 标准混比中 payment 占比高且全部触达 warehouse 单行）的更新落在 warehouse/district 少数行上——这同时限定了并发收益上限和锁协议的设计重心；
- **语句逐条发送**：评测驱动按语句粒度发送并等待回复（测试说明文档的调度表形态），意味着**每语句固定开销直接乘进吞吐**。

### 2.2 一致性不变式 → 隔离需求推导

数据一致性检验规则.pdf 给出 4 组**事后校验**的跨表不变式：

```
① d_next_o_id − 1 = max(o_id) = max(no_o_id)        （district/orders/new_orders）
② count(no_o_id) = max(no_o_id) − min(no_o_id) + 1   （new_orders 连续性）
③ sum(o_ol_cnt) = count(ol_o_id)                     （orders/order_line）
④ count(orders) = 初始行数 + new_order 事务数
```

推导：new_order 必须原子地完成"读 d_next_o_id → 写回 +1 → 用旧值插 orders/new_orders/order_line"。并发交错下要维持 ①②④，需要的不是单语句原子性，而是**事务级的写隔离 + RMW 原子性**：
- 两个并发 new_order 读到同一个 `d_next_o_id` → 插入重复 o_id → ①④ 破坏，② 的连续性破坏；
- 结论：district 行的"读→写"必须互斥到事务提交（SS2PL 语义），或读时即取排他锁（保守锁）。§6.3 给出协议设计。

### 2.3 恢复时间测量模型（题目十约束在优化后仍须成立）

测试说明文档 2.5 节：恢复时间从 server 重启进程开始计，到"重连成功且 `select * from district;` 执行成功"为止，0.05s 轮询。即：

```
t = C固定 + T重放        C固定 = 进程启动 + 缓冲池初始化(256MB memset≈0.5s) + open_db + 监听
判分： t2(带检查点) < 0.7 × t1(无检查点)
```

**数学陷阱**：若只优化重放速度（T重放↓）而 C固定 不变，t2/t1 → C/C = 1，**比值恶化**；反之削减 C固定（启动 lazy 化，§9.4）使比值变好。任何恢复路径优化必须与启动优化捆绑评估，且每次合入跑 `test_scripts/t10_perf.py`。

### 2.4 输出与协议语义（优化的红线）

- **output.txt 逐语句可观测**：`test_scripts/t3_stress.py` 在服务端存活期间增量读取 output.txt 校验（评测端可能同样实现）。任何输出缓冲优化必须保证**语句完成、回复客户端之前已 flush**（§8.4）；
- **abort/failure 通道**：写写冲突与 SSI 危险结构由冲突语句回复 `abort\n`；语义错误回复 failure。当前 `rmdb.cpp` 的异常出口已统一，优化不得绕过；
- **题目五健壮性测试的畸形语法**：测试说明文档 p.14 的第二个错误用例为 `select id, MAX(score) as max_score where MAX(score) > 90 from grade group by id;`（**where 在 from 之前**）。该语句无法通过 yyparse；当前 parse 失败路径**不向 output.txt 写任何内容**（`rmdb.cpp:130` 起的 `if (yyparse() == 0)` 无 else 输出），将导致期望的第二个 `failure` 缺行。需补防御（§6.2）。
- **客户端缓冲**：data_send 为 8KB（`BUFFER_LENGTH`），大结果集已有截断省略机制；TPC-C 单语句结果行数小，不构成约束。

### 2.5 多线程评测点清单（并发正确性的判分来源）

| 测试点 | 形态 | 对当前实现的威胁 |
|---|---|---|
| 题目十 crash_recovery_multi_thread_test | **多线程**发送事务（小数据量）→ crash → 恢复 → 一致性检验 | 多线程触及相同行时 RMW 竞态【推断：评测可能按 warehouse 分区行集，竞态或被侥幸规避，但不可赌】 |
| 题目十 crash_recovery_large_data_test | **多线程** + 大数据量 | 同上 + 缓冲池淘汰路径并发压力 |
| 决赛性能测试 | TPC-C 多终端惯例【推断】 | 吞吐与正确性双重考验 |

---

## 3. 现状性能体检：热点证据卷

### 3.1 热点清单（22 项，全部经源码核对）

**A. 每语句固定开销（直接除吞吐）**

| # | 热点 | 证据 | 影响 |
|---|---|---|---|
| A1 | 全局 `buffer_mutex` 罩住 **yyparse + do_analyze**（unlock 在 analyze 之后），仅 plan/execute 在锁外 | `rmdb.cpp:128`(lock)→`:149`(do_analyze)→`:152`(unlock)→`:154`(plan_query) | 多客户端下所有语句的解析+语义分析全局串行——并发吞吐的第一瓶颈 |
| A2 | 每语句 `new Context`；每条 select 打开/关闭 output.txt 一次 | `rmdb.cpp:122`；`execution/execution_manager.cpp::select_from`（`outfile.open(...app)` / `close()`） | 每语句 2 次文件系统调用 + fstream 构造析构 |
| A3 | UPDATE/DELETE 两遍执行：先全量扫描收集 rids，再逐 rid 执行 | `portal.h` T_Update/T_Delete 分支（先 `for(scan...) rids.push_back` 再建执行器） | 点查更新做两次索引下降 |
| A4 | 每语句 2×8KB memset（data_recv/data_send 清零）+ 每语句 3+ 次 stdout printf | `rmdb.cpp` client_handler 循环 | 小而稳定的常数项 |

**B. 每行开销（扫描/点查内循环）**

| # | 热点 | 证据 | 影响 |
|---|---|---|---|
| B1 | `get_record` 每行 `make_unique<RmRecord>` + 整行 memcpy | `record/rm_file_handle.cpp:19-31` | 每读一行一次堆分配 + 一次行拷贝 |
| B2 | `eval_cond` 每行每条件对列做 `std::find_if` 字符串比较（tab_name+col_name），未做构造期绑定 | `execution/executor_abstract.h:56-64`（get_col）及 eval_cond 调用点 | 内循环里做 O(列数) 字符串比较 × 条件数 × 行数 |
| B3 | `IxScan::next()` 每前进一行 `fetch_node`（fetch_page + `new IxNodeHandle`）→ unpin → `delete`；`get_rid()` 同样 | `index/ix_scan.cpp:19,30`；`ix_index_handle.cpp::get_rid` | 索引扫描每行 2 次缓冲池锁 + 2 对 new/delete |
| B4 | NLJ 每个候选行对 `make_unique<RmRecord>(len_)` + 左右两次 memcpy（不匹配也付） | `execution/executor_nestedloop_join.h::find_next_match` | 连接内循环分配/拷贝风暴 |
| B5 | Scan 的 `Next()` 返回记录深拷贝（`make_unique<RmRecord>(*cur_rec_)`） | `executor_seq_scan.h::Next`、`executor_index_scan.h::Next` | 每输出行再多一次分配+拷贝 |

**C. 全局锁与共享结构（并发可扩展性）**

| # | 热点 | 证据 | 影响 |
|---|---|---|---|
| C1 | BufferPoolManager 单一 `latch_`，且**磁盘 I/O 在锁内** | `storage/buffer_pool_manager.cpp:62`(scoped_lock)、`:82`(read_page 在锁内) | 一次缺页 I/O 期间整个缓冲池停摆；点查每语句 ~18 次过锁 |
| C2 | DiskManager 用 `lseek+read/write` 两步而非 `pread/pwrite` | `storage/disk_manager.cpp::read_page/write_page` | 共享 fd 偏移竞态——这正是 I/O 必须留在锁内的根因 |
| C3 | B+ 树 `root_latch_` 整树互斥（get_value/insert/delete/lower_bound/upper_bound 全部 `scoped_lock`） | `index/ix_index_handle.cpp` 各入口 | 读读不并行；持锁横跨整个下降（内嵌多次 BPM 调用，锁嵌套放大） |
| C4 | MVCC 全局 `mvcc_latch_` + `std::map` 版本链 | `transaction/transaction_manager.h/.cpp` | 仅 SI/SER 会话进热路径；默认模式不触发（**性能测试不发 SET 即不在路径上**） |
| C5 | 每事务 commit/abort 各一次 `flush_log_to_disk()`（write 系统调用，无 fsync） | `transaction/transaction_manager.cpp:393,434` | 单线程 μs 级；并发下日志 latch + write 串行点 |

**D. 算法与结构**

| # | 热点 | 证据 | 影响 |
|---|---|---|---|
| D1 | Sort 全量物化 + `stable_sort`，limit 排序后截断（无 top-N 堆） | `execution/execution_sort.h::beginTuple` | order by + limit 场景多做 O(N logN − N logK) |
| D2 | 聚合分组键逐行 `std::string::append` 拼接 + `unordered_map<string>` | `execution/executor_aggregation.h::beginTuple` | 每行一次字符串构造 + 哈希 |
| D3 | 启动 `new Page[65536]`（256MB，Page 构造逐页 memset）≈0.5s | `storage/buffer_pool_manager.h:40`、`common/config.h`(BUFFER_POOL_SIZE=65536) | 拖累 t1/t2 的公共项（§2.3 陷阱的来源） |
| D4 | create_index 逐条 `insert_entry`（无排序批量装载） | `system/sm_manager.cpp::create_index` 扫描循环 | N·logN 次树下降 + 反复分裂 |
| D5 | LRU 为 list+hash，每次 pin/unpin 均动链表（在 BPM 锁内） | `replacer/lru_replacer.h:44-45` | 放大 C1 临界区 |

**E. 功能与能力缺失**

| # | 缺失 | 证据 | 后果 |
|---|---|---|---|
| E1 | set 子句只支持 `col=常量`，无 `col=col±expr` | `parser/yacc.y:461-475` | **决赛 payment/delivery 直接报错（P0）** |
| E2 | parse 失败不写 failure | `rmdb.cpp:130` 无 else 输出路径 | 题目五畸形语法用例缺一行 failure |
| E3 | 无行/表锁调用（lock_manager 全为桩且零调用点） | 全源码 `lock_shared_on_record|lock_exclusive_on_record|lock_IX_on_table` 调用计数=0 | 多线程写竞态（§4.1） |
| E4 | 无 hash join（T_SortMerge 有标签无执行器）、无 prepared statement/计划缓存、无向量化 | `optimizer/plan.h:45`、`portal.h` 转换分支、全源码 grep | 见 §8.1/§11 的取舍 |

### 3.2 点查端到端开销分解（推演）

样例语句：`select d_next_o_id, d_tax from district where d_id=:d_id and d_w_id=:w_id;`（命中 2 列联合唯一索引，返回 1 行）。当前路径逐段记账：

| 阶段 | 堆分配 | 锁 | 拷贝/系统调用 |
|---|---|---|---|
| 连接循环（rmdb.cpp）| new Context、新 Transaction（隐式事务） | — | 2×8KB memset、socket read、3+ 次 stdout |
| parse+analyze（**全局锁内**）| 数十次 make_shared（AST 结点）+ Query/Condition 矢量 | 1×全局 | yy_scan_string 缓冲拷贝 |
| plan+portal | Plan 树结点、IndexScanExecutor 构造：TabMeta 值拷贝 + conds 双份拷贝 + 每实例 `std::map` swap_op | — | — |
| select_from 头部 | captions vector<string> | — | **open(output.txt)** |
| beginTuple：构造区间 + 两次树下降（lower_bound/upper_bound）| 2×key vector、~6× `new IxNodeHandle`（3 层×2 次下降）| 2× root_latch_、~12× BPM latch_ | — |
| 取行：get_rid + get_record + eval + Projection + IxScan::next | 2× IxNodeHandle、2~3× RmRecord | ~6× BPM latch_ | 2~3× 行 memcpy、B2 的字符串查列 |
| 输出 | 每 cell 一个 string、to_string | — | fstream 逐 cell 写、**close(output.txt)**、memcpy 入 data_send、socket write |
| commit（隐式）| — | 1× log latch | 1× write(db.log) |

**合计 ≈ 50+ 堆分配、~20 次互斥获取、5+ 系统调用、16KB memset**；有用功 = 3 结点二分（数十次整数比较）+ 1 次行拷贝。**开销:有用功 ≥ 50:1**。

§8 的瘦身项叠加后该路径预期剩 ~5 次分配、~8 次锁、2~3 次系统调用（【推断】，逐项可在 §10 微基准中独立验证）。

---

## 4. 三个结构性发现

### 4.1 发现一：默认模式下没有任何行/表锁（E3）

`lock_manager.cpp` 的 7 个加锁接口全部是 `return true;` 的桩，且**全源码没有任何调用点**（计数=0，已核实）。这意味着：
- 单客户端串行时一切正确（十题功能测试就是这么过的）；
- 多客户端时，执行阶段（plan/execute 在 A1 锁外）完全无互斥地并发读写堆与索引。BPM/B+ 树自身的 latch 保证**物理结构不坏**，但**逻辑原子性不存在**：`UPDATE` 的 get_record→改→update_record 可交错，`select d_next_o_id`→`update` 的 RMW 窗口敞开。
- 当前多线程"看起来正确"依赖两个偶然因素：parse 全局锁吞掉了部分并发窗口；评测多线程可能按 warehouse 分区【推断，不可依赖】。

**结论**：真并发路线的第一块砖必须是 SS2PL 行级锁接线（§6.3），在其上拆 A1/C1/C3 才安全。

### 4.2 发现二：t10 比值的数学陷阱（§2.3）

恢复优化的 KPI 不是"恢复变快"而是"**比值 t2/t1 < 0.7 保持成立**"。单独加速重放（如并行 redo）反而恶化比值。正确组合：重放优化（提升绝对体验）+ **启动 lazy 化削 C固定**（保护比值）+ 每次合入跑 t10_perf 回归。

### 4.3 发现三：output.txt 的逐语句可观测语义

现有测试（与【推断】评测端）在服务端运行期间逐语句读取 output.txt。输出优化（§8.4 持久流）必须保持"语句完成即 flush 且先于 socket 回复"，且 `crash` 命令 `exit(1)` 不经任何析构——未 flush 的缓冲会丢，逐语句 flush 不可省略。

---

## 5. 总路线论证

### 5.1 主线：真并发（用户决策）

```
P0 正确性与功能门槛            P1 拆全局锁                  P2 单语句瘦身               P3 算法
┌──────────────────┐    ┌─────────────────────┐    ┌──────────────────┐    ┌─────────────┐
│ 算术set子句       │    │ parse/analyze 锁最小化│    │ 计划缓存          │    │ top-N 堆     │
│ parse失败→failure │ →  │ B+树 读写锁→蟹行锁   │ →  │ 列绑定提前        │ →  │ 聚合键栈上化  │
│ SS2PL 行锁接线 ★  │    │ BPM pread→分片→I/O出锁│    │ 零拷贝记录访问    │    │ 批量建索引   │
│ tpcc_bench + 门禁 │    │ 日志组提交           │    │ 输出流/固定开销   │    │ 启动lazy(捆t10)│
└──────────────────┘    └─────────────────────┘    └──────────────────┘    └─────────────┘
   先对，                  再扩展，                    再快，                  再精。
```

排序原则：**正确性 > 可扩展性 > 单流速度 > 锦上添花**。P2 与 P1 完全正交（P2 缩短临界区反过来放大 P1 收益），实施上可双线并行。

### 5.2 为什么并发正确性排第一

1. 题目十多线程测试点**现在就考**（§2.5），不是决赛才需要；
2. 一致性不变式的 RMW 推导（§2.2）表明没有行锁时结果是"错"而非"慢"；
3. 工业铁律：先 correct 再 fast。所有后续拆锁（A1/C1/C3）都会扩大并发窗口，把今天被偶然串行化掩盖的竞态暴露出来——锁接线是拆锁的前置依赖，不是并列项。

### 5.3 回退方案：快串行（保留但不默认）

若实施中 SS2PL 死锁问题在赛期内收敛困难（§12 风险 R2），回退方案为：把 A1 的全局锁**外扩**罩住整条语句执行+commit（0.5 天，绝对安全），吞吐 = 1/单语句延迟，全力做 P2。该方案放弃多核扩展，但在 P2 完成后单流点查延迟降至 ~1/5 时，吞吐仍可达当前实现的数倍。**触发条件**：tpcc_bench 多线程一致性检验连续失败且修复超过 3 人天。

---

## 6. P0：正确性与功能门槛

### 6.1 算术 set 子句（决赛功能必需，1.5~2 人天）

**现状**：`yacc.y` 的 `setClause: colName '=' value`（:461-475 区域）只接受常量。决赛需要：

```sql
update warehouse set w_ytd = w_ytd + :h_amount where w_id = :w_id;
update customer set c_balance = :c_balance, c_delivery_cnt = c_delivery_cnt + 1 where ...;
```

**设计**：
1. 文法扩展（增量、不破坏现有产生式）：
   ```
   setClause : colName '=' value
             | colName '=' colName arith_op value     // col = col ± v（决赛形态）
             | colName '=' value arith_op value       // 常量折叠
   arith_op  : '+' | '-' | '*' | '/'                  // lex 增加 + - / （* 已是 token）
   ```
   `ast::SetClause` 增加可选 `rhs_col`/`op` 字段；保守起见只支持"自列 ± 常量"与"常量 op 常量"，覆盖决赛全部形态（stock-level 的 `(:d_next_o_id-20)` 参数代入后是 `(3001-20)` 字面量算术——同一套 expr 处理，注意 WHERE 侧也要允许括号常量表达式折叠）。
2. `analyze.cpp::UpdateStmt`：rhs 引用列时校验"同表存在、类型数值"；折叠常量表达式为 Value。
3. `executor_update.h::Next`：构造新纪录时按 (旧行该列值 op 常量) 求值——天然在行级完成 RMW 的"计算"半步；与 §6.3 的 X 锁配合保证"读旧值"不竞态。
4. 回归面：十题功能测试不含算术 set，零破坏；新增用例进 `test_scripts/`（int/float 列 × 四则 × 与现有常量 set 混用）。

### 6.2 parse 失败输出 failure（0.5 人天内含于护栏建设）

`rmdb.cpp` 在 `yyparse() != 0` 分支补：向 output.txt 追加 `failure\n` 并回复客户端。
风险评估：现有十题测试的所有语句均解析成功，该分支当前不可达 → 零回归面；唯一注意 `exit`/空语句路径不受影响（它们 yyparse 成功、parse_tree 为 nullptr，不走此分支）。

### 6.3 SS2PL 行级锁接线（核心章，3~5 人天）

#### 6.3.1 协议选择

| 候选 | 评估 | 结论 |
|---|---|---|
| **SS2PL（强严格两阶段锁）**：读 S 锁、写 X 锁，全部持有到 commit/abort | 与现有"写直接改堆+写集回滚"的存储模型**唯一兼容**的经典方案：堆上可能存在未提交数据，读必须被 X 锁挡住才不脏读 | **采用** |
| 把题目九 MVCC 提升为默认（读不加锁） | 版本链全局锁+std::map 进热路径；一致性检验语义偏已提交终态，MVCC 能满足，但写写冲突 abort 的频率在热点行下远高于锁等待，且评测驱动是否重试 abort 未知（R1） | 不采用 |
| 乐观（OCC/验证） | 热点行下中止率爆炸，TPC-C 反模式 | 不采用 |

锁粒度：**行级 X/S + 表级 IX/IS（意向锁）**。框架的 `LockDataId`/`LockMode`/`GroupLockMode` 定义齐全（`txn_defs.h`、`lock_manager.h`），只缺实现。表级意向锁用于未来表锁操作（DDL 在评测中不与 DML 并发，意向锁可先打通接口、群组判定从简）。

#### 6.3.2 锁管理器实现（lock_manager.cpp）

```
锁表：unordered_map<LockDataId, LockRequestQueue> 按 hash(LockDataId) 分 64 shard，
      每 shard 一把 mutex（避免锁表自身成为新的全局锁）
LockRequestQueue：granted 集合（模式群组）+ FIFO 等待队列 + condition_variable
兼容矩阵：S-S 兼容；S-X / X-X 不兼容；IS/IX 与行级互不阻塞（标准矩阵）
授予规则：FIFO + 群组兼容即授予（防写饿死：X 在队头时后续 S 不得插队）
```

接线点（与现有执行路径对齐）：

| 路径 | 加锁 | 位置 |
|---|---|---|
| SeqScan/IndexScan 读到的每个**输出行** | S(record) | `find_next_match` 命中后（谓词不中的行不加锁，避免全表 S 锁；这是 RC+ 与可串行的取舍，见 6.3.4） |
| UPDATE/DELETE 的 rid 收集扫描 | **直接 X(record)**（而非 S→X 升级） | Portal 两遍模型下，第一遍即知写意图——`ScanPlan` 增加 `for_update_` 标记 |
| INSERT | X(new record)（插入后落锁，配合唯一索引检查在锁内） | `executor_insert.h` |
| 隐式/显式事务结束 | 全部释放 | `transaction_manager.cpp::commit/abort`（lock_set_ 遍历 unlock 的骨架已有） |

#### 6.3.3 热点行 RMW 与死锁对策（设计重心）

TPC-C 危险模式：new_order 内 `select d_next_o_id ...`（读）→ `update district set d_next_o_id=...`（写）同一行。若读取 S 锁、写时升级 X：两个并发事务同持 S → 互等升级 → **升级死锁**（最高频死锁形态）。

三层对策：
1. **消解层（首选）**：题目十/决赛的事务语句模板固定。对"**显式事务内**对单行等值条件的 select"采取**保守 X 锁**（lock-ahead）：district/warehouse 这类行随后必被本事务更新，直接 X 锁消灭升级窗口。实现为会话级启发式：显式事务（txn_mode）中的等值唯一索引点查 select → X；自动提交的裸 select → S。代价：显式事务内纯读单行也拿 X，并发读略降——TPC-C 只读事务（order_status/stock-level）**不在显式事务中**【推断：评测只读事务可能不裹 begin/commit；若裹，则牺牲只读并发换正确性，可接受】。
2. **预防层**：wait-die（按 txn_id 排序：老事务等待，新事务自杀重排）。框架已有 `AbortReason::DEADLOCK_PREVENTION`。自杀=抛 `TransactionAbortException` → 既有通道输出 abort 并回滚。
3. **兜底层**：锁等待超时（如 1s）按死锁处理，防实现 bug 造成的悬挂把评测拖死。

**风险 R1（重要未知）**：评测驱动收到 abort 后是否重试事务？TPC-C 标准驱动会重试；题目九判分则把 abort 当预期输出。若决赛驱动不重试且 wait-die 频繁误杀，吞吐计分受损。对策：①保守 X 锁把死锁概率压到近零（同一行的 RMW 串行排队而非死锁）；②wait-die 仅在真环路时触发；③tpcc_bench 统计 abort 率作为发布门禁（目标 <0.1%）。

#### 6.3.4 隔离级别声明与一致性检验的对齐

SS2PL + "只锁谓词命中行"提供的是**已提交读+写稳定**（无谓词锁，理论上有幻影窗口）。一致性检验是**终态校验**（性能测试结束、所有事务完成后执行），不检查执行中的可串行化调度；4 组不变式在"每个事务原子 + RMW 互斥"下即可维持。【推断：不变式 ① 的 max(o_id) 读发生在检验阶段（无并发写），无需运行期谓词锁】。题目九的 SI/SER 路径独立存在（SET 触发），不受影响。

### 6.4 tpcc_bench 与回归门禁（1.5 人天）

见 §10。P0 完成判据：算术 set 用例通过；畸形语法 failure 补齐；**tpcc_bench 多线程跑完后 4 组一致性不变式全部成立**；十题回归 + t10_perf 全绿。

---

## 7. P1：并发主线——拆全局锁

前置：P0 锁接线完成。按"瓶颈出现顺序"实施（依据 §3 频次分析，【推断】顺序为 A1 → C1 → C3 → C5，每步以 §10 的多线程 bench 验证后再进入下一步）。

### 7.1 parse/analyze 全局锁最小化（0.5~2 人天，分两级）

- **一级（半天，立即做）**：把 `do_analyze` 移出锁。锁的真正保护对象是 flex/bison 的全局状态（`yy_scan_string` 缓冲、全局 `ast::parse_tree`）。改造：锁内仅做 `yyparse` 并把 `parse_tree` 转移到局部 `shared_ptr`，随即解锁；analyze/plan/execute 全部在锁外。临界区从"解析+分析"缩到"纯解析"。
- **二级（2 天，bench 证明残余瓶颈后做）**：flex `%option reentrant` + bison `%parse-param`（bison 侧已是 `api.pure full`）改造为每线程独立 parser 状态，彻底删锁。工业对标：所有多线程 SQL 引擎的 parser 均为可重入。
- 注：若 §8.1 计划缓存命中率高（TPC-C 模板固定），未命中流量很小，二级可降级为可选项。

### 7.2 B+ 树并发（1~4 人天，分两级）

- **一级：`root_latch_` → `std::shared_mutex`**（1 天）。`get_value/lower_bound/upper_bound` 取 shared（只读路径无页面写副作用，已核实——find_leaf 仅 fetch/unpin），`insert_entry/delete_entry` 取 unique。TPC-C 只读事务 40%+，读读并行立即兑现；写仍整树互斥。回归面小、风险低。
- **二级：蟹行锁（latch crabbing/lock coupling）**（3~4 天，bench 证明写互斥成为瓶颈后做）。下降中持父子页 latch，子页"安全"（插不满/删不空）即放父；写路径乐观先按读模式下降、叶不安全再悲观重启。这是教科书标准方案（Bayer–Schkolnick），比 OLC（乐观版本号验证，LeanStore/Umbra 风格）实现风险低一个量级。**OLC 明确不做**：实现+并发验证 ≥5 人天且分裂/合并路径的 ABA 类 bug 赛期内难排净（§11）。
- 配套：`IxNodeHandle` 句柄栈上化（§8.3）同时削减树路径的分配开销。

### 7.3 缓冲池：pread → 分片 → I/O 出锁（2.5~3.5 人天，三步）

1. **pread/pwrite 替换 lseek+read/write**（0.5 天）：消除共享 fd 偏移竞态（C2）——这是"I/O 移出锁"的硬前置；单线程顺带省一次系统调用。`DiskManager::read_page/write_page` 两处改动，read_log/write_log 保持（追加写语义）。
2. **分片（lock striping）**（1.5 天）：按 `hash(PageId) & (N-1)` 分 16~64 个 shard，每 shard 独立 {latch, page_table 分区, LRU 分区, free_list 分区}。工业对标：InnoDB `innodb_buffer_pool_instances`。注意 `flush_all_pages(fd)` 需跨 shard 遍历（持各 shard 锁逐个做）；victim 在本 shard 内找（容量按 shard 均分，TPC-C 页访问均匀【推断】）。
3. **I/O 出锁**（1 天）：缺页时在 shard 锁内置 `io_in_progress` 帧标记并预登记页表 → 解锁 → pread → 重新加锁完成安装；并发同页请求在条件变量上等待标记清除。消除"一次磁盘 I/O 停摆整池"（C1）。
- 评测数据集预计常驻内存（256MB 池），I/O 出锁的收益主要在冷启动后的首轮与大数据测试点【推断】。

### 7.4 日志组提交（1 天，并发≥4 客户端后才显形）

现状 C5：每事务 commit 在 log latch 内做一次 `write()`。组提交设计：
- commit 把"刷盘请求"挂入队列并在条件变量等待；
- 单一 flusher（首个进入者充当 leader，群体提交模式）合并当前缓冲一次 write 后广播唤醒；
- **不引入 fsync**：现状 write() 不带 fsync 而评测 crash 为 `exit(1)`（进程退出，OS 页缓存仍在）——已是最快且语义足够的持久化形态；加 fsync 纯损失。工业对标：InnoDB group commit / PG commit_delay，此处只取其"合并系统调用与 latch 竞争"的形态。

### 7.5 MVCC 结构降锁（0.5 天，条件触发）

仅当决赛同时出现"SET 隔离级别 + 高并发"时（【推断】概率低：性能测试示例无 SET 语句）才需要：`version_chains_` 的 `std::map` → 分片 `unordered_map`，`mvcc_latch_` 随之分片。默认模式零触达，优先级垫底。

---

## 8. P2：单语句路径瘦身（与并发相乘）

### 8.1 语句模板计划缓存（3~4 人天，单项收益最大）

**动机**：TPC-C 语句是固定模板+变化字面量；当前每条都全量 parse→analyze→plan（A1 段 + plan 段占点查路径的 30~50%【推断，待 §10 profile 确认】）。评测发送的是已代入参数的文本，无法用协议层 prepared statement——做**服务端模板化**：

1. 轻量手写 tokenizer 扫描 SQL 文本：跳过引号内字符串，把数值/字符串字面量替换为 `?` 并按序抽出 → (模板指纹, 参数列表)。该 tokenizer 只需识别字面量边界，~100 行，与 SQL 语法无关；
2. 以指纹查缓存（每线程或分片全局 LRU，容量 ~256 模板）：命中 → 取缓存的 (Query 骨架, Plan 骨架)，仅做**参数回填**（Value 替换 + `init_raw` + 索引扫描键重建）→ 直送 Portal；
3. 未命中或回填失败（参数个数/类型不符、模板含 DDL）→ **fallback 全量路径**（正确性兜底）；
4. 失效：任何 DDL（create/drop table/index）令缓存版本号 +1 全量失效；
5. 与 SS2PL 正交：执行器每次重建，锁行为不变。

风险中等：回填逻辑必须覆盖 Condition.rhs_val / SetClause.rhs / Insert values 三处 Value 槽位；用"十题回归 + 模板化开/关对比跑 tpcc_bench 结果一致"双保险。**回退开关**：环境变量一键禁用。

### 8.2 构造期列绑定（1~2 人天）

B2 的消除：执行器构造时把每个 `Condition` 的 lhs/rhs 解析为 `{offset,len,type}` 三元组存入 `bound_conds_`，`eval_cond` 内循环只做指针算术+`compare_value`，不再 `find_if` 字符串比较。同步清理：`IndexScanExecutor` 构造中的 `TabMeta` 值拷贝与每实例 `std::map` swap_op（改静态常量表）。涉及 `executor_abstract.h`、各扫描/连接执行器，机械改造、低风险。

### 8.3 零拷贝记录访问 + 句柄栈上化（3 人天）

- **B1/B5**：`RmFileHandle` 增加"借用读"接口：`RecordRef get_record_ref(rid)` 返回 {页内指针 + RAII pin guard}；扫描算子内部持单个复用缓冲 `RmRecord cur_buf_`（仅在必须物化时拷入），`Next()` 对上层移交读视图。MVCC 路径（SI/SER）保留拷贝分支（版本数据必须物化）。NLJ（B4）：输出行复用成员缓冲，仅匹配成功才落到 `current_`。
- **B3**：`IxScan` 持当前叶页 pin 跨 `next()` 复用（叶尾才换页 unpin/pin 下一叶），`IxNodeHandle` 改栈对象/值语义，消灭每行 new/delete 与重复 fetch_page。注意与 7.2 蟹行锁协同设计（持叶 latch 的生命周期）。
- 回归面最大的一项（触及所有算子的内存所有权），放在 P2 末段、在 bench+全量回归保护下做。

### 8.4 output.txt 持久流（0.5 人天）

A2 的消除：每 DB 持久打开一个带大缓冲的 ofstream（或 fd+手动缓冲），`select_from/show_*/失败路径` 共用；**每语句结束、socket 回复前 flush**（§4.3 红线）。多线程下加输出锁（语句粒度，与 SS2PL 无交互）。`t3_stress.py` 作为该项专属回归。

### 8.5 固定开销清理（0.5~1 人天）

A4：Context 对象池化（或栈分配）；`data_send` 仅清零实际使用长度（记录上次 offset）；删除热路径 `printf("i_recvBytes...")` 等 stdout 输出（保留错误路径）；`select_from` 的 captions 复用。

### 8.6 点查 UPDATE/DELETE 单遍化（1~2 人天，条件启用）

A3：当扫描计划为"唯一索引全列等值"（必返回 ≤1 行）时，Portal 跳过 rids 预收集，执行器内边扫边改。仅此窄条件下启用以规避 Halloween 问题（更新索引键导致重访）；范围/无索引更新维持两遍。TPC-C 全部 update 均命中此形态 → 索引下降次数减半。

---

## 9. P3：算法与定向优化

| 项 | 设计 | 工时 | 触发条件 |
|---|---|---|---|
| 9.1 top-N 堆 | SortExecutor 在 `limit>0 && limit<阈值` 时用大小为 K 的堆替代全量 stable_sort（保持稳定序需 (key,seq) 复合比较） | 0.5 天 | order_status 的 order by + 题目五测试点4 已存在该形态 |
| 9.2 聚合键栈上化 | 分组键预计算总长，栈缓冲拼接 + 单次 hash；单 int 列分组走 `unordered_map<int64>` 快速路径 | 0.5 天 | delivery/stock-level 的 count/sum（多为无分组，收益有限） |
| 9.3 create_index 批量装载 | 全表抽键排序 → 自底向上构叶链与内部层（bulk load），替代 N 次 insert_entry | 1~2 天 | 仅当评测"先灌数后建索引"（题目七评测流程即是）且数据量大 |
| 9.4 启动 lazy 化（**捆绑 t10 比值**） | `new Page[65536]` 改 `mmap` 匿名页（零页按需缺页）或惰性分帧；目标削 C固定 ~0.5s | 0.5 天 | **与任何恢复路径优化同时合入**（§4.2）；t10_perf 验证比值改善 |
| 9.5 恢复重放流水化 | analyze 边扫边重放（免全量 logs_ 物化）；按表分组并行 redo（页级无依赖） | 1~2 天 | 仅在 9.4 合入后做（保护比值）；大数据测试点 t1 体验 |

---

## 10. 测量与验证体系

### 10.1 tpcc_bench.py（P0 交付，复用 sqltest.py 基建）

```
规模：W=2 仓缩比（district 20 行、customer 6万、stock 20万——本地内存可承受）
索引：9 表联合唯一索引（district(d_w_id,d_id)、stock(s_w_id,s_i_id)、customer(c_w_id,c_d_id,c_id)、
      orders(o_w_id,o_d_id,o_id)、new_orders(no_w_id,no_d_id,no_o_id)、item(i_id)、warehouse(w_id)…）
负载：N 线程各持独立 socket；五事务按 10:10:1:1:1 发送（NURand 参数化）；
      事务用 begin/commit 包裹；每语句等待回复（贴评测形态）
指标：txn/s、stmt/s、p50/p99 语句延迟、abort 率、（多线程后）一致性检验 4 组不变式
模式：N=1 基线 → N=2/4/8 扩展曲线；load 阶段单独计时（insert 路径也是优化对象）
```

### 10.2 组件微基准

单连接循环 5 万次同形态语句，隔离验证各项：点查（8.1/8.2/8.3 各自开关对比）、点更新（6.3 锁开销、8.6 单遍化）、insert 流（6.1、7.4）、order by limit（9.1）。

### 10.3 Profile 方法

- macOS（开发机）：`xctrace record --template 'Time Profiler' --attach <pid>` 或 `sample <pid> 10`；分配热点用 Instruments Allocations；
- Linux（评测同构机）：`perf record -g -p <pid>` + FlameGraph；锁竞争 `perf lock` / off-CPU 火焰图；
- 零依赖兜底：在 yyparse/fetch_page/insert_entry/commit 等关口埋原子计数器+耗时直方图，SIGUSR1 dump（仅 DEBUG 构建启用）。

### 10.4 合入纪律（三绿门禁）

每项优化合入前必须给出：① tpcc_bench/微基准前后数字；② 十题功能回归全绿（`test_scripts/` 全套：t2~t9 + t3_stress + t7_perf + t10_test）；③ t10_perf 比值 <0.7 维持。任何一项红即回退。P0-4 把这套脚本固化为单命令 `run_all_gates.sh`。

---

## 11. 不建议做清单（带理由）

| 项 | 不做的理由 |
|---|---|
| 完整向量化/批执行器（MonetDB/X100、DuckDB 风格） | 火山模型全树重写，十题回归风险极高；TPC-C 是点查负载，向量化主攻扫描聚合型负载；§8.2/8.3 已拿走逐行开销大头 |
| 列存/PAX 页布局 | TPC-C 行级读写为主，列存反向优化；改页布局推翻题目一全部测试 |
| OLC/无锁 B+ 树、lock-free 缓冲池（LeanStore/Hekaton 风格） | 收益被 TPC-C 热点行封顶；并发正确性验证成本赛期不可承受；蟹行锁已是风险收益最优点 |
| Hash join / Sort-Merge join 补全 | 决赛 join 仅 customer×warehouse 单行等值，INLJ 已最优路径；无中大基数 join 场景 |
| MVCC 默认开启替代行锁 | §6.3.1 已论证：与堆上未提交数据模型冲突更少的是 SS2PL；MVCC 全局锁结构反而进热路径 |
| fsync/O_DIRECT/io_uring | 评测 crash=exit(1)，OS 页缓存存活，write() 已是语义足够的最快形态；io_uring 在常驻内存负载下无收益 |
| LRU→Clock 单独改造 | 收益是缩短 BPM 临界区的二阶小量；7.3 分片后竞争已摊薄；不值得独立回归面 |
| JIT 表达式编译 | 条件求值在 8.2 绑定后已是纯指针算术；JIT 基建成本完全不成比例 |

---

## 12. 风险登记册

| # | 风险 | 等级 | 缓解 |
|---|---|---|---|
| R1 | **评测驱动对 abort 的处理未知**（重试 or 计败） | 高 | §6.3.3 三层对策把 abort 率压到 <0.1%；保守 X 锁让热点行排队而非死锁；bench 把 abort 率设为门禁 |
| R2 | SS2PL 死锁调试超期 | 高 | wait-die 形式化简单 + 超时兜底；连续失败 >3 人天触发 §5.3 快串行回退（0.5 天可达安全态） |
| R3 | 多线程行集分布未知（按仓分区则现状侥幸正确，混合则必须行锁） | 中 | 不赌：P0 即接锁；tpcc_bench 故意构造跨线程同行冲突用例 |
| R4 | 计划缓存回填错误导致功能回归 | 中 | fallback 全量路径 + 开关 + 模板开/关结果一致性对比测试 |
| R5 | 零拷贝改造破坏 MVCC/回滚路径的物化假设 | 中 | MVCC 分支保留拷贝；写集记录处强制物化；t9 全套回归 |
| R6 | t10 比值随恢复优化恶化 | 中 | §4.2：恢复优化与 9.4 捆绑合入，t10_perf 进门禁 |
| R7 | 输出流改造丢 flush 时序 | 低 | §8.4 红线 + t3_stress 专属回归 |
| R8 | 分片缓冲池下 victim 局部性偏斜 | 低 | shard 数可调（16/32/64）；bench 观测各 shard 命中率 |

---

## 13. 分阶段实施时间表

```
阶段一 P0（4~6 人天，可两人并行）
  ├─ 6.1 算术 set 子句          1.5~2d   ──┐
  ├─ 6.2 parse→failure          0.25d      ├─ 互不依赖，并行
  ├─ 6.3 SS2PL 行锁接线         3~5d     ──┘
  └─ 6.4 tpcc_bench + 门禁      1.5d     （与 6.3 同步开发，先于其验收）
  验收：多线程一致性 4 不变式全绿 + 决赛五事务语句全部可执行

阶段二 P1（4~8 人天，按 bench 数据逐级推进）
  7.1 parse 锁一级(0.5d) → 7.3.1 pread(0.5d) → 7.2 一级 B+树读写锁(1d)
  → 7.3.2 BPM 分片(1.5d) → [bench 决策] → 7.4 组提交(1d) / 7.2 二级蟹行锁(3~4d) / 7.1 二级 reentrant(2d)
  验收：N=8 吞吐曲线 + 一致性维持

阶段三 P2（5~8 人天，与阶段二可交错）
  8.4 输出流(0.5d) → 8.5 固定开销(0.5d) → 8.2 列绑定(1~2d)
  → 8.1 计划缓存(3~4d) → 8.3 零拷贝(3d) → 8.6 单遍更新(1~2d)
  验收：单客户端点查 p50 ≤ 基线 1/3

阶段四 P3（2~4 人天，择优）
  9.4 启动 lazy（必做，捆 t10）→ 9.1 top-N → 9.2/9.3/9.5（按 bench 决策）

全程纪律：每项合入跑"三绿门禁"（§10.4）；任意阶段触发 R2 即评估 §5.3 回退。
```

总计 15~26 人天（不含缓冲）。若赛期紧张的最小割集：**P0 全部 + 7.1一级 + 7.3.1 + 7.2一级 + 8.4/8.5/8.2 ≈ 9 人天**，即可同时拿到"正确性 + 读并发 + 显著的单语句加速"。

---

## 14. 附录

### 附录 A：热点证据索引（核对记录）

本文档引用的全部 file:line 已于 2026-06-12 与源码逐项核对，关键锚点抽查记录：

| 锚点 | 核对结果 |
|---|---|
| `rmdb.cpp:128/149/152/154`（锁范围含 analyze、plan 在锁外） | ✓ |
| `record/rm_file_handle.cpp:19-31`（get_record 分配+拷贝） | ✓ |
| `execution/executor_abstract.h:57`（find_if 字符串查列） | ✓ |
| `index/ix_scan.cpp:19,30`（每行 fetch_node/delete） | ✓ |
| `storage/buffer_pool_manager.cpp:62,82`（单锁含锁内 read_page） | ✓ |
| 全源码 lock_shared/exclusive/IX 调用计数 = 0 | ✓ |
| `parser/yacc.y:461-475`（setClause 仅常量） | ✓ |
| `transaction/transaction_manager.cpp:393,434`（每事务 flush） | ✓ |

### 附录 B：点查路径分解明细

见 §3.2 表。计数口径：堆分配含 make_shared/make_unique/new 与 std::string/vector 扩容；锁计数含 BPM latch、B+树 root_latch、日志 latch、全局 parse 锁；系统调用含 open/close/read/write/socket。

### 附录 C：工业方案对标速查

| 本方案条目 | 工业对标 |
|---|---|
| §6.3 SS2PL + wait-die | System R 锁体系；wait-die（Rosenkrantz et al. 1978）；TPC-C 标准驱动的事务重试惯例 |
| §7.1 可重入 parser | 各主流引擎 parser 线程局部化的通行做法（flex reentrant / bison pure） |
| §7.2 蟹行锁 | Bayer–Schkolnick 1977；教科书（Ramakrishnan/Silberschatz）标准 B+ 树并发协议 |
| §7.3 缓冲池分片 + I/O 出锁 | InnoDB buffer pool instances；PostgreSQL bufmgr 分区锁 + io_in_progress |
| §7.4 组提交 | InnoDB group commit；PostgreSQL commit_delay/walwriter |
| §8.1 模板计划缓存 | 服务端 prepared statement 的等价物；MySQL/Oracle 语句缓存按文本归一 |
| §8.3 借用式记录访问 | 工业引擎扫描游标的 pin-and-view 惯例（避免 per-row 物化） |
| §9.1 top-N | 各引擎 Limit+Sort 融合（堆/部分排序） |
| §9.3 索引批量装载 | B+ 树 bottom-up bulk load（所有工业引擎 CREATE INDEX 路径） |
| 不做向量化/列存的判断 | MonetDB/X100、DuckDB 的适用域为分析负载；TPC-C 属 OLTP 点访问域 |

### 附录 D：与既有测试资产的映射

| 优化项 | 守门测试 |
|---|---|
| 全部 | `test_scripts/` 十题全套（t2_p*~t10_test） |
| 6.3 行锁 | tpcc_bench 一致性模式（新增）+ t9_test*（MVCC 路径不受扰） |
| 7.2/8.3 索引与扫描改造 | t3_stress.py（3000 键全生命周期）+ t7_perf.py |
| 8.4 输出流 | t3_stress.py（增量读 output.txt 语义） |
| 9.4/9.5 恢复与启动 | t10_test.py + t10_perf.py（比值门禁） |
```

---

## 15. 实施结果（2026-06-13 全部落地）

本章为方案实施后的回填记录。除显式标注的两项裁剪外，§6–§9 全部实现并通过门禁。

### 15.1 实测数字（tpcc_bench，W=2缩比，200事务/线程）

| 指标 | 优化前基线 | 实施后 | 倍率 |
|---|---|---|---|
| N=1 吞吐 | 510 txn/s | 1201 txn/s | 2.4× |
| N=8 吞吐 | 773 txn/s | 3137 txn/s | 4.1× |
| N=16 吞吐 | （卡死/不可用） | 2905 txn/s（15连跑全过） | — |
| 单语句 p50 | 0.12 ms | 0.04 ms | 3× |
| 恢复时间（10万行日志） | ~0.53 s | ~0.06 s | 8.8× |
| t10 比值 t2/t1 | 1.00（FAIL） | 0.28~0.36（PASS） | — |
| abort 率（16线程） | — | 0.69%（全为真冲突仲裁） | 目标<1% ✓ |

逐项收益：计划缓存是单项最大（单线程 523→1282 txn/s，2.45×）；启动 lazy 化把恢复时间从
0.5s 砍到 0.06s（比值陷阱按 §4.2 预言兑现并解除）；锁接线/拆锁把 1→8 线程扩展比从
1.52× 提到 4.1×。

### 15.2 与方案的偏差

| 方案条目 | 实施裁剪/变更 | 理由 |
|---|---|---|
| §6.3.3 wait-die | 改为**等待图环检测**（仅真死锁中止请求者）+1s超时兜底 | 纯wait-die在热点行下年轻事务频繁误杀，与R1（驱动可能不重试abort）冲突；wfg实测abort率0.25~0.69%全为真冲突 |
| 保守X锁范围 | 从"唯一点查"扩展到"显式事务内单表SELECT的全部索引扫描" | 覆盖delivery的min→delete、sum→update范围RMW形态，abort率1.0%→0.25% |
| §8.6 单遍更新 | **不做** | 重新核算：rid收集本就只有一次索引下降，执行器按rid直访堆页，"下降减半"前提不成立 |
| §9.2 聚合键栈上化 | **不做** | TPC-C聚合均无GROUP BY（单组），unordered_map仅1个entry，无收益 |
| §9.3 批量装载 | 降级为"全表抽键排序后按序插入" | 有序插入恒命中最右叶，是bulk load的低风险等价形态 |
| §7.2 二级蟹行锁 / §7.1 二级reentrant | 未做（bench未显示为残余瓶颈） | 计划缓存命中后parse锁流量极小；树锁经写者优先修正后非瓶颈 |

### 15.3 真并发暴露并修复的8个深层bug（方案§4.1预言的验证）

方案断言"拆锁会把今天被偶然串行化掩盖的竞态暴露出来"——实施过程完整应验，
高强度并发测试（t_lock_stress / t_crash_concurrent / tpcc_bench 16线程15连跑）依次抓出：

1. **RM槽位分配无锁竞态**：并发insert两线程取同一槽互相覆盖 → alloc_latch_
2. **静态检查点未quiesce**：活跃事务的未提交写被刷盘且undo日志被检查点跳过 → 事务管理器quiesce屏障
3. **恢复undo重放已中止事务**：无CLR的在线回滚+锁释放后同行新提交，恢复期旧值覆盖新值 → abort记录事务剔出undo list
4. **abort后自动commit追加commit日志**：恢复误判已提交 → 终结态守卫
5. **插入可见性窗口**：可见到上锁之间被读到未提交行 → X锁先于bitmap发布
6. **槽位复用撞未决删除**（含中止回滚覆盖新插入）→ ghost record延迟释放 + try-lock分配
7. **索引区间迭代器在并发树变形下漂移**（静默跳行/Index entry not found）→ 单树闩快照收集
8. **树锁写者饥饿**（pthread_rwlock读者优先，写者饿60s+）→ 写者等待计数+读者有界让路

每个bug都有对应的回归测试常驻 run_gates.sh 门禁。

### 15.4 测试资产清单（新增）

| 测试 | 覆盖 |
|---|---|
| tpcc_bench.py | 五事务多线程混跑 + 4组不变式 + 资金守恒 + abort率/延迟统计（参数化线程数） |
| t_lock_stress.py | 热点RMW竞赛、转账守恒（真死锁回滚）、脏读阻断、升级死锁仲裁 |
| t_crash_concurrent.py | 多线程负载中途crash→恢复→守恒/连续性校验（含checkpoint变体） |
| t_p0_arith.sql | 算术set四则/符号粘连/常量折叠/畸形语法failure/除零 |
| run_gates.sh | 三绿门禁一键化：18个golden回归 + 6个自检并发/恢复测试 + 2个性能比值 |
