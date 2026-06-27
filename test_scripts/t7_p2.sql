CREATE TABLE departments (dept_id int, dept_name char(20));
CREATE TABLE employees (emp_id int, dept_id int, emp_name char(20));
CREATE TABLE offices (office_id int, dept_id int, office_name char(20));
INSERT INTO departments VALUES (10, 'Finance');
INSERT INTO departments VALUES (20, 'HR');
INSERT INTO departments VALUES (30, 'Sales');
INSERT INTO employees VALUES (1, 10, 'Alice');
INSERT INTO employees VALUES (2, 20, 'Bob');
INSERT INTO employees VALUES (3, 30, 'Charlie');
INSERT INTO offices VALUES (101, 10, 'HQ');
INSERT INTO offices VALUES (102, 20, 'Remote');
INSERT INTO offices VALUES (103, 30, 'Field');
SELECT departments.dept_name, employees.emp_name, offices.office_name
FROM departments
JOIN employees ON departments.dept_id = employees.dept_id
JOIN offices ON departments.dept_id = offices.dept_id;
EXPLAIN ANALYZE SELECT departments.dept_name, employees.emp_name, offices.office_name
FROM departments
JOIN employees ON departments.dept_id = employees.dept_id
JOIN offices ON departments.dept_id = offices.dept_id;
CREATE INDEX employees(dept_id);
CREATE INDEX offices(dept_id);
SELECT departments.dept_name, employees.emp_name, offices.office_name
FROM departments
JOIN employees ON departments.dept_id = employees.dept_id
JOIN offices ON departments.dept_id = offices.dept_id;
EXPLAIN ANALYZE SELECT departments.dept_name, employees.emp_name, offices.office_name
FROM departments
JOIN employees ON departments.dept_id = employees.dept_id
JOIN offices ON departments.dept_id = offices.dept_id;
