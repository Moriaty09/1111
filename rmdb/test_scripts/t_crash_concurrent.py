#!/usr/bin/env python3
"""多线程并发负载中途crash的恢复一致性测试（题目十crash_recovery_multi_thread_test形态）：
N线程混跑转账事务(2读2写)与RMW顺序号事务(读号+1写回+insert)，主线程在负载中途发crash；
重启后校验：①转账总额守恒（已提交转账两腿同现，未提交完整回滚）
②顺序号连续性：next_id-1 == max(o_id)，且orders无重号无空洞
③带static_checkpoint的变体同样成立
"""
import socket
import sys
import threading
import time
import random

from sqltest import PORT, start_server, send_sql
from t10_test import restart_server, stop_server

N_ACCOUNTS = 10
INIT_BAL = 1000


def conn():
    return socket.create_connection(('127.0.0.1', PORT), timeout=60)


def rows_of(reply):
    out = []
    for line in reply.splitlines():
        if line.startswith('|'):
            out.append([c.strip() for c in line.strip('|').split('|')])
    return out[1:] if out else []


def workload(stop_evt, tid):
    """转账 + RMW顺序号，直到crash把socket打断"""
    rnd = random.Random(tid * 31337)
    try:
        c = conn()
        while not stop_evt.is_set():
            if rnd.random() < 0.5:
                a, b = rnd.sample(range(1, N_ACCOUNTS + 1), 2)
                amt = rnd.randint(1, 20)
                send_sql(c, 'begin;')
                ok = True
                for stmt in ['select bal from acct where id = %d;' % a,
                             'update acct set bal = bal - %d where id = %d;' % (amt, a),
                             'update acct set bal = bal + %d where id = %d;' % (amt, b)]:
                    if 'abort' in send_sql(c, stmt):
                        ok = False
                        break
                if ok:
                    send_sql(c, 'commit;')
            else:
                send_sql(c, 'begin;')
                r = send_sql(c, 'select next_id from seq where s_id = 1;')
                rs = rows_of(r)
                if 'abort' in r or not rs:
                    continue
                val = int(rs[0][0])
                ok = True
                for stmt in ['update seq set next_id = %d where s_id = 1;' % (val + 1),
                             'insert into orders values (%d, %d);' % (val, tid)]:
                    if 'abort' in send_sql(c, stmt):
                        ok = False
                        break
                if ok:
                    send_sql(c, 'commit;')
    except (OSError, ValueError):
        pass  # crash把连接打断，预期路径


def run_scenario(db, with_ckpt, n_threads=6, run_secs=1.5):
    proc, sock = start_server(db, fresh=True)
    send_sql(sock, 'create table probe (id int);')
    send_sql(sock, 'insert into probe values (1);')
    send_sql(sock, 'create table acct (id int, bal int);')
    send_sql(sock, 'create index acct (id);')
    for i in range(1, N_ACCOUNTS + 1):
        send_sql(sock, 'insert into acct values (%d, %d);' % (i, INIT_BAL))
    send_sql(sock, 'create table seq (s_id int, next_id int);')
    send_sql(sock, 'create index seq (s_id);')
    send_sql(sock, 'insert into seq values (1, 1000);')
    send_sql(sock, 'create table orders (o_id int, o_thread int);')
    send_sql(sock, 'create index orders (o_id);')

    stop_evt = threading.Event()
    threads = [threading.Thread(target=workload, args=(stop_evt, t)) for t in range(n_threads)]
    for t in threads:
        t.start()
    time.sleep(run_secs / 2)
    if with_ckpt:
        send_sql(sock, 'create static_checkpoint;', timeout=120)
    time.sleep(run_secs / 2)

    # 负载全速运行中crash
    try:
        sock.sendall(b'crash')
        proc.wait(timeout=15)
    finally:
        stop_evt.set()
    for t in threads:
        t.join(timeout=10)

    # 重启恢复并校验
    proc, sock, dt, _ = restart_server(db)
    ok = True
    r = send_sql(sock, 'select sum(bal) as s from acct;', timeout=60)
    total = int(float(rows_of(r)[0][0]))
    if total != N_ACCOUNTS * INIT_BAL:
        print('  FAIL conservation: sum=%d expect=%d' % (total, N_ACCOUNTS * INIT_BAL))
        ok = False
    nxt = int(rows_of(send_sql(sock, 'select next_id from seq where s_id = 1;'))[0][0])
    rs = rows_of(send_sql(sock, 'select count(*) as c, max(o_id) as mx, min(o_id) as mn from orders;', timeout=60))
    cnt = int(rs[0][0])
    if cnt > 0:
        mx, mn = int(rs[0][1]), int(rs[0][2])
        if nxt - 1 != mx or mn != 1000 or cnt != mx - mn + 1:
            print('  FAIL sequence: next=%d max=%s min=%s count=%d' % (nxt, mx, mn, cnt))
            ok = False
    elif nxt != 1000:
        print('  FAIL sequence empty but next=%d' % nxt)
        ok = False
    stop_server(proc, sock)
    print('crash_concurrent%s: %s (recover=%.2fs committed_orders=%d sum_ok=%s)' %
          ('_ckpt' if with_ckpt else '', 'PASS' if ok else 'FAIL', dt, cnt, total == N_ACCOUNTS * INIT_BAL))
    return ok


def main():
    ok = True
    ok &= run_scenario('crashcc1', with_ckpt=False)
    ok &= run_scenario('crashcc2', with_ckpt=True)
    print('OVERALL: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
