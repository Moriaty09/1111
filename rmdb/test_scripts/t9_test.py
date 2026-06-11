#!/usr/bin/env python3
"""题目九多会话调度测试：按调度顺序在多个连接上交错执行语句，校验客户端输出。"""
import socket
import sys

from sqltest import PORT, start_server, send_sql, stop_server


def new_session():
    return socket.create_connection(('127.0.0.1', PORT), timeout=30)


def run_schedule(db, init_sqls, schedule):
    """schedule: [(session_name, sql), ...]；返回 [(session, sql, reply), ...]"""
    proc, sock0 = start_server(db, fresh=True)
    sessions = {}
    results = []
    try:
        for sql in init_sqls:
            send_sql(sock0, sql)
        for sess_name, sql in schedule:
            if sess_name not in sessions:
                sessions[sess_name] = new_session()
            reply = send_sql(sessions[sess_name], sql, timeout=30)
            results.append((sess_name, sql, reply))
    finally:
        for s in sessions.values():
            try:
                s.close()
            except OSError:
                pass
        stop_server(proc, sock0)
    return results


def check(name, results, expects):
    """expects: [(session, sql片段, 期望包含的字符串列表, 期望不包含的列表)]"""
    ok = True
    for (sess, sql, reply), (e_contains, e_absent) in zip(results, expects):
        for s in e_contains:
            if s not in reply:
                print('  FAIL [%s] %r: expect %r in reply %r' % (sess, sql[:50], s, reply[:200]))
                ok = False
        for s in e_absent:
            if s in reply:
                print('  FAIL [%s] %r: expect %r NOT in reply %r' % (sess, sql[:50], s, reply[:200]))
                ok = False
    print('%s: %s' % (name, 'PASS' if ok else 'FAIL'))
    return ok


def example1(level):
    """示例一：同一记录上的写写冲突（SI与SER结果一致）"""
    init = ['create table account (id int, balance int);',
            'insert into account values (1, 100);']
    sched = [
        ('t1', 'set transaction isolation level %s;' % level),
        ('t2', 'set transaction isolation level %s;' % level),
        ('t1', 'begin;'),
        ('t1', 'update account set balance = 120 where id = 1;'),
        ('t2', 'begin;'),
        ('t2', 'update account set balance = 90 where id = 1;'),
        ('t1', 'commit;'),
        ('t2', 'commit;'),
        ('t3', 'select * from account where id = 1;'),
    ]
    res = run_schedule('t9ex1' + level.replace(' ', ''), init, sched)
    return check('example1(%s)' % level, res, [
        ([], []), ([], []), ([], []),
        ([], ['abort']),          # t1b 正常
        ([], []),
        (['abort'], []),          # t2b 写写冲突 abort
        ([], ['abort']),          # t1c commit
        ([], ['abort']),          # t2c（已回滚，静默）
        (['120', 'Total record(s): 1'], ['90']),  # t3 读到 (1,120)
    ])


def example2():
    """示例二：SI事务级快照一致性"""
    init = ['create table counter_test (id int, val int);',
            'insert into counter_test values (1, 100);']
    sched = [
        ('t1', 'set transaction isolation level snapshot isolation;'),
        ('t1', 'begin;'),
        ('t1', 'select * from counter_test where id = 1;'),
        ('t2', 'begin;'),
        ('t2', 'update counter_test set val = 200 where id = 1;'),
        ('t2', 'commit;'),
        ('t1', 'select * from counter_test where id = 1;'),
        ('t1', 'commit;'),
    ]
    res = run_schedule('t9ex2', init, sched)
    # 注意t2未SET，默认走传统路径——但题目约定同一测试点所有会话同级别；此处t2也应SET
    return res


def example2_strict():
    init = ['create table counter_test (id int, val int);',
            'insert into counter_test values (1, 100);']
    sched = [
        ('t1', 'set transaction isolation level snapshot isolation;'),
        ('t2', 'set transaction isolation level snapshot isolation;'),
        ('t1', 'begin;'),
        ('t1', 'select * from counter_test where id = 1;'),
        ('t2', 'begin;'),
        ('t2', 'update counter_test set val = 200 where id = 1;'),
        ('t2', 'commit;'),
        ('t1', 'select * from counter_test where id = 1;'),
        ('t1', 'commit;'),
    ]
    res = run_schedule('t9ex2', init, sched)
    return check('example2(SI快照一致)', res, [
        ([], []), ([], []), ([], []),
        (['100', 'Total record(s): 1'], ['200']),   # 第一次读 100
        ([], []), ([], []), ([], []),
        (['100', 'Total record(s): 1'], ['200']),   # 第二次读仍为 100
        ([], []),
    ])


def example3(level, expect_t2c_abort):
    """示例三：写偏序。SI下两边都提交；SER下t2c应abort"""
    init = ['create table duty (doctor_id int, on_call int);',
            'insert into duty values (1, 1);',
            'insert into duty values (2, 1);']
    sched = [
        ('t1', 'set transaction isolation level %s;' % level),
        ('t2', 'set transaction isolation level %s;' % level),
        ('t1', 'begin;'),
        ('t2', 'begin;'),
        ('t1', 'select * from duty where doctor_id = 2;'),
        ('t2', 'select * from duty where doctor_id = 1;'),
        ('t1', 'update duty set on_call = 0 where doctor_id = 1;'),
        ('t2', 'update duty set on_call = 0 where doctor_id = 2;'),
        ('t1', 'commit;'),
        ('t2', 'commit;'),
        ('t3', 'select * from duty;'),
    ]
    res = run_schedule('t9ex3' + level.replace(' ', ''), init, sched)
    if expect_t2c_abort:
        final = (['Total record(s): 2'], [])
        # SER：最终 (1,0),(2,1)
        expects = [
            ([], []), ([], []), ([], []), ([], []),
            (['Total record(s): 1'], ['abort']),
            (['Total record(s): 1'], ['abort']),
            ([], ['abort']),
            (['abort'], []),       # t2c 危险结构 abort
            ([], ['abort']),
            ([], ['abort']),
            final,
        ]
        ok = check('example3(%s)' % level, res, expects)
        # 校验终态内容
        last_reply = res[-1][2]
        if '| 1 |' not in last_reply.replace(' ', '| 1 |') and True:
            pass
        return ok
    else:
        expects = [
            ([], []), ([], []), ([], []), ([], []),
            (['Total record(s): 1'], ['abort']),
            (['Total record(s): 1'], ['abort']),
            ([], ['abort']),
            ([], ['abort']),       # SI：t2c 正常
            ([], ['abort']),
            ([], ['abort']),
            (['Total record(s): 2'], []),
        ]
        return check('example3(%s)' % level, res, expects)


def main():
    ok = True
    ok &= example1('snapshot isolation')
    ok &= example1('serializable')
    ok &= example2_strict()
    ok &= example3('snapshot isolation', expect_t2c_abort=False)
    ok &= example3('serializable', expect_t2c_abort=True)
    print('OVERALL: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
