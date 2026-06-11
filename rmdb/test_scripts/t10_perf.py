#!/usr/bin/env python3
"""题目十性能测试：带检查点的恢复时间t2应小于不带检查点的恢复时间t1的70%。"""
import sys

from sqltest import start_server, send_sql
from t10_test import crash_server, restart_server, stop_server

N = 20000


def load_and_crash(db, with_ckpt):
    proc, sock = start_server(db, fresh=True)
    send_sql(sock, 'create table t1 (id int, num int);')
    for i in range(1, N + 1):
        send_sql(sock, 'insert into t1 values(%d, %d);' % (i, i))
    if with_ckpt:
        send_sql(sock, 'create static_checkpoint;', timeout=120)
        # 检查点之后再做少量写入
        for i in range(N + 1, N + 51):
            send_sql(sock, 'insert into t1 values(%d, %d);' % (i, i))
    crash_server(proc, sock)


def measure(db):
    proc, sock, dt, reply = restart_server(db)
    r = send_sql(sock, 'select COUNT(*) as cnt from t1;', timeout=120)
    stop_server(proc, sock)
    return dt, r


def main():
    load_and_crash('t10perf1', with_ckpt=False)
    t1, r1 = measure('t10perf1')
    load_and_crash('t10perf2', with_ckpt=True)
    t2, r2 = measure('t10perf2')
    cnt1_ok = str(N) in r1
    cnt2_ok = str(N + 50) in r2
    ratio = t2 / t1 if t1 > 0 else 999
    print('t1(no ckpt)=%.2fs cnt_ok=%s; t2(ckpt)=%.2fs cnt_ok=%s; ratio=%.2f' %
          (t1, cnt1_ok, t2, cnt2_ok, ratio))
    ok = cnt1_ok and cnt2_ok and ratio < 0.7
    print('PERF %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
