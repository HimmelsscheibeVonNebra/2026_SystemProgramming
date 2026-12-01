#!/usr/bin/env python3
"""14주차 3차시(보충) 예제 자동 검사: netcalc · udpsrv/udpcli · hdrdump.
사용법: make && python3 test_examples.py
hdrdump 검사에 쓰는 pcap 파일은 이 스크립트가 직접 만든다(tcpdump · root 권한이 필요 없다)."""
import atexit, os, socket, struct, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
PASS = FAIL = 0
SERVERS = []
BASE = 30000 + os.getpid() % 20000
TMP = tempfile.mkdtemp(prefix='w14c-')

def prog(name):
    return os.path.join(HERE, name)

def check(name, cond, detail=''):
    global PASS, FAIL
    if cond:
        PASS += 1; print(f'ok   {name}')
    else:
        FAIL += 1; print(f'FAIL {name} {detail}')

def run(*args, inp='', timeout=15):
    return subprocess.run([prog(args[0]), *args[1:]], input=inp, capture_output=True, text=True, timeout=timeout)

@atexit.register
def cleanup():
    for p in SERVERS:
        if p.poll() is None: p.kill()

# ── netcalc
r = run('netcalc', '10.14.1.10/24', '10.14.2.20')
o = r.stdout
check('netcalc /24: network and broadcast', '네트워크     10.14.1.0 ' in o and '브로드캐스트 10.14.1.255 ' in o, o)
check('netcalc /24: 254 hosts, 8 host bits', '254개 (호스트 부분 8비트)' in o, o)
check('netcalc /24: mask bits', '11111111.11111111.11111111.00000000' in o, o)
check('netcalc /24: 10.14.2.20 is on another network', '다른 네트워크' in o and r.returncode == 0, o)
r = run('netcalc', '10.14.1.10/16', '10.14.2.20')
check('netcalc /16: the same pair is now on one network', '같은 네트워크' in r.stdout and '65534개' in r.stdout, r.stdout)
r = run('netcalc', '10.14.1.10/24')
want = '0x0a010e0a' if sys.byteorder == 'little' else '0x0a0e010a'
check('netcalc: memory bytes are in network order, s_addr as an integer is not',
      '메모리 0a 0e 01 0a' in r.stdout and f's_addr {want}' in r.stdout and 'ntohl 0x0a0e010a' in r.stdout, r.stdout)
r = run('netcalc', '10.14.1.10/32')
check('netcalc /32: network = broadcast = the address, no host count',
      '네트워크     10.14.1.10 ' in r.stdout and '브로드캐스트 10.14.1.10 ' in r.stdout and '개' not in r.stdout, r.stdout)
r = run('netcalc', '10.14.1.10/0')
check('netcalc /0: everything is one network', '마스크       0.0.0.0 ' in r.stdout and '255.255.255.255' in r.stdout, r.stdout)
r1, r2, r3 = run('netcalc', '10.14.1.300/24'), run('netcalc', '10.14.1.10/33'), run('netcalc')
check('netcalc: bad address 1, bad prefix 1, no argument 2', (r1.returncode, r2.returncode, r3.returncode) == (1, 1, 2),
      (r1.returncode, r2.returncode, r3.returncode))

# ── udpsrv · udpcli
P = BASE
r = run('udpcli', '127.0.0.1', str(P), inp='x\n')
check('udpcli to a closed UDP port -> refused (ICMP port unreachable)',
      r.returncode == 1 and 'Connection refused' in r.stdout, r.stdout + r.stderr)
r = run('udpcli', 'no-such-host.invalid', str(P), inp='x\n')
check('udpcli with an unknown name -> getaddrinfo error', r.returncode == 1 and 'getaddrinfo' in r.stderr, r.stderr)

srv = subprocess.Popen([prog('udpsrv'), str(P)], stdout=subprocess.PIPE, text=True)
SERVERS.append(srv)
first = srv.stdout.readline()
check('udpsrv starts without listen/accept', 'UDP 포트' in first and 'accept' in first, first)
r = run('udpcli', '127.0.0.1', str(P), inp='a\nbb\nccc\n')
check('udpcli: one datagram per line, numbered replies', r.stdout == '#1 a\n#2 bb\n#3 ccc\n' and r.returncode == 0, repr(r.stdout))
r = run('udpcli', 'localhost', str(P), inp='hi\n')
check('a second client continues the same count (no per-connection state)', r.stdout == '#4 hi\n', repr(r.stdout))
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.settimeout(2)
for m in (b'x', b'yy', b'zzz'):                 # 답을 기다리지 않고 세 번 연달아 보낸다
    s.sendto(m, ('127.0.0.1', P))
got = [s.recvfrom(100)[0] for _ in range(3)]
check('back-to-back datagrams keep their boundaries (3 sends -> 3 replies)', got == [b'#5 x', b'#6 yy', b'#7 zzz'], got)
s.sendto(b'', ('127.0.0.1', P))
z = s.recvfrom(100)[0]
check('a zero-length datagram is a message, not an end', z == b'#8 ', z)
s.close()
r = run('udpcli', '127.0.0.1', str(P), inp='\n')
check('udpcli: an empty line is sent as an empty datagram', r.stdout == '#9 \n', repr(r.stdout))
srv.terminate()
log = srv.communicate(timeout=5)[0]
check('udpsrv log: sender address and size per datagram',
      '127.0.0.1:' in log and '1바이트 "a"' in log and '3바이트 "ccc"' in log and '0바이트 ""' in log, log)

mute = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)   # 받기만 하고 답하지 않는 상대
mute.bind(('127.0.0.1', 0))
t = time.time()
r = run('udpcli', '127.0.0.1', str(mute.getsockname()[1]), inp='lost\n')
dt = time.time() - t
check('no reply -> udpcli gives up after about 1 s', '(1초 동안 답 없음: "lost")' in r.stdout and r.returncode == 1 and 0.9 < dt < 3,
      (r.stdout, round(dt, 2)))
check('the mute peer did get the datagram (the loss was the reply)', mute.recv(100) == b'lost')
mute.close()

# ── hdrdump: pcap 파일을 직접 만든다
MAC1, MAC2 = bytes.fromhex('ca95c840c122'), bytes.fromhex('ee3ea175c051')
IP1, IP2 = socket.inet_aton('10.14.1.10'), socket.inet_aton('10.14.2.20')

def eth(dst, src, typ, payload, pad=True):
    f = dst + src + struct.pack('>H', typ) + payload
    return f + b'\0' * (60 - len(f)) if pad and len(f) < 60 else f

def ipv4(proto, l4, ttl=64, src=IP1, dst=IP2):
    return struct.pack('>BBHHHBBH4s4s', 0x45, 0, 20 + len(l4), 1, 0x4000, ttl, proto, 0, src, dst) + l4

def tcp(sport, dport, seq, ack, flags, data=b'', opts=b''):
    off = (20 + len(opts)) // 4
    return struct.pack('>HHIIBBHHH', sport, dport, seq, ack, off << 4, flags, 64240, 0, 0) + opts + data

def udp(sport, dport, data):
    return struct.pack('>HHHH', sport, dport, 8 + len(data), 0) + data

def arp(op, smac, sip, tip):
    return struct.pack('>HHBBH', 1, 0x0800, 6, 4, op) + smac + sip + b'\0' * 6 + tip

PKTS = [
    eth(b'\xff' * 6, MAC1, 0x0806, arp(1, MAC1, IP1, socket.inet_aton('10.14.1.254'))),
    eth(MAC1, MAC2, 0x0806, arp(2, MAC2, socket.inet_aton('10.14.1.254'), IP1)),
    eth(MAC2, MAC1, 0x0800, ipv4(6, tcp(52694, 9100, 1000, 0, 0x02)), pad=False),
    eth(MAC2, MAC1, 0x0800, ipv4(6, tcp(52694, 9100, 1001, 5001, 0x18, b'hello\n', opts=b'\x01\x01\x08\x0a' + b'\0' * 8)), pad=False),
    eth(MAC1, MAC2, 0x0800, ipv4(6, tcp(9100, 52694, 5001, 1007, 0x10), ttl=63, src=IP2, dst=IP1)),   # 54 → 60바이트로 채움
    eth(MAC2, MAC1, 0x0800, ipv4(17, udp(40000, 9300, b'hi'))),
    eth(MAC2, MAC1, 0x0800, ipv4(1, b'\x08\x00\x00\x00\x00\x01\x00\x01' + b'A' * 56), pad=False),
    eth(MAC1, MAC2, 0x0800, ipv4(1, b'\x03\x03\x00\x00\x00\x00\x00\x00' + b'\0' * 28, ttl=63, src=IP2, dst=IP1)),
    eth(MAC2, MAC1, 0x0800, ipv4(6, tcp(52694, 9100, 1007, 5001, 0x11)), pad=False),
]

def pcap(path, order='<', magic=0xa1b2c3d4, link=1, pkts=PKTS, cut=0):
    b = struct.pack(order + 'IHHiIII', magic, 2, 4, 0, 0, 262144, link)
    for i, p in enumerate(pkts):
        b += struct.pack(order + 'IIII', 1796000000 + i, 0, len(p), len(p)) + p
    with open(path, 'wb') as f:
        f.write(b[:len(b) - cut] if cut else b)
    return path

r = run('hdrdump', pcap(os.path.join(TMP, 'le.pcap')))
o = r.stdout
check('hdrdump: pcap header in this machine\'s order', r.returncode == 0 and 'magic a1b2c3d4 (이 기계와 같은 순서)' in o, o[:200])
check('hdrdump: 9 records', o.count('\n#') == 9 and '#9  ' in o, o)
check('hdrdump: ARP request and reply', '요청: 10.14.1.254 는 누구? 10.14.1.10 에게 알려 줘' in o and '응답: 10.14.1.254 는 ee:3e:a1:75:c0:51' in o, o)
check('hdrdump: broadcast destination MAC', 'ca:95:c8:40:c1:22 → ff:ff:ff:ff:ff:ff  type 0x0806' in o, o)
check('hdrdump: Ethernet line is src → dst', 'ca:95:c8:40:c1:22 → ee:3e:a1:75:c0:51  type 0x0800' in o, o)
check('hdrdump: IPv4 line with ttl and protocol', '10.14.1.10 → 10.14.2.20  ttl 64  proto 6(TCP)  길이 40' in o, o)
check('hdrdump: SYN flags and numbers', '52694 → 9100  [S]  seq 1000  ack 0  win 64240' in o, o)
check('hdrdump: TCP options skipped by data offset, payload shown', '[P.]  seq 1001  ack 5001' in o and '6바이트  "hello\\n"' in o, o)
check('hdrdump: Ethernet padding is not counted as data (IP total length wins)',
      '#5  60바이트' in o and o.split('#5  60바이트')[1].split('#6')[0].count('0바이트') == 1, o)
check('hdrdump: UDP ports, length and payload', '40000 → 9300  길이 10' in o and '2바이트  "hi"' in o, o)
check('hdrdump: ICMP echo request and port unreachable',
      'type 8 code 0  echo 요청' in o and 'type 3 code 3  목적지 도달 불가' in o, o)
check('hdrdump: FIN+ACK', '[F.]' in o, o)

r = run('hdrdump', pcap(os.path.join(TMP, 'be.pcap'), order='>'))
check('hdrdump: a pcap written on the other byte order is read the same',
      '(뒤집어 읽음)' in r.stdout and r.stdout.split('\n', 1)[1] == o.split('\n', 1)[1], r.stdout[:200])
r = run('hdrdump', pcap(os.path.join(TMP, 'ns.pcap'), magic=0xa1b23c4d))
check('hdrdump: nanosecond pcap magic is accepted', r.returncode == 0 and r.stdout.count('\n#') == 9, r.stderr)
r = run('hdrdump', pcap(os.path.join(TMP, 'sll.pcap'), link=276))
check('hdrdump: non-Ethernet capture (-i any) is refused', r.returncode == 1 and 'linktype 276' in r.stderr, r.stderr)
r = run('hdrdump', pcap(os.path.join(TMP, 'cut.pcap'), cut=10))
check('hdrdump: a truncated last record is reported', r.returncode == 1 and '잘렸다' in r.stderr and '#8  ' in r.stdout, r.stderr)
r = run('hdrdump', os.path.join(HERE, 'Makefile'))
check('hdrdump: not a pcap file', r.returncode == 1 and 'pcap 파일이 아니다' in r.stderr, r.stderr)
r = run('hdrdump', os.path.join(TMP, 'none.pcap'))
r2 = run('hdrdump')
check('hdrdump: missing file 1, no argument 2', (r.returncode, r2.returncode) == (1, 2), (r.returncode, r2.returncode))

print(f'\n{PASS} passed, {FAIL} failed')
sys.exit(1 if FAIL else 0)
