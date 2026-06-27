#!/usr/bin/env python3
"""题目七 test4：大数据 NLJ vs INLJ 性能比测试（要求 t_INLJ/t_NLJ < 0.5）。"""
import time

from sqltest import start_server, send_sql, stop_server

N_OUTER = 500
N_INNER = 2000


def main():
    proc, sock = start_server('t7perf', fresh=True)
    try:
        send_sql(sock, 'create table dept (d_id int, d_name char(16));')
        send_sql(sock, 'create table emp (e_id int, d_id int, e_name char(16));')
        for i in range(1, N_OUTER + 1):
            send_sql(sock, "insert into dept values (%d, 'dept%06d');" % (i, i))
        for i in range(1, N_INNER + 1):
            send_sql(sock, "insert into emp values (%d, %d, 'emp%07d');" % (i, (i - 1) % N_OUTER + 1, i))
        q = 'select dept.d_name, emp.e_name from dept join emp on dept.d_id = emp.d_id;'
        t0 = time.time()
        r1 = send_sql(sock, q, timeout=600)
        t_nlj = time.time() - t0
        send_sql(sock, 'create index emp(d_id);', timeout=600)
        t0 = time.time()
        r2 = send_sql(sock, q, timeout=600)
        t_inlj = time.time() - t0
        rows1 = r1.count('\n')
        rows2 = r2.count('\n')
        ratio = t_inlj / t_nlj if t_nlj > 0 else 999
        print('NLJ: %.3fs  INLJ: %.3fs  ratio=%.3f  rows(nlj reply lines)=%d rows(inlj)=%d' %
              (t_nlj, t_inlj, ratio, rows1, rows2))
        print('PERF %s' % ('PASS' if ratio < 0.5 else 'FAIL'))
    finally:
        stop_server(proc, sock)


if __name__ == '__main__':
    main()
