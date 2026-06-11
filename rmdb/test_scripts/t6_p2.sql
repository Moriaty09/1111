CREATE TABLE orders1 (
    order_id INT,
    amount INT,
    region CHAR(10)
);
CREATE TABLE orders2 (
    order_id INT,
    amount FLOAT,
    region CHAR(20)
);
INSERT INTO orders1 VALUES (1, 100, 'Beijing');
INSERT INTO orders1 VALUES (2, 250, 'Shanghai');
INSERT INTO orders2 VALUES (3, 99.5, 'GuangzhouCity');
INSERT INTO orders2 VALUES (4, 250.0, 'Shenzhen');
SELECT * FROM
    (SELECT amount FROM orders1
     UNION
     SELECT * FROM orders2
    ) AS all_orders;
SELECT * FROM
    (SELECT amount FROM orders1
     UNION
     SELECT region FROM orders2
    ) AS all_orders;
SELECT * FROM
    (SELECT amount FROM orders1
     UNION
     SELECT amount FROM orders2
    ) AS all_orders
ORDER BY order_id ASC;
SELECT * FROM
    (SELECT * FROM orders1
     UNION
     SELECT * FROM orders2
    ) AS all_orders
ORDER BY amount DESC, order_id ASC;
