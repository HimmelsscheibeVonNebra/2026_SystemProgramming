#!/usr/bin/env python3
"""15주차 1차시 예제 자동 검사: thinfo · tharg · thend · psum · deadlock · thpool · thfork · thweb.
사용법: make && python3 test_examples.py   (Linux 전용: gettid, pthread_setname_np, /proc를 쓴다)"""
import atexit, os, re, signal, socket, subprocess, sys, threading, time

if not sys.platform.startswith('linux'):
    print('이 검사는 Linux 전용이다 (gettid · pthread_setname_np · /proc). 건너뛴다.')
    sys.exit(0)

HERE = os.path.dirname(os.path.abspath(__file__))
PASS = FAIL = 0
PROCS = []

def prog(name):
    return os.path.join(HERE, name)

def check(name, cond, detail=''):
    global PASS, FAIL
    if cond:
        PASS += 1; print(f'ok   {name}')
    else:
        FAIL += 1; print(f'FAIL {name} {detail}')

def run(*args, timeout=15):
    return subprocess.run([prog(args[0]), *args[1:]], capture_output=True, text=True,
                          timeout=timeout, cwd=HERE)

def popen(*args):
    p = subprocess.Popen([prog(args[0]), *args[1:]], stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True, cwd=HERE)
    PROCS.append(p)
    return p

@atexit.register
def cleanup():
    for p in PROCS:
        if p.poll() is None: p.kill()

def ticks(out):
    return re.findall(r'\[일꾼\] (\d)', out)

# ── 1부: thinfo — 같은 PID, 다른 TID, 같은 전역, 다른 스택 · errno
r = run('thinfo', '3')
rows = [l.split() for l in r.stdout.splitlines() if re.match(r'(main|worker-\d)\s', l)]
check('thinfo 3: main + 3 rows', len(rows) == 4, r.stdout)
if len(rows) == 4:
    check('thinfo: every row has the same pid', len({x[1] for x in rows}) == 1, rows)
    check('thinfo: tids are all different, main tid = pid', len({x[2] for x in rows}) == 4 and rows[0][1] == rows[0][2], rows)
    check('thinfo: &global is the same on every row', len({x[3] for x in rows}) == 1, rows)
    check('thinfo: &local differs per thread (own stack)', len({x[4] for x in rows}) == 4, rows)
    check('thinfo: &errno differs per thread', len({x[5] for x in rows}) == 4, rows)
check('thinfo: main errno stays 99', r.stdout.rstrip().splitlines()[-1].startswith('main의 errno = 99'), r.stdout)
p = popen('thinfo', '2', '3')
time.sleep(0.5)
task = sorted(os.listdir(f'/proc/{p.pid}/task'))
names = sorted(open(f'/proc/{p.pid}/task/{t}/comm').read().strip() for t in task)
p.kill(); p.wait()
check('thinfo 2 3: /proc/PID/task has 3 entries', len(task) == 3, task)
check('thinfo: pthread_setname_np names show in comm', names == ['thinfo', 'worker-1', 'worker-2'], names)

# ── 2부: tharg — 인자 넘기기와 결과 받기
r = run('tharg', 'bad')
nums = re.findall(r'받은 번호: (\d+)', r.stdout)
check('tharg bad: every thread read 4 (same &i)', nums == ['4'] * 4, nums)
r = run('tharg', 'good')
nums = re.findall(r'받은 번호: (\d+)', r.stdout)
check('tharg good: each thread got its own number 0-3', sorted(nums) == ['0', '1', '2', '3'], nums)
r = run('tharg', 'sum')
check('tharg sum: total 500000500000 = formula', '모두 더하면 500000500000 (공식 n(n+1)/2 = 500000500000)' in r.stdout, r.stdout)
r = run('tharg', 'sum', '10')
check('tharg sum 10 -> 55', '모두 더하면 55 ' in r.stdout, r.stdout)
check('tharg unknown mode -> 2', run('tharg', 'xx').returncode == 2)

# ── 2부: thend — 끝내는 다섯 가지 길
r = run('thend', 'join')
check('thend join: 5 ticks and the returned value', ticks(r.stdout) == list('12345') and 'join이 받은 값 "다 셌다"' in r.stdout, r.stdout)
r = run('thend', 'exit')
check('thend exit: 3 ticks, then exit(0) ends every thread',
      ticks(r.stdout) == list('123') and '[다른 스레드] exit(0)' in r.stdout and '이 줄은 찍히지 않는다' not in r.stdout, r.stdout)
check('thend exit: status 0', r.returncode == 0, r.returncode)
r = run('thend', 'return')
check('thend return: main returns -> worker stops after 2 ticks', ticks(r.stdout) == list('12') and 'main: return' in r.stdout, r.stdout)
r = run('thend', 'pexit')
out = r.stdout
check('thend pexit: worker keeps going after main pthread_exit',
      ticks(out) == list('12345') and out.find('다 셌다') > out.find('pthread_exit') > 0, out)
check('thend pexit: status 0', r.returncode == 0, r.returncode)
r = run('thend', 'cancel')
check('thend cancel: 2 ticks, join gets PTHREAD_CANCELED', ticks(r.stdout) == list('12') and 'PTHREAD_CANCELED' in r.stdout, r.stdout)
check('thend unknown mode -> 2', run('thend', 'xx').returncode == 2)

# ── 3부: psum — 미리 나누기와 집어 가기 (N은 작게)
rb = run('psum', 'block', '4', '100000')
rd = run('psum', 'dyn', '4', '100000')
check('psum block 4 100000 -> 9592 primes', '소수 9592개' in rb.stdout, rb.stdout)
check('psum dyn 4 100000 -> 9592 primes', '소수 9592개' in rd.stdout, rd.stdout)
chunks = [int(c) for c in re.findall(r'묶음\s+(\d+)', rd.stdout)]
check('psum dyn: chunks taken by all threads sum to 10', len(chunks) == 4 and sum(chunks) == 10, chunks)
check('psum block 1 2 -> 0 primes (edge)', '소수 0개' in run('psum', 'block', '1', '2').stdout)
check('psum bad args -> 2', run('psum').returncode == 2 and run('psum', 'xx', '4', '100').returncode == 2)

# ── 4부: deadlock — 반대 순서는 멈추고, 같은 순서 · trylock은 끝난다
p = popen('deadlock', 'bad')
time.sleep(2)
alive = p.poll() is None
p.kill(); out = p.communicate()[0]
check('deadlock bad: still stuck after 2 s', alive and 'main: 둘 다 끝났다' not in out, out)
check('deadlock bad: each holds one and waits for the other',
      't1: B를 기다린다' in out and 't2: A를 기다린다' in out, out)
for m in ('order', 'try'):
    r = run('deadlock', m, timeout=5)
    check(f'deadlock {m}: finishes', r.returncode == 0 and 'main: 둘 다 끝났다' in r.stdout, r.stdout)
check('deadlock unknown mode -> 2', run('deadlock', 'xx').returncode == 2)

# ── 5부: thpool — 풀, 시그널 담당 스레드, 비교
r = run('thpool', 'pool', '4', '12', '50')
check('thpool pool 4 12 50: all 12 jobs done', '끝낸 일 12,' in r.stdout and len(re.findall(r'\[w\d\] 일 \d+ 끝', r.stdout)) == 12, r.stdout)
p = popen('thpool', 'pool', '4', '40', '250')
time.sleep(0.6)
p.send_signal(signal.SIGINT)
out = p.communicate(timeout=5)[0]
done = re.search(r'끝낸 일 (\d+)', out)
check('thpool SIGINT: the signal thread reports it', '[시그널 스레드] Interrupt' in out, out)
check('thpool SIGINT: exits 0 after finishing running jobs', p.returncode == 0 and done is not None and int(done.group(1)) < 40, out)
r = run('thpool', 'spawn', '4', '1000')
check('thpool spawn 4 1000: 1000 threads created', '스레드 1000개 만듦' in r.stdout, r.stdout)
check('thpool bad args -> 2', run('thpool').returncode == 2 and run('thpool', 'xx', '4', '10').returncode == 2)

# ── 5부: thfork — 잠금을 쥔 채 fork
r = run('thfork', 'plain', timeout=10)
check('thfork plain: parent has 2 threads, child has 1', '스레드 2개인 채로 fork' in r.stdout and '자식: 스레드 1개' in r.stdout, r.stdout)
check('thfork plain: the child never gets the lock (exit 1)', '못 얻음' in r.stdout and '자식의 종료 코드 1' in r.stdout, r.stdout)
r = run('thfork', 'atfork', timeout=10)
check('thfork atfork: the child gets the lock (exit 0)', '자식: 잠금 얻음' in r.stdout and '자식의 종료 코드 0' in r.stdout, r.stdout)
check('thfork unknown mode -> 2', run('thfork', 'xx').returncode == 2)

# ── 6부: thweb — 스레드 풀 웹 서버
def start_web(port, nw):
    p = popen('thweb', str(port), str(nw))
    p.first = p.stdout.readline()
    return p

def http(port, raw):
    """요청 바이트를 보내고 연결이 닫힐 때까지 받는다 → (상태 코드, 헤더 dict, 본문 bytes)"""
    s = socket.create_connection(('127.0.0.1', port), timeout=10)
    s.sendall(raw)
    data = b''
    while True:
        chunk = s.recv(4096)
        if not chunk: break
        data += chunk
    s.close()
    head, _, body = data.partition(b'\r\n\r\n')
    lines = head.decode('utf-8', 'replace').split('\r\n')
    code = int(lines[0].split()[1]) if lines and len(lines[0].split()) > 1 else 0
    hdr = dict(l.split(': ', 1) for l in lines[1:] if ': ' in l)
    return code, hdr, body

def get(port, path):
    return http(port, f'GET {path} HTTP/1.0\r\nHost: localhost\r\n\r\n'.encode())

def parallel_slow(port, n):
    res = [None] * n
    def one(i): res[i] = get(port, '/slow')[0]
    ts = [threading.Thread(target=one, args=(i,)) for i in range(n)]
    t0 = time.time()
    for t in ts: t.start()
    for t in ts: t.join()
    return res, time.time() - t0

check('thweb bad args -> 2', run('thweb').returncode == 2)
web = start_web(8090, 4)
check('thweb 8090 4: start line', web.first.startswith('thweb: 포트 8090, 일꾼 4'), web.first)
code, hdr, body = get(8090, '/')
check('GET / -> 200 index.html', code == 200 and 'thweb이 보낸 문서' in body.decode(), (code, body[:80]))
check('GET / -> Content-Length = body length', int(hdr.get('Content-Length', -1)) == len(body), hdr)
check('GET / -> text/html', hdr.get('Content-Type', '').startswith('text/html'), hdr)
code, hdr, body = get(8090, '/hello.txt')
check('GET /hello.txt -> hello from thweb', code == 200 and body == b'hello from thweb\n' and int(hdr['Content-Length']) == len(body), (code, body))
check('GET /nope -> 404', get(8090, '/nope')[0] == 404)
check('GET /../etc/passwd -> 403', get(8090, '/../etc/passwd')[0] == 403)
check('POST / -> 405', http(8090, b'POST / HTTP/1.0\r\n\r\n')[0] == 405)
check('junk request -> 400', http(8090, b'junk\r\n\r\n')[0] == 400)
codes, dt = parallel_slow(8090, 4)
check('4 workers: 4 parallel /slow all 200 in < 1.8 s', codes == [200] * 4 and dt < 1.8, f'{codes} {dt:.2f}s')
web.send_signal(signal.SIGINT)
out = web.first + web.communicate(timeout=10)[0]
check('thweb SIGINT: exits 0 and reports the count', web.returncode == 0 and '처리한 요청' in out and '[시그널 스레드] Interrupt' in out, out[-300:])
check('thweb log: one line per parsed request (9) with worker and tid', len(re.findall(r'\[w\d tid \d+\] ', out)) == 9, out[:400])
web = start_web(8091, 1)
codes, dt = parallel_slow(8091, 3)
check('1 worker: 3 parallel /slow are served one by one (>= 2.8 s)', codes == [200] * 3 and dt >= 2.8, f'{codes} {dt:.2f}s')
web.send_signal(signal.SIGINT)
web.communicate(timeout=10)
check('thweb 1 worker: SIGINT -> exit 0', web.returncode == 0, web.returncode)

# ── 넓게 보기: ThreadSanitizer (빌드가 안 되면 건너뛴다)
b = subprocess.run(['make', 'tsan'], cwd=HERE, capture_output=True, text=True)
if b.returncode != 0:
    print('skip tsan: make tsan failed —', (b.stderr or b.stdout).strip().splitlines()[-1:])
else:
    r = run('tharg_tsan', 'bad')
    if 'FATAL: ThreadSanitizer' in r.stderr:
        print('skip tsan: ThreadSanitizer cannot run here —', r.stderr.strip().splitlines()[0])
    else:
        check('tsan: tharg bad -> data race reported', 'ThreadSanitizer: data race' in r.stderr, r.stderr[:300])

print(f'\n{PASS} passed, {FAIL} failed')
sys.exit(1 if FAIL else 0)
