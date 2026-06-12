#!/usr/bin/env python3
"""题目十崩溃恢复测试：crash后重启，校验已提交事务的持久性与未提交事务的回滚。"""
import os
import shutil
import socket
import sys
import time

from sqltest import BUILD, PORT, start_server, send_sql, stop_server


def crash_server(proc, sock):
    sock.sendall(b'crash')
    proc.wait(timeout=15)


def restart_server(db):
    """重启已存在的数据库（不清空），返回(proc, sock)与恢复耗时。"""
    import subprocess
    env = dict(os.environ, RMDB_PORT=str(PORT))
    t0 = time.time()
    proc = subprocess.Popen(['./bin/rmdb', db], cwd=BUILD, env=env,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    # 模拟评测：反复重连+执行查询，直到成功视为恢复完成。
    # 官方探测语句是小表(district 20行)；存在probe表时优先用之，避免探测查询自身的扫描成本污染计时
    probe = 'select * from probe;' if os.path.exists(os.path.join(BUILD, db, 'probe')) else 'select * from t1;'
    while True:
        if proc.poll() is not None:
            raise RuntimeError('server died on restart')
        try:
            sock = socket.create_connection(('127.0.0.1', PORT), timeout=0.5)
            reply = send_sql(sock, probe, timeout=5)
            if reply and reply != '<TIMEOUT>':
                return proc, sock, time.time() - t0, reply
            sock.close()
        except OSError:
            pass
        time.sleep(0.05)


def basic_no_checkpoint():
    """不带检查点：已提交插入恢复，未提交插入消失"""
    proc, sock = start_server('t10a', fresh=True)
    try:
        send_sql(sock, 'create table t1 (id int, num int);')
        send_sql(sock, 'begin;')
        send_sql(sock, 'insert into t1 values(1, 1);')
        send_sql(sock, 'commit;')
        send_sql(sock, 'begin;')
        send_sql(sock, 'insert into t1 values(2, 2);')
        crash_server(proc, sock)
    except Exception:
        stop_server(proc, sock)
        raise
    proc, sock, dt, reply = restart_server('t10a')
    ok = ('| 1 |' in reply.replace('  ', ' ') or ' 1 |' in reply) and 'Total record(s): 1' in reply
    stop_server(proc, sock)
    print('crash_recovery_basic: %s (recover %.2fs) reply=%r' % ('PASS' if ok else 'FAIL', dt, reply[:160]))
    return ok


def with_checkpoint():
    """带检查点：检查点后崩溃，恢复从检查点开始"""
    proc, sock = start_server('t10b', fresh=True)
    try:
        send_sql(sock, 'create table t1 (id int, num int);')
        send_sql(sock, 'begin;')
        send_sql(sock, 'insert into t1 values(1, 1);')
        send_sql(sock, 'commit;')
        send_sql(sock, 'create static_checkpoint;')
        send_sql(sock, 'begin;')
        send_sql(sock, 'insert into t1 values(2, 2);')
        crash_server(proc, sock)
    except Exception:
        stop_server(proc, sock)
        raise
    proc, sock, dt, reply = restart_server('t10b')
    ok = 'Total record(s): 1' in reply
    stop_server(proc, sock)
    print('crash_recovery_checkpoint: %s (recover %.2fs) reply=%r' % ('PASS' if ok else 'FAIL', dt, reply[:160]))
    return ok


def mixed_workload():
    """混合负载：多事务插入/更新/删除交错，部分提交部分未提交"""
    proc, sock = start_server('t10c', fresh=True)
    try:
        send_sql(sock, 'create table t1 (id int, num int);')
        for i in range(1, 51):
            send_sql(sock, 'insert into t1 values(%d, %d);' % (i, i))
        send_sql(sock, 'begin;')
        send_sql(sock, 'update t1 set num = 100 where id = 1;')
        send_sql(sock, 'delete from t1 where id = 2;')
        send_sql(sock, 'commit;')
        send_sql(sock, 'begin;')
        send_sql(sock, 'update t1 set num = 999 where id = 3;')
        send_sql(sock, 'delete from t1 where id = 4;')
        send_sql(sock, 'insert into t1 values(51, 51);')
        crash_server(proc, sock)
    except Exception:
        stop_server(proc, sock)
        raise
    proc, sock, dt, reply = restart_server('t10c')
    r1 = send_sql(sock, 'select * from t1 where id = 1;')   # num=100（已提交update）
    r2 = send_sql(sock, 'select * from t1 where id = 2;')   # 已删除：0行
    r3 = send_sql(sock, 'select * from t1 where id = 3;')   # num=3（未提交update回滚）
    r4 = send_sql(sock, 'select * from t1 where id = 4;')   # 存在（未提交delete回滚）
    r5 = send_sql(sock, 'select * from t1 where id = 51;')  # 不存在（未提交insert回滚）
    rall = send_sql(sock, 'select COUNT(*) as cnt from t1;')  # 49行
    ok = ('100' in r1 and 'Total record(s): 0' in r2 and '999' not in r3 and
          'Total record(s): 1' in r3 and 'Total record(s): 1' in r4 and
          'Total record(s): 0' in r5 and '| 49 |'.replace('|', '') .strip() in rall.replace('|', ' '))
    stop_server(proc, sock)
    print('crash_recovery_mixed: %s (recover %.2fs)' % ('PASS' if ok else 'FAIL', dt))
    if not ok:
        for name, r in [('r1', r1), ('r2', r2), ('r3', r3), ('r4', r4), ('r5', r5), ('rall', rall)]:
            print('  %s = %r' % (name, r[:160]))
    return ok


def index_recovery():
    """带索引的恢复：重建后索引查询正确"""
    proc, sock = start_server('t10d', fresh=True)
    try:
        send_sql(sock, 'create table t1 (id int, num int);')
        send_sql(sock, 'create index t1(id);')
        for i in range(1, 31):
            send_sql(sock, 'insert into t1 values(%d, %d);' % (i, i))
        send_sql(sock, 'begin;')
        send_sql(sock, 'insert into t1 values(31, 31);')
        crash_server(proc, sock)
    except Exception:
        stop_server(proc, sock)
        raise
    proc, sock, dt, reply = restart_server('t10d')
    r1 = send_sql(sock, 'select * from t1 where id = 15;')   # 索引点查
    r2 = send_sql(sock, 'select * from t1 where id = 31;')   # 回滚后不存在
    r3 = send_sql(sock, 'select * from t1 where id > 25;')   # 范围：26-30共5行
    ok = ('Total record(s): 1' in r1 and 'Total record(s): 0' in r2 and 'Total record(s): 5' in r3)
    stop_server(proc, sock)
    print('crash_recovery_index: %s (recover %.2fs)' % ('PASS' if ok else 'FAIL', dt))
    if not ok:
        print('  r1=%r\n  r2=%r\n  r3=%r' % (r1[:120], r2[:120], r3[:160]))
    return ok


def main():
    ok = True
    ok &= basic_no_checkpoint()
    ok &= with_checkpoint()
    ok &= mixed_workload()
    ok &= index_recovery()
    print('OVERALL: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
