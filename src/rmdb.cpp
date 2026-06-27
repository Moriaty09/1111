/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include <netinet/in.h>
#include <readline/history.h>
#include <readline/readline.h>
#include <setjmp.h>
#include <signal.h>
#include <unistd.h>
#include <atomic>

#include "errors.h"
#include "optimizer/optimizer.h"
#include "recovery/log_recovery.h"
#include "optimizer/plan.h"
#include "optimizer/planner.h"
#include "portal.h"
#include "analyze/analyze.h"
#include "common/output_file.h"
#include "common/plan_cache.h"

#define SOCK_PORT 8765
#define MAX_CONN_LIMIT 8

static bool should_exit = false;

// 构建全局所需的管理器对象
auto disk_manager = std::make_unique<DiskManager>();
auto buffer_pool_manager = std::make_unique<BufferPoolManager>(BUFFER_POOL_SIZE, disk_manager.get());
auto rm_manager = std::make_unique<RmManager>(disk_manager.get(), buffer_pool_manager.get());
auto ix_manager = std::make_unique<IxManager>(disk_manager.get(), buffer_pool_manager.get());
auto sm_manager = std::make_unique<SmManager>(disk_manager.get(), buffer_pool_manager.get(), rm_manager.get(), ix_manager.get());
auto lock_manager = std::make_unique<LockManager>();
auto txn_manager = std::make_unique<TransactionManager>(lock_manager.get(), sm_manager.get());
auto planner = std::make_unique<Planner>(sm_manager.get());
auto optimizer = std::make_unique<Optimizer>(sm_manager.get(), planner.get());
auto ql_manager = std::make_unique<QlManager>(sm_manager.get(), txn_manager.get(), nullptr);
auto log_manager = std::make_unique<LogManager>(disk_manager.get());
auto recovery = std::make_unique<RecoveryManager>(disk_manager.get(), buffer_pool_manager.get(), sm_manager.get());
auto portal = std::make_unique<Portal>(sm_manager.get());
auto analyze = std::make_unique<Analyze>(sm_manager.get());
pthread_mutex_t *buffer_mutex;
pthread_mutex_t *sockfd_mutex;

static jmp_buf jmpbuf;
void sigint_handler(int signo) {
    should_exit = true;
    log_manager->flush_log_to_disk();
    std::cout << "The Server receive Crtl+C, will been closed\n";
    longjmp(jmpbuf, 1);
}

// 判断当前正在执行的是显式事务还是单条SQL语句的事务，并更新事务ID
// session_isolation为当前会话配置的隔离级别，新建事务时生效
void SetTransaction(txn_id_t *txn_id, Context *context, IsolationLevel session_isolation) {
    context->txn_ = txn_manager->get_transaction(*txn_id);
    if(context->txn_ == nullptr || context->txn_->get_state() == TransactionState::COMMITTED ||
        context->txn_->get_state() == TransactionState::ABORTED) {
        context->txn_ = txn_manager->begin(nullptr, context->log_mgr_);
        context->txn_->set_isolation_level(session_isolation);
        *txn_id = context->txn_->get_transaction_id();
        context->txn_->set_txn_mode(false);
    }
}

void *client_handler(void *sock_fd) {
    int fd = *((int *)sock_fd);
    pthread_mutex_unlock(sockfd_mutex);

    int i_recvBytes;
    // 接收客户端发送的请求
    char data_recv[BUFFER_LENGTH];
    // 需要返回给客户端的结果
    char *data_send = new char[BUFFER_LENGTH];
    // 需要返回给客户端的结果的长度
    int offset = 0;
    // 记录客户端当前正在执行的事务ID
    txn_id_t txn_id = INVALID_TXN_ID;
    // 当前会话配置的隔离级别（SET TRANSACTION ISOLATION LEVEL语句设置，作用于后续新事务）
    IsolationLevel session_isolation = IsolationLevel::READ_COMMITTED;

    std::string output = "establish client connection, sockfd: " + std::to_string(fd) + "\n";
    std::cout << output;

    // 连接私有的语句模板计划缓存（命中时跳过yyparse全局锁+analyze+plan）
    PlanCache plan_cache;
    // 上一条回复占用的data_send长度（含结尾nul），下一条语句只清这一段，免每语句8KB memset
    int last_reply_len = BUFFER_LENGTH;
    while (true) {
        i_recvBytes = read(fd, data_recv, BUFFER_LENGTH - 1);

        if (i_recvBytes == 0) {
            std::cout << "Maybe the client has closed" << std::endl;
            break;
        }
        if (i_recvBytes == -1) {
            std::cout << "Client read error!" << std::endl;
            break;
        }
        data_recv[i_recvBytes] = '\0';

        if (strcmp(data_recv, "exit") == 0) {
            std::cout << "Client exit." << std::endl;
            break;
        }
        if (strcmp(data_recv, "crash") == 0) {
            std::cout << "Server crash" << std::endl;
            exit(1);
        }

        memset(data_send, '\0', std::min(last_reply_len + 1, BUFFER_LENGTH));
        offset = 0;

        // 开启事务，初始化系统所需的上下文信息（栈上构造，免每语句堆分配）
        Context ctx_obj(lock_manager.get(), log_manager.get(), nullptr, data_send, &offset);
        Context *context = &ctx_obj;
        context->txn_mgr_ = txn_manager.get();
        SetTransaction(&txn_id, context, session_isolation);

        // 执行计划并统一处理abort/failure两类出口
        auto exec_plan = [&](const std::shared_ptr<Plan> &plan) {
            try {
                std::shared_ptr<PortalStmt> portalStmt = portal->start(plan, context);
                portal->run(portalStmt, ql_manager.get(), &txn_id, context);
                portal->drop();
            } catch (TransactionAbortException &e) {
                // 事务需要回滚，需要把abort信息返回给客户端并写入output.txt文件中
                std::string str = "abort\n";
                memcpy(data_send, str.c_str(), str.length());
                data_send[str.length()] = '\0';
                offset = str.length();

                // 回滚事务
                txn_manager->abort(context->txn_, log_manager.get());
                std::cout << e.GetInfo() << std::endl;

                OutputFile::write(str);
            } catch (RMDBError &e) {
                // 遇到异常，需要打印failure到output.txt文件中，并发异常信息返回给客户端
                std::cerr << e.what() << std::endl;

                memcpy(data_send, e.what(), e.get_msg_len());
                data_send[e.get_msg_len()] = '\n';
                data_send[e.get_msg_len() + 1] = '\0';
                offset = e.get_msg_len() + 1;

                // 将报错信息写入output.txt
                OutputFile::write("failure\n");
            }
        };

        // 计划缓存：指纹化并尝试命中（命中即跳过yyparse全局锁+analyze+plan）
        bool executed = false;
        std::vector<PlanCache::Token> pc_tokens;
        std::string pc_tpl;
        if (PlanCache::enabled()) {
            pc_tpl = PlanCache::fingerprint(data_recv, pc_tokens);
            if (!pc_tpl.empty()) {
                if (PlanCache::Entry *entry = plan_cache.lookup(pc_tpl)) {
                    if (PlanCache::refill(*entry, pc_tokens)) {
                        exec_plan(entry->plan);
                        executed = true;
                    } else {
                        plan_cache.erase(pc_tpl);  // 类型不符：废弃此项，走全量路径重建
                    }
                }
            }
        }

        bool parse_ok = true;
        if (!executed) {
            // 全局锁只保护flex/bison的全局状态：锁内仅做yyparse并把parse_tree转移到局部，
            // analyze/plan/execute全部在锁外并发执行
            std::shared_ptr<ast::TreeNode> parse_tree_local;
            pthread_mutex_lock(buffer_mutex);
            {
                YY_BUFFER_STATE buf = yy_scan_string(data_recv);
                parse_ok = (yyparse() == 0);
                if (parse_ok) {
                    parse_tree_local = std::move(ast::parse_tree);
                }
                ast::parse_tree = nullptr;
                yy_delete_buffer(buf);
            }
            pthread_mutex_unlock(buffer_mutex);

            if (parse_ok && parse_tree_local != nullptr) {
                // SET TRANSACTION ISOLATION LEVEL：会话级配置，直接在此处理
                if (auto set_iso = std::dynamic_pointer_cast<ast::SetIsolationStmt>(parse_tree_local)) {
                    session_isolation = set_iso->serializable ? IsolationLevel::SERIALIZABLE
                                                              : IsolationLevel::SNAPSHOT_ISOLATION;
                    last_reply_len = offset + 1;
                    if (write(fd, data_send, offset + 1) == -1) {
                        break;
                    }
                    if (context->txn_->get_txn_mode() == false) {
                        txn_manager->commit(context->txn_, context->log_mgr_);
                    }
                    continue;
                }
                try {
                    // analyze and rewrite
                    std::shared_ptr<Query> query = analyze->do_analyze(parse_tree_local);
                    // 优化器
                    std::shared_ptr<Plan> plan = optimizer->plan_query(query, context);
                    // 建缓存项：槽位收集成功且槽值与文本字面量逐位吻合才信任positional mapping
                    if (PlanCache::enabled() && !pc_tpl.empty()) {
                        std::vector<PlanCache::Slot> slots;
                        if (PlanCache::collect_slots(plan, slots) && PlanCache::verify(slots, pc_tokens)) {
                            plan_cache.insert(pc_tpl, plan, std::move(slots));
                        }
                    }
                    exec_plan(plan);
                } catch (TransactionAbortException &e) {
                    // analyze/plan阶段的事务中止（理论不可达，防御）
                    std::string str = "abort\n";
                    memcpy(data_send, str.c_str(), str.length());
                    data_send[str.length()] = '\0';
                    offset = str.length();
                    txn_manager->abort(context->txn_, log_manager.get());
                    OutputFile::write(str);
                } catch (RMDBError &e) {
                    // analyze阶段的语义错误
                    std::cerr << e.what() << std::endl;
                    memcpy(data_send, e.what(), e.get_msg_len());
                    data_send[e.get_msg_len()] = '\n';
                    data_send[e.get_msg_len() + 1] = '\0';
                    offset = e.get_msg_len() + 1;
                    OutputFile::write("failure\n");
                }
            }
        }
        if (!parse_ok) {
            // 语法解析失败：与语义错误一致地向output.txt写failure并回复客户端（题目五畸形语法用例）
            std::string err = "failure: syntax error\n";
            memcpy(data_send, err.c_str(), err.length());
            data_send[err.length()] = '\0';
            offset = err.length();
            OutputFile::write("failure\n");
        }
        // future TODO: 格式化 sql_handler.result, 传给客户端
        // send result with fixed format, use protobuf in the future
        last_reply_len = offset + 1;
        if (write(fd, data_send, offset + 1) == -1) {
            break;
        }
        // 如果是单挑语句，需要按照一个完整的事务来执行，所以执行完当前语句后，自动提交事务
        if(context->txn_->get_txn_mode() == false)
        {
            txn_manager->commit(context->txn_, context->log_mgr_);
        }
    }

    // Clear：断连时中止遗留的活跃事务（释放其行锁，quiesce计数归还）
    {
        Transaction *leftover = txn_manager->get_transaction(txn_id);
        if (leftover != nullptr) {
            txn_manager->abort(leftover, log_manager.get());
        }
    }
    std::cout << "Terminating current client_connection..." << std::endl;
    close(fd);           // close a file descriptor.
    pthread_exit(NULL);  // terminate calling thread!
}

void start_server() {
    // init mutex
    buffer_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    sockfd_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    pthread_mutex_init(buffer_mutex, nullptr);
    pthread_mutex_init(sockfd_mutex, nullptr);

    int sockfd_server;
    int fd_temp;
    struct sockaddr_in s_addr_in {};

    // 初始化连接
    sockfd_server = socket(AF_INET, SOCK_STREAM, 0);  // ipv4,TCP
    assert(sockfd_server != -1);
    int val = 1;
    setsockopt(sockfd_server, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // before bind(), set the attr of structure sockaddr.
    // 默认端口为SOCK_PORT，可通过环境变量RMDB_PORT覆盖（便于本地测试，不影响评测）
    int sock_port = SOCK_PORT;
    if (const char *port_env = getenv("RMDB_PORT")) {
        sock_port = atoi(port_env);
    }
    memset(&s_addr_in, 0, sizeof(s_addr_in));
    s_addr_in.sin_family = AF_INET;
    s_addr_in.sin_addr.s_addr = htonl(INADDR_ANY);
    s_addr_in.sin_port = htons(sock_port);
    fd_temp = bind(sockfd_server, (struct sockaddr *)(&s_addr_in), sizeof(s_addr_in));
    if (fd_temp == -1) {
        std::cout << "Bind error!" << std::endl;
        exit(1);
    }

    fd_temp = listen(sockfd_server, MAX_CONN_LIMIT);
    if (fd_temp == -1) {
        std::cout << "Listen error!" << std::endl;
        exit(1);
    }

    while (!should_exit) {
        std::cout << "Waiting for new connection..." << std::endl;
        pthread_t thread_id;
        struct sockaddr_in s_addr_client {};
        int client_length = sizeof(s_addr_client);

        if (setjmp(jmpbuf)) {
            std::cout << "Break from Server Listen Loop\n";
            break;
        }

        // Block here. Until server accepts a new connection.
        pthread_mutex_lock(sockfd_mutex);
        int sockfd = accept(sockfd_server, (struct sockaddr *)(&s_addr_client), (socklen_t *)(&client_length));
        if (sockfd == -1) {
            std::cout << "Accept error!" << std::endl;
            continue;  // ignore current socket ,continue while loop.
        }
        
        // 和客户端建立连接，并开启一个线程负责处理客户端请求
        if (pthread_create(&thread_id, nullptr, &client_handler, (void *)(&sockfd)) != 0) {
            std::cout << "Create thread fail!" << std::endl;
            break;  // break while loop
        }

    }

    // Clear
    std::cout << " Try to close all client-connection.\n";
    int ret = shutdown(sockfd_server, SHUT_WR);  // shut down the all or part of a full-duplex connection.
    if(ret == -1) { printf("%s\n", strerror(errno)); }
//    assert(ret != -1);
    sm_manager->close_db();
    std::cout << " DB has been closed.\n";
    std::cout << "Server shuts down." << std::endl;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        // 需要指定数据库名称
        std::cerr << "Usage: " << argv[0] << " <database>" << std::endl;
        exit(1);
    }

    signal(SIGINT, sigint_handler);
    try {
        std::cout << "\n"
                     "  _____  __  __ _____  ____  \n"
                     " |  __ \\|  \\/  |  __ \\|  _ \\ \n"
                     " | |__) | \\  / | |  | | |_) |\n"
                     " |  _  /| |\\/| | |  | |  _ < \n"
                     " | | \\ \\| |  | | |__| | |_) |\n"
                     " |_|  \\_\\_|  |_|_____/|____/ \n"
                     "\n"
                     "Welcome to RMDB!\n"
                     "Type 'help;' for help.\n"
                     "\n";
        // Database name is passed by args
        std::string db_name = argv[1];
        if (!sm_manager->is_dir(db_name)) {
            // Database not found, create a new one
            sm_manager->create_db(db_name);
        }
        // Open database
        sm_manager->open_db(db_name);

        // recovery database
        recovery->analyze();
        recovery->redo();
        recovery->undo();
        
        // 开启服务端，开始接受客户端连接
        start_server();
    } catch (RMDBError &e) {
        std::cerr << e.what() << std::endl;
        exit(1);
    }
    return 0;
}
