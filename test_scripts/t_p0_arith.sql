-- P0-1 算术set子句 + 常量折叠 + parse失败failure 测试
create table tt (id int, a int, f float, s char(8));
insert into tt values (1, 10, 1.5, 'x');
insert into tt values (2, 20, 2.5, 'y');
-- 四则算术（带空格形态）
update tt set a = a + 5 where id = 1;
update tt set a = a - 3 where id = 1;
update tt set a = a * 2 where id = 1;
update tt set a = a / 4 where id = 1;
-- float列：float常量 与 int常量
update tt set f = f + 0.5 where id = 2;
update tt set f = f + 1 where id = 2;
-- 多set子句混用（算术+常量）
update tt set a = a + 5, s = 'z' where id = 2;
select * from tt;
-- 符号粘连形态（词法把+1/-1吞为带符号字面量）
update tt set a = a +1 where id = 1;
update tt set a = a -1 where id = 1;
-- set侧常量折叠
update tt set a = 100 - 58 where id = 1;
select * from tt where id = 1;
-- where侧常量折叠（裸的与带括号的）
select * from tt where a < 100 - 50;
select * from tt where a >= (100-58);
-- 畸形语法：where在from之前（题目五形态）→ 期望failure
select id, max(a) as m where max(a) > 90 from tt group by id;
-- 纯垃圾输入 → 期望failure
this is not sql;
-- 除零 → 期望failure且行不变
update tt set a = a / 0 where id = 1;
select a from tt where id = 1;
