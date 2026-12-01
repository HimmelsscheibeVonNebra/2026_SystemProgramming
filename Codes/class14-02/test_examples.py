#!/usr/bin/env python3
"""14주차 2차시 예제 자동 검사: echosrv/echocli · thsrv · chatsrv · chatcli.
사용법: make && python3 test_examples.py   (Linux 기준: thsrv는 gettid를 쓴다)"""
import atexit, os, re, socket, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
PASS = FAIL = 0
SERVERS = []
BASE = 30000 + os.getpid() % 20000

def prog(name):
    return os.path.join(HERE, name)

def check(name, cond, detail=''):
    global PASS, FAIL
    if cond:
        PASS += 1; print(f'ok   {name}')
    else:
        FAIL += 1; print(f'FAIL {name} {detail}')

def start(*args):
    """서버를 띄우고 첫 줄(listen 뒤에 찍는다)이 나올 때까지 기다린다."""
    p = subprocess.Popen([prog(args[0]), *args[1:]], stderr=subprocess.PIPE, text=True)
    p.first = p.stderr.readline()
    SERVERS.append(p)
    return p

def stop(p):
    p.terminate()
    return p.first + p.communicate(timeout=5)[1]

@atexit.register
def cleanup():
    for p in SERVERS:
        if p.poll() is None: p.kill()

def run(*args, inp='', timeout=15):
    return subprocess.run([prog(args[0]), *args[1:]], input=inp, capture_output=True, text=True, timeout=timeout)

def conn(port):
    s = socket.create_connection(('127.0.0.1', port), timeout=5)
    return s, s.makefile('r', encoding='utf-8')

def bye(s, f):
    """makefile 객체도 닫아야 연결이 실제로 닫힌다."""
    f.close(); s.close()

# ── 1부: echosrv · echocli
P1 = BASE
r = run('echocli', '127.0.0.1', str(P1), inp='x\n')
check('echocli to a closed port -> Connection refused', r.returncode == 1 and 'refused' in r.stderr, r.stderr)
r = run('echocli', 'no-such-host.invalid', str(P1), inp='x\n')
check('echocli with an unknown name -> getaddrinfo error', r.returncode == 1 and 'getaddrinfo' in r.stderr, r.stderr)
srv = start('echosrv', str(P1))
r = run('echocli', 'localhost', str(P1), inp='hello\nworld\n')
check('echocli by name: one reply line per line, numbered', r.stdout == '#1 hello\n#2 world\n', repr(r.stdout))
r = run('echocli', '127.0.0.1', str(P1), inp='last line without newline')
check('a last line without newline still gets a reply', r.stdout == '#1 last line without newline\n', repr(r.stdout))
s, f = conn(P1)
s.sendall(b'a\nb\nc\n')                       # 세 줄을 write 한 번으로
lines = [f.readline() for _ in range(3)]
bye(s, f); time.sleep(0.2)
check('three lines in one write -> three replies', lines == ['#1 a\n', '#2 b\n', '#3 c\n'], lines)
s, f = conn(P1)
s.sendall(b'par'); time.sleep(0.2); s.sendall(b'tial\n')    # 한 줄을 두 조각으로
got = f.readline(); bye(s, f); time.sleep(0.2)
check('one line in two pieces -> one reply', got == '#1 partial\n', repr(got))
slow = subprocess.Popen(f'(echo first; sleep 1.5; echo second) | {prog("echocli")} 127.0.0.1 {P1}', shell=True,
                        stdout=subprocess.PIPE, text=True)
time.sleep(0.3)
t = time.time(); r = run('echocli', '127.0.0.1', str(P1), inp='other\n'); dt_iter = time.time() - t
slow.communicate(timeout=5)
log = stop(srv)
check('echosrv is iterative: the second client waits', r.stdout == '#1 other\n' and dt_iter > 0.9, f'{dt_iter:.2f}')
check('echosrv log: lines and reads per connection', re.search(r'줄 3개, read 2번', log) is not None, log)

# ── 2부: thsrv
srv = start('thsrv', str(P1))
slow = subprocess.Popen(f'(echo first; sleep 1.5; echo second) | {prog("echocli")} 127.0.0.1 {P1}', shell=True,
                        stdout=subprocess.PIPE, text=True)
time.sleep(0.3)
tasks = len(os.listdir(f'/proc/{srv.pid}/task')) if sys.platform == 'linux' else 2
t = time.time(); r = run('echocli', '127.0.0.1', str(P1), inp='other\n'); dt_th = time.time() - t
check('thsrv answers the second client at once', r.stdout == '#1 other\n' and dt_th < 0.5, f'{dt_th:.2f}')
check('thsrv: main thread + one thread per open connection', tasks == 2, tasks)
check('the first client still gets its own numbering', slow.communicate(timeout=5)[0] == '#1 first\n#2 second\n')
socks = [conn(P1) for _ in range(5)]
time.sleep(0.3)
if sys.platform == 'linux':
    check('five open connections -> six threads', len(os.listdir(f'/proc/{srv.pid}/task')) == 6)
for s, f in socks: bye(s, f)
time.sleep(0.5)
if sys.platform == 'linux':
    check('threads end when their connections close', len(os.listdir(f'/proc/{srv.pid}/task')) == 1)
log = stop(srv)
check('thsrv log counts active clients', '지금 5명' in log or '지금 6명' in log, log)

# ── 3부: chatsrv
P2 = BASE + 1
srv = start('chatsrv', str(P2))
a, fa = conn(P2); a.sendall(b'alice\n')
check('join notice to the newcomer', fa.readline() == '* alice 님이 들어왔다 (1명)\n')
b, fb = conn(P2); b.sendall(b'bob\n')
check('everyone hears about a newcomer', fa.readline() == '* bob 님이 들어왔다 (2명)\n' and fb.readline() == '* bob 님이 들어왔다 (2명)\n')
a.sendall(b'hi bob\n')
check('a message goes to the others with the sender name', fb.readline() == '[alice] hi bob\n')
b.sendall(b'/who\n')
check('/who lists everyone', fb.readline() == '* 접속자: alice bob\n')
a.sendall(b'one\ntwo\n')
check('two lines in one write stay two messages', [fb.readline(), fb.readline()] == ['[alice] one\n', '[alice] two\n'])
b.settimeout(0.5)
a.settimeout(0.5)
try:
    a.recv(100); echoed = True
except socket.timeout:
    echoed = False
check('the sender does not get its own message back', not echoed)
c, fc = conn(P2); c.sendall(b'carol\n'); fc.readline(); fa.readline(); fb.readline()
bye(c, fc)                                     # 인사 없이 끊는다
check('abrupt disconnect -> leave notice', fa.readline() == '* carol 님이 나갔다\n' and fb.readline() == '* carol 님이 나갔다\n')
b.sendall(b'/quit\n')
check('/quit -> leave notice to the others', fa.readline() == '* bob 님이 나갔다\n')
b.settimeout(2)
check('/quit -> the server closes that connection', b.recv(100) == b'')
d, fd_ = conn(P2); bye(d, fd_)                 # 이름도 없이 끊는다
time.sleep(0.2)
a.sendall(b'/who\n')
check('a client that left without a name never joins', fa.readline() == '* 접속자: alice\n')
full = [conn(P2) for _ in range(15)]
for i, (s, f) in enumerate(full): s.sendall(f'u{i}\n'.encode())
time.sleep(0.5)
x, fx = conn(P2); x.sendall(b'late\n')
check('17th person -> no room', fx.readline() == '* 자리가 없다\n')
for s, f in full: bye(s, f)
bye(a, fa); bye(x, fx); bye(b, fb)
time.sleep(0.3)
log = stop(srv)
check('server log: joins and leaves', 'alice 들어옴' in log and 'carol 나감' in log, log[-200:])

# ── 4부: chatcli
srv = start('chatsrv', str(P2))
r = run('chatcli')
check('chatcli usage -> 2', r.returncode == 2)
listener, fl = conn(P2); listener.sendall(b'watch\n'); fl.readline()
cli = subprocess.Popen(f'(sleep 0.3; echo hello from cli; sleep 0.3) | {prog("chatcli")} dave 127.0.0.1 {P2}',
                       shell=True, stdout=subprocess.PIPE, text=True)
got = [fl.readline(), fl.readline()]
check('chatcli sends its name first, then lines', got == ['* dave 님이 들어왔다 (2명)\n', '[dave] hello from cli\n'], got)
check('stdin EOF -> shutdown -> server closes -> chatcli exits', fl.readline() == '* dave 님이 나갔다\n')
out = cli.communicate(timeout=5)[0]
check('chatcli printed the join notice and the end', '* dave 님이 들어왔다' in out and '연결이 끊어졌다' in out, out)
cli = subprocess.Popen([prog('chatcli'), 'erin', '127.0.0.1', str(P2)], stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE, text=True)
fl.readline()
listener.sendall(b'message while erin types nothing\n')
time.sleep(0.5)
stop(srv)                                      # 서버가 사라진다
try:                                           # 키보드(stdin)는 열어 둔 채로
    cli.wait(timeout=3); hung = False
except subprocess.TimeoutExpired:
    hung = True
check('server gone -> chatcli exits even while main waits on stdin', not hung)
out = cli.communicate(timeout=5)[0]
check('receiving thread prints while main waits on the keyboard', '[watch] message while erin types nothing' in out, out)
check('server gone -> chatcli ends by itself', cli.returncode == 0 and '연결이 끊어졌다' in out, out)
bye(listener, fl)

print(f'\n{PASS} passed, {FAIL} failed')
sys.exit(1 if FAIL else 0)
