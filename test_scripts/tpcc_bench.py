#!/usr/bin/env python3
"""TPC-C缩比基准（W=2）：五事务多线程混跑 + 事后一致性检验 + abort率/延迟统计。

事务形态贴决赛性能测试SQL示例：多列等值点查、客户端代回读值的真RMW
（update district set d_next_o_id=<读到的值+1>）、算术set子句（w_ytd=w_ytd+:h）、
min/sum/count聚合、短范围扫描。

用法: python3 tpcc_bench.py [threads] [txns_per_thread]
退出码: 一致性检验全过=0
"""
import socket
import sys
import threading
import time
import random

from sqltest import PORT, start_server, stop_server, send_sql

W = 2            # 仓库数
DIST = 10        # 每仓district数
CUST = 20        # 每district客户数
ITEMS = 200      # 商品数
INIT_ORDERS = 5  # 每district预载订单数（其中后3个未交付，在new_orders中）
OL_CNT = 5       # 每订单行数


def conn():
    return socket.create_connection(('127.0.0.1', PORT), timeout=120)


def rows_of(reply):
    out = []
    for line in reply.splitlines():
        if line.startswith('|'):
            cells = [c.strip() for c in line.strip('|').split('|')]
            out.append(cells)
    return out[1:] if out else []  # 去掉表头


class Stats:
    def __init__(self):
        self.lock = threading.Lock()
        self.lat = []
        self.commits = {'new_order': 0, 'payment': 0, 'delivery': 0, 'order_status': 0, 'stock_level': 0}
        self.aborts = 0
        self.errors = []
        self.no_per_district = {}   # (w,d) -> 提交的new_order数
        self.pay_per_wh = {}        # w -> 支付总额
        self.delivered = 0

    def add_commit(self, kind):
        with self.lock:
            self.commits[kind] += 1

    def add_abort(self):
        with self.lock:
            self.aborts += 1

    def add_error(self, msg):
        with self.lock:
            self.errors.append(msg)


STATS = Stats()


def sql(c, stmt, timeout=60):
    t0 = time.time()
    r = send_sql(c, stmt, timeout=timeout)
    dt = time.time() - t0
    with STATS.lock:
        STATS.lat.append(dt)
    if r == '<TIMEOUT>' or 'Error' in r or 'failure' in r:
        STATS.add_error('%r -> %r' % (stmt[:90], r[:120]))
    return r


def load(sock):
    ddl = [
        'create table warehouse (w_id int, w_name char(10), w_tax float, w_ytd float);',
        'create index warehouse (w_id);',
        'create table district (d_w_id int, d_id int, d_name char(10), d_tax float, d_ytd float, d_next_o_id int);',
        'create index district (d_w_id, d_id);',
        'create table customer (c_w_id int, c_d_id int, c_id int, c_first char(16), c_credit char(2),'
        ' c_balance float, c_ytd_payment float, c_payment_cnt int, c_delivery_cnt int);',
        'create index customer (c_w_id, c_d_id, c_id);',
        'create table item (i_id int, i_name char(14), i_price float);',
        'create index item (i_id);',
        'create table stock (s_w_id int, s_i_id int, s_quantity int, s_ytd int, s_order_cnt int);',
        'create index stock (s_w_id, s_i_id);',
        'create table orders (o_w_id int, o_d_id int, o_id int, o_c_id int, o_carrier_id int, o_ol_cnt int);',
        'create index orders (o_w_id, o_d_id, o_id);',
        'create table new_orders (no_w_id int, no_d_id int, no_o_id int);',
        'create index new_orders (no_w_id, no_d_id, no_o_id);',
        'create table order_line (ol_w_id int, ol_d_id int, ol_o_id int, ol_number int, ol_i_id int,'
        ' ol_amount float, ol_delivery_d int);',
        'create index order_line (ol_w_id, ol_d_id, ol_o_id, ol_number);',
        'create table history (h_c_w_id int, h_c_d_id int, h_c_id int, h_amount float);',
    ]
    for s in ddl:
        send_sql(sock, s)
    for w in range(1, W + 1):
        send_sql(sock, "insert into warehouse values (%d, 'wh%d', 0.1, 0.0);" % (w, w))
        for i in range(1, ITEMS + 1):
            if w == 1:
                send_sql(sock, "insert into item values (%d, 'item%d', %.2f);" % (i, i, 1 + (i % 90)))
            send_sql(sock, 'insert into stock values (%d, %d, 50, 0, 0);' % (w, i))
        for d in range(1, DIST + 1):
            send_sql(sock, "insert into district values (%d, %d, 'd%d_%d', 0.05, 0.0, %d);" %
                     (w, d, w, d, INIT_ORDERS + 1))
            for cid in range(1, CUST + 1):
                send_sql(sock, "insert into customer values (%d, %d, %d, 'first%d', 'GC', 0.0, 0.0, 0, 0);" %
                         (w, d, cid, cid))
            for o in range(1, INIT_ORDERS + 1):
                carrier = 0 if o > INIT_ORDERS - 3 else (o % 5 + 1)
                send_sql(sock, 'insert into orders values (%d, %d, %d, %d, %d, %d);' %
                         (w, d, o, (o % CUST) + 1, carrier, OL_CNT))
                if o > INIT_ORDERS - 3:
                    send_sql(sock, 'insert into new_orders values (%d, %d, %d);' % (w, d, o))
                for ln in range(1, OL_CNT + 1):
                    send_sql(sock, 'insert into order_line values (%d, %d, %d, %d, %d, %.2f, %d);' %
                             (w, d, o, ln, ((o * ln) % ITEMS) + 1, 5.0, 0 if o > INIT_ORDERS - 3 else 1))


def txn_new_order(c, rnd):
    w = rnd.randint(1, W)
    d = rnd.randint(1, DIST)
    cid = rnd.randint(1, CUST)
    sql(c, 'begin;')
    r = sql(c, 'select c_first, c_credit, w_tax from customer, warehouse '
               'where w_id = %d and c_w_id = %d and c_d_id = %d and c_id = %d;' % (w, w, d, cid))
    if 'abort' in r:
        STATS.add_abort(); return
    r = sql(c, 'select d_next_o_id, d_tax from district where d_w_id = %d and d_id = %d;' % (w, d))
    if 'abort' in r:
        STATS.add_abort(); return
    rs = rows_of(r)
    o_id = int(rs[0][0])
    stmts = ['update district set d_next_o_id = %d where d_w_id = %d and d_id = %d;' % (o_id + 1, w, d),
             'insert into orders values (%d, %d, %d, %d, 0, %d);' % (w, d, o_id, cid, OL_CNT),
             'insert into new_orders values (%d, %d, %d);' % (w, d, o_id)]
    for s in stmts:
        if 'abort' in sql(c, s):
            STATS.add_abort(); return
    for ln in range(1, OL_CNT + 1):
        iid = rnd.randint(1, ITEMS)
        r = sql(c, 'select i_price from item where i_id = %d;' % iid)
        if 'abort' in r:
            STATS.add_abort(); return
        price = float(rows_of(r)[0][0])
        r = sql(c, 'select s_quantity from stock where s_w_id = %d and s_i_id = %d;' % (w, iid))
        if 'abort' in r:
            STATS.add_abort(); return
        qty = int(rows_of(r)[0][0])
        newq = qty - 7 if qty > 17 else qty - 7 + 91
        for s in ['update stock set s_quantity = %d, s_ytd = s_ytd + 7, s_order_cnt = s_order_cnt + 1 '
                  'where s_w_id = %d and s_i_id = %d;' % (newq, w, iid),
                  'insert into order_line values (%d, %d, %d, %d, %d, %.2f, 0);' %
                  (w, d, o_id, ln, iid, price * 7)]:
            if 'abort' in sql(c, s):
                STATS.add_abort(); return
    if 'abort' in sql(c, 'commit;'):
        STATS.add_abort(); return
    STATS.add_commit('new_order')
    with STATS.lock:
        STATS.no_per_district[(w, d)] = STATS.no_per_district.get((w, d), 0) + 1


def txn_payment(c, rnd):
    w = rnd.randint(1, W)
    d = rnd.randint(1, DIST)
    cid = rnd.randint(1, CUST)
    h = round(rnd.uniform(1, 50), 2)
    sql(c, 'begin;')
    stmts = ['update warehouse set w_ytd = w_ytd + %.2f where w_id = %d;' % (h, w),
             'select w_name from warehouse where w_id = %d;' % w,
             'update district set d_ytd = d_ytd + %.2f where d_w_id = %d and d_id = %d;' % (h, w, d),
             'select d_name from district where d_w_id = %d and d_id = %d;' % (w, d),
             'select c_balance from customer where c_w_id = %d and c_d_id = %d and c_id = %d;' % (w, d, cid),
             'update customer set c_balance = c_balance - %.2f, c_ytd_payment = c_ytd_payment + %.2f, '
             'c_payment_cnt = c_payment_cnt + 1 where c_w_id = %d and c_d_id = %d and c_id = %d;' % (h, h, w, d, cid),
             'insert into history values (%d, %d, %d, %.2f);' % (w, d, cid, h)]
    for s in stmts:
        if 'abort' in sql(c, s):
            STATS.add_abort(); return
    if 'abort' in sql(c, 'commit;'):
        STATS.add_abort(); return
    STATS.add_commit('payment')
    with STATS.lock:
        STATS.pay_per_wh[w] = STATS.pay_per_wh.get(w, 0.0) + h


def txn_delivery(c, rnd):
    w = rnd.randint(1, W)
    d = rnd.randint(1, DIST)
    sql(c, 'begin;')
    r = sql(c, 'select min(no_o_id) as mo from new_orders where no_w_id = %d and no_d_id = %d;' % (w, d))
    if 'abort' in r:
        STATS.add_abort(); return
    rs = rows_of(r)
    if not rs or not rs[0][0] or not rs[0][0].lstrip('-').isdigit():
        sql(c, 'commit;')  # 本district无待交付订单
        STATS.add_commit('delivery')
        return
    o_id = int(rs[0][0])
    r = sql(c, 'delete from new_orders where no_w_id = %d and no_d_id = %d and no_o_id = %d;' % (w, d, o_id))
    if 'abort' in r:
        STATS.add_abort(); return
    r = sql(c, 'select o_c_id from orders where o_w_id = %d and o_d_id = %d and o_id = %d;' % (w, d, o_id))
    if 'abort' in r:
        STATS.add_abort(); return
    rs = rows_of(r)
    if not rs:
        # 不应发生（new_orders行存在则orders行必已提交）；防御性按异常记录
        STATS.add_error('delivery: orders row missing for o_id=%d (w=%d,d=%d)' % (o_id, w, d))
        sql(c, 'abort;')
        return
    cid = int(rs[0][0])
    r = sql(c, 'select sum(ol_amount) as amt from order_line where ol_w_id = %d and ol_d_id = %d and ol_o_id = %d;'
            % (w, d, o_id))
    if 'abort' in r:
        STATS.add_abort(); return
    amt = float(rows_of(r)[0][0])
    stmts = ['update orders set o_carrier_id = %d where o_w_id = %d and o_d_id = %d and o_id = %d;' %
             (rnd.randint(1, 5), w, d, o_id),
             'update order_line set ol_delivery_d = 1 where ol_w_id = %d and ol_d_id = %d and ol_o_id = %d;' %
             (w, d, o_id),
             'update customer set c_balance = c_balance + %.2f, c_delivery_cnt = c_delivery_cnt + 1 '
             'where c_w_id = %d and c_d_id = %d and c_id = %d;' % (amt, w, d, cid)]
    for s in stmts:
        if 'abort' in sql(c, s):
            STATS.add_abort(); return
    if 'abort' in sql(c, 'commit;'):
        STATS.add_abort(); return
    STATS.add_commit('delivery')
    with STATS.lock:
        STATS.delivered += 1


def txn_order_status(c, rnd):
    """只读，不裹begin（自动提交，点查走S锁）"""
    w = rnd.randint(1, W)
    d = rnd.randint(1, DIST)
    cid = rnd.randint(1, CUST)
    sql(c, 'select c_balance, c_first from customer where c_w_id = %d and c_d_id = %d and c_id = %d;' % (w, d, cid))
    r = sql(c, 'select max(o_id) as mo from orders where o_w_id = %d and o_d_id = %d and o_c_id = %d;' % (w, d, cid))
    rs = rows_of(r)
    if rs and rs[0][0].lstrip('-').isdigit():
        o_id = int(rs[0][0])
        sql(c, 'select ol_i_id, ol_amount from order_line where ol_w_id = %d and ol_d_id = %d and ol_o_id = %d;' %
            (w, d, o_id))
    sql(c, 'select c_first from customer where c_w_id = %d and c_d_id = %d order by c_first limit 5;' % (w, d))
    STATS.add_commit('order_status')


def txn_stock_level(c, rnd):
    """只读，不裹begin。含SQL侧常量算术(:next-20折叠)与count聚合"""
    w = rnd.randint(1, W)
    d = rnd.randint(1, DIST)
    r = sql(c, 'select d_next_o_id from district where d_w_id = %d and d_id = %d;' % (w, d))
    rs = rows_of(r)
    if not rs:
        return
    nxt = int(rs[0][0])
    sql(c, 'select count(*) as low_stock from order_line where ol_w_id = %d and ol_d_id = %d '
           'and ol_o_id < %d and ol_o_id >= %d - 20;' % (w, d, nxt, nxt))
    sql(c, 'select count(*) as c from stock where s_w_id = %d and s_quantity < 25;' % w)
    STATS.add_commit('stock_level')


MIX = [txn_new_order] * 10 + [txn_payment] * 10 + [txn_delivery, txn_order_status, txn_stock_level]


def worker(tid, n_txns):
    rnd = random.Random(20260613 + tid * 101)
    c = conn()
    for _ in range(n_txns):
        rnd.choice(MIX)(c, rnd)
    c.close()


def fnum(x):
    return float(x)


def check_consistency(sock):
    """4组跨表不变式 + 资金守恒"""
    ok = True

    def q(stmt):
        return rows_of(send_sql(sock, stmt, timeout=120))

    for w in range(1, W + 1):
        for d in range(1, DIST + 1):
            nxt = int(q('select d_next_o_id from district where d_w_id = %d and d_id = %d;' % (w, d))[0][0])
            rs = q('select max(o_id) as m, count(*) as c from orders where o_w_id = %d and o_d_id = %d;' % (w, d))
            max_o, cnt_o = int(rs[0][0]), int(rs[0][1])
            # ① d_next_o_id - 1 == max(o_id)
            if nxt - 1 != max_o:
                print('  FAIL inv1 (w=%d,d=%d): d_next-1=%d max(o_id)=%d' % (w, d, nxt - 1, max_o))
                ok = False
            # ② new_orders连续性
            rs = q('select count(*) as c, max(no_o_id) as mx, min(no_o_id) as mn from new_orders '
                   'where no_w_id = %d and no_d_id = %d;' % (w, d))
            cnt_no = int(rs[0][0])
            if cnt_no > 0:
                mx, mn = int(rs[0][1]), int(rs[0][2])
                if cnt_no != mx - mn + 1:
                    print('  FAIL inv2 (w=%d,d=%d): count=%d max=%d min=%d' % (w, d, cnt_no, mx, mn))
                    ok = False
                if mx != max_o:
                    print('  FAIL inv1b (w=%d,d=%d): max(no)=%d max(o)=%d' % (w, d, mx, max_o))
                    ok = False
            # ③ sum(o_ol_cnt) == count(order_line)
            rs = q('select sum(o_ol_cnt) as s from orders where o_w_id = %d and o_d_id = %d;' % (w, d))
            sum_olcnt = int(fnum(rs[0][0]))
            cnt_ol = int(q('select count(*) as c from order_line where ol_w_id = %d and ol_d_id = %d;' %
                           (w, d))[0][0])
            if sum_olcnt != cnt_ol:
                print('  FAIL inv3 (w=%d,d=%d): sum(o_ol_cnt)=%d count(ol)=%d' % (w, d, sum_olcnt, cnt_ol))
                ok = False
            # ④ count(orders) == 初始 + 提交的new_order数
            expect = INIT_ORDERS + STATS.no_per_district.get((w, d), 0)
            if cnt_o != expect:
                print('  FAIL inv4 (w=%d,d=%d): count(orders)=%d expect=%d' % (w, d, cnt_o, expect))
                ok = False
    # 资金守恒：w_ytd == sum(payments)；sum(d_ytd) == w_ytd
    for w in range(1, W + 1):
        w_ytd = fnum(q('select w_ytd from warehouse where w_id = %d;' % w)[0][0])
        expect = STATS.pay_per_wh.get(w, 0.0)
        if abs(w_ytd - expect) > 0.5:
            print('  FAIL money (w=%d): w_ytd=%.2f expect=%.2f' % (w, w_ytd, expect))
            ok = False
        d_sum = fnum(q('select sum(d_ytd) as s from district where d_w_id = %d;' % w)[0][0])
        if abs(d_sum - expect) > 0.5:
            print('  FAIL money2 (w=%d): sum(d_ytd)=%.2f expect=%.2f' % (w, d_sum, expect))
            ok = False
    return ok


def main():
    n_threads = int(sys.argv[1]) if len(sys.argv) > 1 else 4
    n_txns = int(sys.argv[2]) if len(sys.argv) > 2 else 25

    proc, sock = start_server('tpcc', fresh=True)
    try:
        t0 = time.time()
        load(sock)
        print('load done in %.1fs' % (time.time() - t0))

        t0 = time.time()
        threads = [threading.Thread(target=worker, args=(t, n_txns)) for t in range(n_threads)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        wall = time.time() - t0

        total_txn = sum(STATS.commits.values())
        total_stmt = len(STATS.lat)
        lat = sorted(STATS.lat)
        p50 = lat[len(lat) // 2] * 1000 if lat else 0
        p99 = lat[int(len(lat) * 0.99)] * 1000 if lat else 0
        abort_rate = STATS.aborts / max(1, STATS.aborts + total_txn)
        print('threads=%d txns=%d commits=%s' % (n_threads, n_threads * n_txns, STATS.commits))
        print('wall=%.2fs txn/s=%.0f stmt/s=%.0f p50=%.2fms p99=%.2fms aborts=%d (%.2f%%) errors=%d'
              % (wall, total_txn / wall, total_stmt / wall, p50, p99, STATS.aborts, abort_rate * 100,
                 len(STATS.errors)))
        for e in STATS.errors[:5]:
            print('  ERR %s' % e)

        print('checking consistency...')
        ok = check_consistency(sock)
        ok = ok and not STATS.errors
        print('TPCC %s' % ('PASS' if ok else 'FAIL'))
        sys.exit(0 if ok else 1)
    finally:
        stop_server(proc, sock)


if __name__ == '__main__':
    main()
