#!/usr/bin/env python3
"""SS2PL行级锁高难度并发测试：
1. 热点行RMW竞赛（TPC-C d_next_o_id形态）：客户端读值→用读到的值写回+插入，无丢失更新/无重复序号
2. 转账守恒：随机行对转账（天然死锁形态），死锁中止后回滚干净，总额守恒
3. 脏读阻断：未提交X被读端阻塞，abort后读到旧值
4. 升级死锁仲裁：无索引S→X升级冲突，恰好一方成功
"""
import socket
import sys
import threading
import time
import random

from sqltest import PORT, start_server, stop_server, send_sql


def conn():
    s = socket.create_connection(('127.0.0.1', PORT), timeout=120)
    return s


def rows_of(reply):
    """从表格回复中抽取数据行（每行一个list[str]）"""
    out = []
    for line in reply.splitlines():
        if line.startswith('|'):
            cells = [c.strip() for c in line.strip('|').split('|')]
            if cells and not cells[0].replace('_', '').isalpha():
                out.append(cells)
    return out


def test_hot_rmw(n_threads=8, n_iters=30):
    """热点行RMW：select next_id（保守X）→ 客户端计算 → update回写 + insert订单行。
    成功事务数=S，则 final_next = init + S，orders含恰好S个互不相同的id"""
    proc, sock = start_server('lockstress', fresh=True)
    aborts = [0]
    try:
        send_sql(sock, 'create table district2 (d_id int, next_id int);')
        send_sql(sock, 'create index district2 (d_id);')
        send_sql(sock, 'create table orders2 (o_id int, o_thread int);')
        send_sql(sock, 'create index orders2 (o_id);')
        send_sql(sock, 'insert into district2 values (1, 1000);')

        lock = threading.Lock()
        success = [0]

        def worker(tid):
            c = conn()
            for _ in range(n_iters):
                r = send_sql(c, 'begin;')
                r = send_sql(c, 'select next_id from district2 where d_id = 1;')
                if 'abort' in r:
                    with lock:
                        aborts[0] += 1
                    continue
                rs = rows_of(r)
                if not rs:
                    send_sql(c, 'abort;')
                    continue
                val = int(rs[0][0])
                ok = True
                for stmt in ['update district2 set next_id = %d where d_id = 1;' % (val + 1),
                             'insert into orders2 values (%d, %d);' % (val, tid)]:
                    r = send_sql(c, stmt)
                    if 'abort' in r:
                        ok = False
                        with lock:
                            aborts[0] += 1
                        break
                if not ok:
                    continue
                r = send_sql(c, 'commit;')
                with lock:
                    success[0] += 1
            c.close()

        threads = [threading.Thread(target=worker, args=(t,)) for t in range(n_threads)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()

        r = send_sql(sock, 'select next_id from district2 where d_id = 1;')
        final_next = int(rows_of(r)[0][0])
        r = send_sql(sock, 'select count(*) as c, max(o_id) as m, min(o_id) as mi from orders2;', timeout=120)
        c_cnt, c_max, c_min = rows_of(r)[0]
        s = success[0]
        ok = (final_next == 1000 + s and int(c_cnt) == s and
              (s == 0 or (int(c_max) == 1000 + s - 1 and int(c_min) == 1000)))
        print('hot_rmw: %s (success=%d aborts=%d final_next=%d cnt=%s max=%s)' %
              ('PASS' if ok else 'FAIL', s, aborts[0], final_next, c_cnt, c_max))
        # 不变式②连续性：count = max-min+1（无空洞、无重复）
        if s > 0 and int(c_cnt) != int(c_max) - int(c_min) + 1:
            print('hot_rmw continuity FAIL')
            ok = False
        return ok
    finally:
        stop_server(proc, sock)


def test_transfer(n_threads=6, n_iters=25, n_accounts=8):
    """转账守恒：随机(a,b)对，select两行（X点查）→update两行。乱序加锁天然产生死锁，
    死锁abort后必须完整回滚。最终sum不变"""
    proc, sock = start_server('lockstress2', fresh=True)
    try:
        send_sql(sock, 'create table acct (id int, bal int);')
        send_sql(sock, 'create index acct (id);')
        total = 0
        for i in range(1, n_accounts + 1):
            send_sql(sock, 'insert into acct values (%d, 1000);' % i)
            total += 1000

        aborts = [0]
        lock = threading.Lock()

        def worker(tid):
            rnd = random.Random(tid * 7919)
            c = conn()
            for _ in range(n_iters):
                a, b = rnd.sample(range(1, n_accounts + 1), 2)
                amt = rnd.randint(1, 50)
                send_sql(c, 'begin;')
                ok = True
                for stmt in ['select bal from acct where id = %d;' % a,
                             'select bal from acct where id = %d;' % b,
                             'update acct set bal = bal - %d where id = %d;' % (amt, a),
                             'update acct set bal = bal + %d where id = %d;' % (amt, b)]:
                    r = send_sql(c, stmt)
                    if 'abort' in r:
                        ok = False
                        with lock:
                            aborts[0] += 1
                        break
                if ok:
                    send_sql(c, 'commit;')
            c.close()

        threads = [threading.Thread(target=worker, args=(t,)) for t in range(n_threads)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()

        r = send_sql(sock, 'select sum(bal) as s from acct;')
        final_sum = int(rows_of(r)[0][0])
        ok = final_sum == total
        print('transfer: %s (sum=%d expect=%d deadlock_aborts=%d)' %
              ('PASS' if ok else 'FAIL', final_sum, total, aborts[0]))
        return ok
    finally:
        stop_server(proc, sock)


def test_no_dirty_read():
    """脏读阻断：A未提交的X更新对B不可见；A abort后B读到旧值"""
    proc, sock = start_server('lockstress3', fresh=True)
    try:
        send_sql(sock, 'create table t (id int, v int);')
        send_sql(sock, 'insert into t values (1, 100);')

        a = conn()
        b = conn()
        send_sql(a, 'begin;')
        send_sql(a, 'update t set v = 999 where id = 1;')

        result = {}

        def read_b():
            t0 = time.time()
            r = send_sql(b, 'select v from t where id = 1;')
            result['dt'] = time.time() - t0
            result['rows'] = rows_of(r)

        th = threading.Thread(target=read_b)
        th.start()
        time.sleep(0.6)  # B应当被A的X锁阻塞
        blocked = 'rows' not in result
        send_sql(a, 'abort;')
        th.join(timeout=10)
        val = int(result['rows'][0][0]) if result.get('rows') else None
        ok = blocked and val == 100 and result['dt'] > 0.5
        print('no_dirty_read: %s (blocked=%s val=%s wait=%.2fs)' %
              ('PASS' if ok else 'FAIL', blocked, val, result.get('dt', -1)))
        a.close()
        b.close()
        return ok
    finally:
        stop_server(proc, sock)


def test_upgrade_deadlock():
    """升级死锁仲裁：无索引表（seq scan走S锁），两事务都持S再都求X。
    锁管理器必须中止其一（UPGRADE_CONFLICT/死锁检测），另一方完成"""
    proc, sock = start_server('lockstress4', fresh=True)
    try:
        send_sql(sock, 'create table t (id int, v int);')
        send_sql(sock, 'insert into t values (1, 0);')

        a = conn()
        b = conn()
        send_sql(a, 'begin;')
        send_sql(b, 'begin;')
        ra = send_sql(a, 'select v from t where id = 1;')  # seq scan → S
        rb = send_sql(b, 'select v from t where id = 1;')  # S
        assert 'abort' not in ra and 'abort' not in rb

        res = {}

        def upd(name, c):
            r = send_sql(c, 'update t set v = v + 1 where id = 1;', timeout=30)
            res[name] = r
            if 'abort' not in r:
                send_sql(c, 'commit;')

        ta = threading.Thread(target=upd, args=('a', a))
        tb = threading.Thread(target=upd, args=('b', b))
        ta.start()
        time.sleep(0.2)
        tb.start()
        ta.join(timeout=30)
        tb.join(timeout=30)

        aborted = sum(1 for k in ('a', 'b') if 'abort' in res.get(k, ''))
        r = send_sql(sock, 'select v from t where id = 1;')
        val = int(rows_of(r)[0][0])
        ok = aborted == 1 and val == 1
        print('upgrade_deadlock: %s (aborted=%d final_v=%d)' % ('PASS' if ok else 'FAIL', aborted, val))
        a.close()
        b.close()
        return ok
    finally:
        stop_server(proc, sock)


def main():
    ok = True
    ok &= test_hot_rmw()
    ok &= test_transfer()
    ok &= test_no_dirty_read()
    ok &= test_upgrade_deadlock()
    print('OVERALL: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
