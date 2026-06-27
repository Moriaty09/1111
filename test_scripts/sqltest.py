#!/usr/bin/env python3
"""RMDB 测试驱动：启动服务端，按顺序发送 SQL，收集客户端回复与 output.txt。

用法:
  python3 sqltest.py <db_name> <sql_file> [--keep-db] [--no-server]
  sql 文件中以分号分隔语句；单独一行的 crash 表示发送 crash 命令（服务端 exit(1)）。
"""
import os
import shutil
import socket
import subprocess
import sys
import time

BUILD = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build'))
PORT = int(os.environ.get('RMDB_PORT', '8799'))


def wait_port_free():
    for _ in range(100):
        s = socket.socket()
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            s.bind(('127.0.0.1', PORT))
            s.close()
            return
        except OSError:
            s.close()
            time.sleep(0.1)
    raise RuntimeError('port %d still in use' % PORT)


def start_server(db, fresh=True):
    if fresh:
        shutil.rmtree(os.path.join(BUILD, db), ignore_errors=True)
    wait_port_free()
    env = dict(os.environ, RMDB_PORT=str(PORT))
    proc = subprocess.Popen(['./bin/rmdb', db], cwd=BUILD, env=env,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(200):
        if proc.poll() is not None:
            raise RuntimeError('server exited early with code %s' % proc.returncode)
        try:
            sock = socket.create_connection(('127.0.0.1', PORT), timeout=0.5)
            return proc, sock
        except OSError:
            time.sleep(0.1)
    raise RuntimeError('server did not come up')


def send_sql(sock, sql, timeout=60):
    sock.sendall(sql.encode())
    sock.settimeout(timeout)
    buf = b''
    try:
        while b'\0' not in buf:
            chunk = sock.recv(65536)
            if not chunk:
                break
            buf += chunk
    except socket.timeout:
        return '<TIMEOUT>'
    return buf.split(b'\0')[0].decode(errors='replace')


def split_statements(content):
    stmts = []
    cur = []
    for line in content.splitlines():
        stripped = line.strip()
        if stripped in ('crash', 'exit'):
            if ''.join(cur).strip():
                raise ValueError('crash/exit must not appear mid-statement')
            stmts.append(stripped)
            cur = []
            continue
        if not stripped or stripped.startswith('--'):
            continue
        cur.append(line)
        if stripped.endswith(';'):
            stmts.append('\n'.join(cur).strip())
            cur = []
    if ''.join(cur).strip():
        stmts.append('\n'.join(cur).strip())
    return stmts


def stop_server(proc, sock):
    try:
        sock.close()
    except OSError:
        pass
    if proc.poll() is None:
        proc.send_signal(subprocess.signal.SIGINT)
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    flags = {a for a in sys.argv[1:] if a.startswith('--')}
    db, sql_file = args[0], args[1]
    fresh = '--keep-db' not in flags

    with open(sql_file) as f:
        stmts = split_statements(f.read())

    proc, sock = start_server(db, fresh=fresh)
    crashed = False
    try:
        for stmt in stmts:
            if stmt == 'crash':
                sock.sendall(b'crash')
                proc.wait(timeout=10)
                crashed = True
                print('>>> crash')
                break
            if stmt == 'exit':
                break
            reply = send_sql(sock, stmt)
            print('>>> %s' % stmt.replace('\n', ' '))
            if reply.strip():
                print(reply.rstrip('\n'))
    finally:
        if not crashed:
            stop_server(proc, sock)

    out_path = os.path.join(BUILD, db, 'output.txt')
    print('===== output.txt =====')
    if os.path.exists(out_path):
        with open(out_path) as f:
            sys.stdout.write(f.read())
    else:
        print('<no output.txt>')


if __name__ == '__main__':
    main()
