CREATE TABLE t (a int, b int);
INSERT INTO t VALUES (1, 5);
INSERT INTO t VALUES (2, 8);
INSERT INTO t VALUES (3, 12);
INSERT INTO t VALUES (4, 6);
INSERT INTO t VALUES (5, 20);
SELECT a, b FROM t WHERE a > 1 AND b < 10;
EXPLAIN ANALYZE SELECT a, b FROM t WHERE a > 1 AND b < 10;
CREATE TABLE orders (
	order_id int,
	customer_id int,
	order_date char(40),
	total_amount float
);
CREATE TABLE customers (
	customer_id int,
	name char(50),
	email char(100),
	address char(200)
);
INSERT INTO customers VALUES (1, 'Alice', 'alice@example.com', 'A Street');
INSERT INTO customers VALUES (2, 'Bob', 'bob@example.com', 'B Street');
INSERT INTO customers VALUES (3, 'Carol', 'carol@example.com', 'C Street');
INSERT INTO orders VALUES (101, 1, '2025-01-01', 500.0);
INSERT INTO orders VALUES (102, 1, '2025-01-02', 1200.0);
INSERT INTO orders VALUES (103, 2, '2025-01-03', 900.0);
INSERT INTO orders VALUES (104, 2, '2025-01-04', 1500.0);
INSERT INTO orders VALUES (105, 3, '2025-01-05', 700.0);
SELECT * FROM customers c
JOIN orders o ON c.customer_id = o.customer_id
WHERE o.total_amount > 1000;
EXPLAIN ANALYZE SELECT * FROM customers c
JOIN orders o ON c.customer_id = o.customer_id
WHERE o.total_amount > 1000;
SELECT c.name, o.order_id
FROM customers c
JOIN orders o ON c.customer_id = o.customer_id;
EXPLAIN ANALYZE SELECT c.name, o.order_id
FROM customers c
JOIN orders o ON c.customer_id = o.customer_id;
