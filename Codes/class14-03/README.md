# 14주차 3차시(보충) 실습 — 네트워크 기초 (labs/class14-03)

교안 `week14-class03-v01.pptx`의 예제 3개(실행 파일 4개)입니다. 소켓 아래에서 일어나는 일(계층 · 주소 · 경로 · UDP와 TCP)을 코드와 도구로 확인합니다.

| 파일 | 부 | 하는 일 |
|---|---|---|
| `netcalc.c` | 2부 | `./netcalc 주소/프리픽스 [상대주소]` — 마스크 · 네트워크 · 브로드캐스트를 비트로 보이고, 상대가 같은 네트워크인지 판정한다. 바이트 순서(메모리 · `s_addr` · `ntohl`)도 찍는다. |
| `udpsrv.c` | 3부 | `./udpsrv [PORT]` — UDP 메아리 서버(기본 9300). listen · accept 없이 소켓 하나로 받고, 데이터그램마다 번호를 붙여 보낸 주소로 돌려준다. |
| `udpcli.c` | 3부 | `./udpcli [HOST [PORT]]` — 표준 입력의 한 줄을 데이터그램 하나로 보내고 답을 1초까지 기다린다. 답 없음 · ICMP 오류(refused)를 구별해 찍는다. |
| `hdrdump.c` | 4부 | `./hdrdump FILE.pcap` — `tcpdump -w`로 저장한 pcap 파일을 읽어 이더넷 · IPv4 · TCP/UDP/ICMP · ARP 머리를 계층마다 풀어 찍는다. 파일 머리는 기록한 기계의 순서, 패킷 머리는 네트워크 순서. |
| `test_examples.py` | — | 자동 검사 38개. hdrdump용 pcap은 스크립트가 직접 만든다(tcpdump · root 불필요). |

```sh
make            # gcc -Wall -Wextra -O2 -g
make test       # python3 test_examples.py — Linux · macOS 모두 38 passed
```

## 실습 네트워크 (교안 4쪽)

서브넷 둘과 라우터 하나를 Docker로 만든다. 이미지는 tcpdump · iproute2 · iputils-ping · tracepath · iptables · sudo · gcc가 있는 Ubuntu 24.04면 된다(교안에서는 `w14img`).

```sh
docker network create --subnet 10.14.1.0/24 --gateway 10.14.1.1 -o com.docker.network.driver.mtu=1500 w14a
docker network create --subnet 10.14.2.0/24 --gateway 10.14.2.1 -o com.docker.network.driver.mtu=1500 w14b
docker run -d --init --name w14r  --hostname router     --cap-add NET_ADMIN --sysctl net.ipv4.ip_forward=1 --network w14a --ip 10.14.1.254 w14img sleep infinity
docker network connect --ip 10.14.2.254 w14b w14r
docker run -d --init --name w14n1 --hostname ubuntu2404 --cap-add NET_ADMIN --network w14a --ip 10.14.1.10 w14img sleep infinity
docker run -d --init --name w14n2 --hostname peer       --cap-add NET_ADMIN --network w14b --ip 10.14.2.20 w14img sleep infinity
docker exec -u 0 w14n1 ip route add 10.14.2.0/24 via 10.14.1.254
docker exec -u 0 w14n2 ip route add 10.14.1.0/24 via 10.14.2.254
# 세 컨테이너의 /etc/hosts에: 10.14.1.10 ubuntu2404 · 10.14.2.20 peer · 10.14.1.254 router
```

확인: `docker exec w14n1 ping -c1 10.14.2.20` → `ttl=63`, `tracepath -n 10.14.2.20` → 2 hops, pmtu 1500.

Docker Desktop의 기본 브리지는 MTU가 65535라서 MTU 1500짜리 네트워크를 따로 만들었다. 실습 서버에서 sudo를 쓸 수 있으면 컨테이너 없이 같은 명령(tcpdump · ip · ss)을 그대로 쓸 수 있다. 다만 서브넷이 하나면 router 양쪽 비교(2부 · 4부)는 할 수 없다.

## 예제별 실행

```sh
# ① netcalc (어디서나)
./netcalc 10.14.1.10/24 10.14.2.20     # → 다른 네트워크: 게이트웨이(라우터)에게
./netcalc 10.14.1.10/16 10.14.2.20     # → 같은 네트워크: 직접

# ② udpsrv · udpcli
peer$ ./udpsrv
ubuntu2404$ printf 'hello\nsecond line\nthree\n' | ./udpcli peer
ubuntu2404$ echo x | ./udpcli peer 9399          # 닫힌 포트 → recv: Connection refused (ICMP)
ubuntu2404$ echo lost | ./udpcli 10.14.2.99      # 없는 호스트 → 1초 뒤 "답 없음"

# ③ hdrdump (2차시 echosrv · echocli의 연결을 잡아서 읽는다)
peer$ ../class14-02/echosrv
ubuntu2404$ sudo tcpdump -i eth0 -w tcp.pcap -c10 'tcp port 9100' &
ubuntu2404$ echo hello | ../class14-02/echocli peer
ubuntu2404$ ./hdrdump tcp.pcap
router$ for i in eth0 eth1; do sudo tcpdump -i $i -w $i.pcap -c1 'icmp[0]=8' & done   # 그리고 ubuntu2404에서 ping -c1 peer
router$ wait; ./hdrdump eth0.pcap; ./hdrdump eth1.pcap   # MAC 넷이 다르고 ttl 64 → 63
```

재전송 관찰(교안 3부): router에서 `sudo iptables -I FORWARD -d 10.14.2.20 -j DROP` → ubuntu2404에서 연결 중인 echocli가 한 줄을 보내면 `tcpdump -ttttt`에 같은 seq가 간격을 두 배씩 늘리며 다시 나간다 → `sudo iptables -D FORWARD -d 10.14.2.20 -j DROP`.

`-i any`로 잡은 파일은 linktype이 276(LINUX_SLL2)이라 hdrdump가 거절한다. 인터페이스를 `-i eth0`처럼 지정한다. Wireshark의 기본 저장 형식(pcapng)도 읽지 않는다.

## 실습 과제

1. **경로 표 흉내** — `./netcalc 10.14.2.20 0.0.0.0/0 10.14.1.0/24 10.14.2.0/24`처럼 받는 주소 하나와 경로 여러 줄을 받아, 맞는 줄을 모두 찍고 가장 긴 프리픽스 줄을 고른다. `ip route get`의 답과 비교한다.
2. **UDP에 재전송 넣기** — udpcli가 1초 안에 답을 못 받으면 같은 줄을 최대 3번 다시 보낸다. 데이터그램 앞에 번호를 붙여 늦게 온 옛 답을 새 답으로 착각하지 않게 한다. router에서 iptables로 버리며 확인하고, "TCP의 무엇을 다시 만들었나"를 세 줄로 적는다.
3. **TCP 옵션 풀기** — hdrdump가 TCP 옵션(kind 2 MSS · 3 창 배율 · 8 시각 기록 · 1 NOP · 0 끝)을 풀어 찍게 한다. SYN에서 mss 1460 · wscale 10이 나오는지 `tcpdump -v`와 비교한다.

제출: 소스, Makefile, 실행 기록 `lab.txt`, 과제마다 "무엇을 바꿨고 무엇을 확인했나" 세 줄.
