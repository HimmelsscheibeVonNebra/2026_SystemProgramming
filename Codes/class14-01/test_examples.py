#!/usr/bin/env python3
"""14주차 1차시 예제 자동 검사: sockpair · userver/uclient · bounds · tcpserver/tcpclient.
사용법: make && python3 test_examples.py   (Linux 기준. macOS에서는 Linux 전용 검사를 건너뛴다)"""
import os, re, socket, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
PASS = FAIL = 0
LINUX = sys.platform == 'linux'

def prog(name):
    return os.path.join(HERE, name)

def run(*args, inp=None, timeout=10, cwd=None):
    return subprocess.run([prog(args[0]), *args[1:]], input=inp, capture_output=True, text=True,
                          timeout=timeout, cwd=cwd)

def check(name, cond, detail=''):
    global PASS, FAIL
    if cond:
        PASS += 1; print(f'ok   {name}')
    else:
        FAIL += 1; print(f'FAIL {name} {detail}')

SERVERS = []

def start(*args, cwd=None):
    """서버를 띄우고 첫 줄 "… 에서 기다림"(listen 뒤에 찍는다)이 나올 때까지 기다린다."""
    p = subprocess.Popen([prog(args[0]), *args[1:]], stderr=subprocess.PIPE, text=True, cwd=cwd)
    p.first = p.stderr.readline()
    SERVERS.append(p)
    return p

def stop(p):
    p.terminate()
    return p.first + p.communicate(timeout=5)[1]

def cleanup():
    for p in SERVERS:
        if p.poll() is None: p.kill()

import atexit; atexit.register(cleanup)

# sockpair
r = run('sockpair')
check('sockpair: child gets ping, parent gets pong', '[자식' in r.stdout and '받음: ping' in r.stdout
      and re.search(r'\[부모 \d+\] 받음: pong', r.stdout), r.stdout)
if LINUX:
    check('sockpair: both ends are sockets in /proc/self/fd',
          len(re.findall(r'fd \d → socket:\[\d+\]', r.stdout)) == 2, r.stdout)

# bounds
r = run('bounds', 'stream')
check('bounds stream: three writes come back in one read of 11 bytes',
      '→ 11  "onetwothree"' in r.stdout and 'read → 0' in r.stdout, r.stdout)
r = run('bounds', 'stream', '4')
check('bounds stream 4: pieces do not follow message boundaries',
      re.findall(r'"(\w+)"\n', r.stdout.split('받음 1')[1]) == ['onet', 'woth', 'ree'], r.stdout)
r = run('bounds', 'dgram')
check('bounds dgram: one read per message', re.findall(r'→ \d  "(\w+)"', r.stdout.split('받음 1')[1]) == ['one', 'two', 'three'], r.stdout)
if LINUX:
    check('bounds dgram: no EOF, an empty queue gives EAGAIN', 'EAGAIN' in r.stdout and 'read → 0' not in r.stdout, r.stdout)
r = run('bounds', 'dgram', '4')
check('bounds dgram 4: a longer datagram is cut, the rest is lost', '→ 4  "thre"' in r.stdout, r.stdout)
if LINUX:
    r = run('bounds', 'seqpacket')
    check('bounds seqpacket: boundaries kept and EOF at the end',
          re.findall(r'→ \d  "(\w+)"', r.stdout.split('받음 1')[1]) == ['one', 'two', 'three'] and 'read → 0' in r.stdout, r.stdout)
check('bounds usage -> 2', run('bounds').returncode == 2 and run('bounds', 'stream', '0').returncode == 2)

# userver / uclient (temporary directory, so w14.sock does not collide)
d = tempfile.mkdtemp(prefix='w14test.')
r = run('uclient', inp='hello\n', cwd=d)
check('uclient without a socket file -> ENOENT', r.returncode == 1 and 'No such file' in r.stderr, r.stderr)
srv = start('userver', cwd=d)
path = os.path.join(d, 'w14.sock')
check('userver creates a socket file (type s)', os.path.exists(path) and os.stat(path).st_mode & 0o170000 == 0o140000)
r = run('uclient', inp='hello\n', cwd=d)
check('uclient hello -> HELLO', r.stdout == 'HELLO\n', r.stdout + r.stderr)
r = run('uclient', inp='one\ntwo\nthree', cwd=d)
check('several lines on one connection, last line without newline', r.stdout == 'ONE\nTWO\nTHREE', repr(r.stdout))
r = run('uclient', inp='', cwd=d)
check('client that sends nothing exits 0', r.returncode == 0 and r.stdout == '')
# iterative server: a second client waits until the first one leaves
slow = subprocess.Popen(f'(echo first; sleep 1.5; echo second) | {prog("uclient")}', shell=True, cwd=d,
                        stdout=subprocess.PIPE, text=True)
time.sleep(0.3)
t = time.time(); r = run('uclient', inp='other\n', cwd=d); dt = time.time() - t
check('iterative server: second client waits for the first one', r.stdout == 'OTHER\n' and dt > 0.9, f'{dt:.2f}')
check('first client got both replies', slow.communicate(timeout=5)[0] == 'FIRST\nSECOND\n')
log = stop(srv)
check('server log: connections, byte counts and close', '연결 1: fd' in log and '6바이트, 닫음' in log and '받음 4바이트' in log, log)
check('socket file stays after the server is killed', os.path.exists(path))
r = run('uclient', inp='hi\n', cwd=d)
check('stale socket file -> ECONNREFUSED', r.returncode == 1 and 'Connection refused' in r.stderr, r.stderr)
srv = start('userver', cwd=d)
check('restarted server unlinks the stale file and works', run('uclient', inp='again\n', cwd=d).stdout == 'AGAIN\n')
stop(srv)
long = 'x' * 120
check('userver: path longer than sun_path is refused', '너무 길다' in run('userver', long, cwd=d).stderr)
# server dies while a client is connected
srv = start('userver', cwd=d)
cl = subprocess.Popen(f'(echo a; sleep 1; echo b) | {prog("uclient")}', shell=True, cwd=d,
                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
time.sleep(0.4); stop(srv)
out, err = cl.communicate(timeout=5)
check('server gone: the client dies of SIGPIPE on its next write (like a pipe)', out == 'A\n' and cl.returncode == 141, f'{cl.returncode} {out}{err}')
os.unlink(path); os.rmdir(d)

# tcpserver / tcpclient
port = str(20000 + os.getpid() % 20000)
r = run('tcpclient', '127.0.0.1', port, inp='hi\n')
check('tcpclient to a closed port -> ECONNREFUSED', r.returncode == 1 and 'Connection refused' in r.stderr, r.stderr)
srv = start('tcpserver', port)
r = run('tcpclient', '127.0.0.1', port, inp='hello tcp\n')
check('tcpclient -> HELLO TCP', r.stdout == 'HELLO TCP\n', r.stdout + r.stderr)
s = socket.create_connection(('127.0.0.1', int(port)))
s.sendall(b'python\n'); data = s.recv(100); me = s.getsockname()[1]; s.close()
check('any client that speaks bytes works (python socket)', data == b'PYTHON\n', data)
r = run('tcpserver', port)
check('second server on the same port -> EADDRINUSE', r.returncode == 1 and 'Address already in use' in r.stderr, r.stderr)
time.sleep(0.2)
log = stop(srv)
check('server log shows the peer address and port', f'127.0.0.1:{me}, fd' in log, log)
srv = start('tcpserver', port)
check('SO_REUSEADDR: restart on the same port right away', run('tcpclient', '127.0.0.1', port, inp='x\n').stdout == 'X\n')
stop(srv)
r = run('tcpclient', '1.2.3', port, inp='x\n')
check('tcpclient: not an IPv4 address', r.returncode == 1 and 'IPv4 주소가 아니다' in r.stderr, r.stderr)

print(f'\n{PASS} passed, {FAIL} failed')
sys.exit(1 if FAIL else 0)
