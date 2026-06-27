#!/usr/bin/env python3
"""B+树压力测试：大量插入触发分裂，大量删除触发合并/重分配，校验查询结果。"""
import os
import random
import sys

from sqltest import BUILD, start_server, send_sql, stop_server

N = 3000
_out_offset = [0]


def read_new_output(db):
    """读取 output.txt 中自上次调用以来新增的内容。"""
    path = os.path.join(BUILD, db, 'output.txt')
    with open(path) as f:
        f.seek(_out_offset[0])
        data = f.read()
        _out_offset[0] = f.tell()
    return data


def parse_rows(reply):
    """从输出文本中解析数据行（跳过表头）。兼容 +---+ 表格与 | a | b | 两种格式。"""
    rows = []
    lines = [l for l in reply.splitlines() if l.startswith('|')]
    for line in lines[1:]:  # 第一行是表头
        cells = [c.strip() for c in line.strip('|').split('|')]
        rows.append(cells)
    return rows


def query_rows(sock, db, sql):
    """发送select，从output.txt读取本次查询的完整结果行。"""
    send_sql(sock, sql)
    return parse_rows(read_new_output(db))


def main():
    random.seed(42)
    proc, sock = start_server('t3stress', fresh=True)
    failures = 0
    try:
        send_sql(sock, 'create table big (k int, v char(8));')
        send_sql(sock, 'create index big (k);')
        keys = list(range(1, N + 1))
        random.shuffle(keys)
        for k in keys:
            send_sql(sock, "insert into big values (%d, 'v%06d');" % (k, k))
        # 全量校验（索引有序扫描）
        rows = query_rows(sock, 't3stress', 'select * from big where k > 0;')
        got = [int(r[0]) for r in rows]
        if got != sorted(keys):
            failures += 1
            print('FAIL full scan: got %d rows expect %d, sorted=%s' % (len(got), N, got == sorted(got)))
        # 范围查询校验
        for lo, hi in [(100, 200), (1, 50), (2950, 3000), (1500, 1501)]:
            got = [int(r[0]) for r in query_rows(sock, 't3stress', 'select * from big where k >= %d and k <= %d;' % (lo, hi))]
            expect = list(range(lo, hi + 1))
            if got != expect:
                failures += 1
                print('FAIL range [%d,%d]: got %s' % (lo, hi, got[:5]))
        # 唯一性约束
        reply = send_sql(sock, "insert into big values (500, 'dup');")
        read_new_output('t3stress')
        if 'Error' not in reply and 'abort' not in reply:
            failures += 1
            print('FAIL unique violation not detected: %r' % reply[:80])
        # 删除奇数键（触发大量合并）
        for k in range(1, N + 1, 2):
            send_sql(sock, 'delete from big where k = %d;' % k)
        got = [int(r[0]) for r in query_rows(sock, 't3stress', 'select * from big where k > 0;')]
        expect = list(range(2, N + 1, 2))
        if got != expect:
            failures += 1
            print('FAIL after delete: got %d rows expect %d' % (len(got), len(expect)))
        # 更新键（索引同步）
        send_sql(sock, 'update big set k = 99991 where k = 2;')
        if len(query_rows(sock, 't3stress', 'select * from big where k = 99991;')) != 1:
            failures += 1
            print('FAIL update index sync (new key)')
        if len(query_rows(sock, 't3stress', 'select * from big where k = 2;')) != 0:
            failures += 1
            print('FAIL update index sync (old key remains)')
        # 删光再插入（空树路径）
        for k in range(2, N + 1, 2):
            send_sql(sock, 'delete from big where k = %d;' % k)
        send_sql(sock, 'delete from big where k = 99991;')
        if len(query_rows(sock, 't3stress', 'select * from big where k > 0;')) != 0:
            failures += 1
            print('FAIL empty tree')
        send_sql(sock, "insert into big values (7, 'again');")
        if len(query_rows(sock, 't3stress', 'select * from big where k = 7;')) != 1:
            failures += 1
            print('FAIL reinsert into emptied tree')
    finally:
        stop_server(proc, sock)
    print('STRESS RESULT: %s (%d failures)' % ('PASS' if failures == 0 else 'FAIL', failures))
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
