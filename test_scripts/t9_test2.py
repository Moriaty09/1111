#!/usr/bin/env python3
"""题目九补充场景：InsertTest / DirtyReadTest / ReadWriteConflictDeleteTest / PhantomReadTest"""
import sys

from t9_test import run_schedule, check


def insert_test():
    init = ['create table acc (id int, v int);', 'insert into acc values (1, 10);']
    sched = [
        ('t1', 'set transaction isolation level snapshot isolation;'),
        ('t2', 'set transaction isolation level snapshot isolation;'),
        ('t1', 'begin;'),
        ('t2', 'begin;'),
        ('t1', 'insert into acc values (2, 20);'),
        ('t1', 'select * from acc;'),      # 自己可见：2行
        ('t2', 'select * from acc;'),      # 并发快照不可见：1行
        ('t1', 'commit;'),
        ('t2', 'select * from acc;'),      # t2快照早于t1提交：仍1行
        ('t2', 'commit;'),
        ('t3', 'select * from acc;'),      # 新会话：2行
    ]
    res = run_schedule('t9insert', init, sched)
    return check('si/InsertTest', res, [
        ([], []), ([], []), ([], []), ([], []),
        ([], ['abort']),
        (['Total record(s): 2'], []),
        (['Total record(s): 1'], []),
        ([], []),
        (['Total record(s): 1'], []),
        ([], []),
        (['Total record(s): 2'], []),
    ])


def dirty_read_test():
    init = ['create table acc (id int, v int);', 'insert into acc values (1, 10);']
    sched = [
        ('t1', 'set transaction isolation level snapshot isolation;'),
        ('t2', 'set transaction isolation level snapshot isolation;'),
        ('t1', 'begin;'),
        ('t1', 'update acc set v = 99 where id = 1;'),
        ('t2', 'select * from acc where id = 1;'),   # 不可脏读：10
        ('t1', 'select * from acc where id = 1;'),   # 自己的写可见：99
        ('t1', 'abort;'),
        ('t3', 'select * from acc where id = 1;'),   # 回滚后：10
    ]
    res = run_schedule('t9dirty', init, sched)
    return check('si/DirtyReadTest', res, [
        ([], []), ([], []), ([], []),
        ([], ['abort']),
        (['| 10 |'.replace('|', '')], ['99']),
        (['99'], []),
        ([], []),
        (['10'], ['99']),
    ])


def delete_conflict_test():
    init = ['create table acc (id int, v int);', 'insert into acc values (1, 10);',
            'insert into acc values (2, 20);']
    sched = [
        ('t1', 'set transaction isolation level snapshot isolation;'),
        ('t2', 'set transaction isolation level snapshot isolation;'),
        ('t1', 'begin;'),
        ('t1', 'select * from acc where id = 1;'),
        ('t2', 'begin;'),
        ('t2', 'delete from acc where id = 1;'),
        ('t2', 'commit;'),
        ('t1', 'select * from acc where id = 1;'),   # t1快照仍可见
        ('t1', 'delete from acc where id = 1;'),     # 写写冲突（已被t2提交删除）→ abort
        ('t3', 'set transaction isolation level snapshot isolation;'),
        ('t3', 'select * from acc;'),                # 只剩(2,20)
    ]
    res = run_schedule('t9delconf', init, sched)
    return check('si/ReadWriteConflictDeleteTest', res, [
        ([], []), ([], []), ([], []),
        (['Total record(s): 1'], []),
        ([], []),
        ([], ['abort']),
        ([], []),
        (['Total record(s): 1', '10'], []),
        (['abort'], []),
        ([], []),
        (['Total record(s): 1', '20'], ['10']),
    ])


def phantom_test():
    """SER：T1空结果谓词读；T2插入满足谓词的记录(T1->rw T2)；
    T2再读T1已更新的记录形成T2->rw T1？构造双向依赖触发危险结构。"""
    init = ['create table items (id int, v int);', 'insert into items values (1, 50);']
    sched = [
        ('t1', 'set transaction isolation level serializable;'),
        ('t2', 'set transaction isolation level serializable;'),
        ('t1', 'begin;'),
        ('t2', 'begin;'),
        ('t1', 'select * from items where v > 100;'),   # 空结果谓词读
        ('t1', 'update items set v = 60 where id = 1;'),  # T1写(1,50)->(1,60)
        ('t2', 'select * from items where id = 1;'),    # T2读id=1：快照(1,50)；T1的不可见写入命中谓词 → T2->rw T1
        ('t2', 'insert into items values (2, 150);'),   # 满足T1谓词(v>100) → T1->rw T2 → T1->T2->T1 危险 → abort T2
        ('t1', 'commit;'),
        ('t3', 'set transaction isolation level serializable;'),
        ('t3', 'select * from items;'),                 # 只有T1的更新生效：(1,60)
    ]
    res = run_schedule('t9phantom', init, sched)
    return check('ser/PhantomReadTest', res, [
        ([], []), ([], []), ([], []), ([], []),
        (['Total record(s): 0'], ['abort']),
        ([], ['abort']),
        (['50', 'Total record(s): 1'], ['abort']),
        (['abort'], []),
        ([], ['abort']),
        ([], []),
        (['60', 'Total record(s): 1'], ['150']),
    ])


def main():
    ok = True
    ok &= insert_test()
    ok &= dirty_read_test()
    ok &= delete_conflict_test()
    ok &= phantom_test()
    print('OVERALL: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
