# 15주차 1차시 예제 — 스레드 정리 (labs/class15-01)

교안 `week15-class01-v01.pptx`의 예제 8개입니다. 13주차 2차시(뮤텍스 · 조건 변수 · 세마포어)와 14주차 2차시(연결마다 스레드 · 채팅)에서 나눠 다룬 스레드를 한 번에 정리합니다. 스레드가 무엇인지, 어떻게 만들고 인자와 결과를 주고받고 끝내는지, 일을 어떻게 나누는지, 함께 쓰는 것을 어떻게 지키는지 다룹니다. 마지막에는 스레드 풀 · 시그널 · fork를 묶어 웹 서버로 마무리합니다.

| 파일 | 하는 일 |
|---|---|
| `thinfo.c` | 스레드 N개가 PID · TID와 전역 · 지역 · `errno`의 주소를 찍는다. 함께 보는 것(PID, 전역 변수)과 따로 가진 것(TID, 스택, `errno`)을 확인한다. `pthread_setname_np`로 붙인 이름이 `ps` · `/proc`에 보인다. |
| `tharg.c` | 인자 넘기기와 결과 받기. `bad`: 같은 `i`의 주소를 넷에게 넘긴다(모두 4를 읽는다). `good`: 스레드마다 자기 칸을 준다. `sum`: 범위를 넷으로 나눠 더하고, `pthread_join`으로 결과를 모은다. |
| `thend.c` | 스레드가 끝나는 다섯 가지 길: `join`(기다린다) · `exit`(누군가 `exit`를 부르면 모두 끝) · `return`(main이 return하면 모두 끝) · `pexit`(main만 `pthread_exit`) · `cancel`(`pthread_cancel`). |
| `psum.c` | `[0, N)`의 소수를 스레드 T개로 센다. `block`은 범위를 미리 T등분해 나눠 주고, `dyn`은 작은 묶음(1만 개)을 공유 카운터에서 하나씩 집어 간다. 스레드마다 일한 시간을 찍는다. |
| `deadlock.c` | 뮤텍스 A · B 둘. `bad`: 두 스레드가 반대 순서로 잡아 서로 기다리다 멈춘다(교착 상태). `order`: 같은 순서로 잡는다. `try`: `pthread_mutex_trylock`으로 실패하면 쥔 것을 놓고 물러선다. |
| `jobq.h` | 스레드 풀의 일감 큐(정수를 담는 원형 큐, 뮤텍스 하나 + 조건 변수 둘). `jq_put` · `jq_get` · `jq_stop`. `thpool`과 `thweb`이 함께 쓴다. |
| `thpool.c` | 일꾼 스레드를 미리 만들어 두고 일을 큐로 나눠 맡긴다(스레드 풀). Ctrl-C · SIGTERM은 시그널 담당 스레드가 `sigwait`로 받는다. `spawn` 모드는 비교용으로 일마다 스레드를 새로 만든다. |
| `thfork.c` | 다른 스레드가 잠금을 쥔 채로 fork하면 자식에는 fork한 스레드 하나만 있고, 잠금은 잠긴 채로 복사되어 영영 풀리지 않는다(`plain`). `atfork`는 `pthread_atfork`로 fork 직전에 잠그고 직후에 풀어 이 문제를 피한다. |
| `thweb.c` | 스레드 풀 웹 서버(HTTP/1.0, GET만). 메인 스레드는 accept한 fd를 큐에 넣기만 하고, 일꾼 N개가 요청을 처리한다. `/slow`는 1초 걸리는 요청 — 병렬로 처리되는지 확인용. Ctrl-C를 받으면 이미 받은 요청은 다 처리하고 일꾼별 처리 수를 찍고 끝난다. |
| `www/` | `thweb`이 내보내는 문서: `index.html`, `hello.txt`. |
| `slowtest.sh` | `/slow` 요청 N개를 `curl`로 동시에 보내고 걸린 시간을 찍는다: `./slowtest.sh [N=8] [포트=8080]` → `요청 N개: X.XX초`. `curl`이 필요하다. |

Linux 전용입니다: `gettid`, `pthread_setname_np`, `/proc/self/task`를 씁니다. 실습 서버나 Ubuntu 컨테이너에서 빌드하세요.

## 빌드와 검사

```bash
make            # gcc -Wall -Wextra -O2 -g -pthread
make test       # python3 test_examples.py — Linux 57개 검사 (약 20초)
make tsan       # ThreadSanitizer로 tharg를 빌드 → ./tharg_tsan bad
make clean
```

## 실행 예와 관찰할 것

```bash
./thinfo 3                        # pid는 모두 같고 tid는 다르다. &global은 같고 &local · &errno는 다르다
./thinfo 3 30 &                   # 30초 동안 살아 있게 해 두고 밖에서 본다
ps -L -o pid,lwp,nlwp,stat,comm -p $!   # LWP = 스레드 ID, NLWP = 스레드 수
ls /proc/$!/task; cat /proc/$!/task/*/comm
pmap $! | grep -E '8192K|64K'     # 스레드 스택(8192K)과 그 아래 보호 구역(64K)
strace -f -e trace=clone,clone3 ./thinfo 1   # 스레드를 만드는 시스템 호출과 플래그

./tharg bad                       # 넷 모두 "4" — 같은 변수의 주소를 넘겼다
./tharg good                      # 0 1 2 3 (순서는 그때그때 다르다)
./tharg sum 1000000               # 넷으로 나눠 더하고 join으로 모은다

./thend join | exit | return | pexit | cancel
./thend pexit & sleep 0.8; ps -L -o lwp,stat,comm -p $!   # main 스레드만 끝난(Z) 모습

./psum block 4 10000000           # 뒤쪽 범위를 맡은 스레드가 더 오래 걸린다
./psum dyn 4 10000000             # 묶음을 집어 가면 고르게 끝난다

./deadlock bad                    # 멈춘다 — 다른 터미널에서 strace -f -p PID, Ctrl-C로 끝
./deadlock order; ./deadlock try

./thpool pool 4 12 200            # 일꾼 넷이 일 12개를 나눠 한다
./thpool pool 4 40 250            # 도중에 Ctrl-C → 시그널 스레드가 큐를 비우고 끝낸다
./thpool pool 4 100000; ./thpool spawn 4 100000   # 풀과 "일마다 새 스레드"의 시간 비교

./thfork plain                    # 자식: 스레드 1개, 잠금 못 얻음 (3초 뒤)
./thfork atfork                   # 자식: 잠금 얻음

./thweb 8080 4 &                  # 포트 8080, 일꾼 4
curl -i localhost:8080/           # 200 + index.html
curl localhost:8080/hello.txt
curl -i localhost:8080/nope       # 404
./slowtest.sh 8                   # /slow 8개를 동시에: 일꾼 4개면 약 2초
kill -INT %1                      # 받은 요청을 다 처리하고 일꾼별 처리 수를 찍는다
./thweb 8080 1 & sleep 0.3        # 일꾼 1개로 다시 띄운다
./slowtest.sh 8                   # 하나씩 차례로: 약 8초 (끝나면 kill -INT %1)
```

`curl`이 없으면 `sudo apt install curl`로 설치하거나, 브라우저 · `python3 -c "import urllib.request as u; print(u.urlopen('http://localhost:8080/').read().decode())"`를 씁니다.

## 오늘 잰 값 (Ubuntu 24.04 aarch64 Docker 컨테이너, gcc 13.3, glibc 2.39, vCPU 10개)

- `psum`, N = 10,000,000 → 소수 664,579개.
  - `block`: T=1 1.55초, T=4 0.53초. 스레드별 일한 시간은 0.24 · 0.38 · 0.47 · 0.53초입니다. 뒤 범위일수록 수가 커서 나눗셈을 더 많이 합니다.
  - `dyn`: T=4 0.41초(넷 모두 0.41초), T=8 0.24초.
  - 세 번씩 잰 가운데 값(교안의 막대그래프): block 1.51 · 0.95 · 0.52 · 0.29 · 0.25초, dyn 1.52 · 0.77 · 0.40 · 0.20 · 0.20초(T = 1 · 2 · 4 · 8 · 10).
- `thpool`, 빈 일 100,000개, 일꾼 4개:
  - `pool`: 약 2.0초. 만든 스레드는 5개(일꾼 4 + 시그널 담당 1)입니다.
  - `spawn`: 약 4.2–4.5초. 만든 스레드는 100,000개입니다.
- `thweb`에 `/slow`(1초짜리) 8개를 동시에 보냈을 때(`./slowtest.sh 8`): 일꾼 1개 8.04초, 4개 2.02초, 8개 1.02초.
- `strace`로 본 스레드 생성: Docker의 기본 seccomp 설정이 `clone3`을 막아 `ENOSYS`를 돌려줍니다. 그래서 glibc가 `clone`으로 다시 부릅니다. 컨테이너 밖 Ubuntu 24.04에서는 `clone3`이 바로 성공할 것입니다(오늘은 재지 못했으니 실습 서버에서 같은 명령으로 확인해 보세요).
  - 스레드: `CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|CLONE_SYSVSEM|CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_CLEARTID`
  - fork: `clone(CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID|SIGCHLD)`
- 스레드 스택: `pmap`에서 스레드마다 `8192K rw---` 매핑 하나와 그 아래 `64K -----` 보호 구역(guard)이 보입니다. 보호 구역은 넘쳐 쓰면 바로 SIGSEGV가 나게 하는 접근 금지 영역이고, aarch64의 glibc는 이를 64K로 잡습니다. 8192K는 `ulimit -s`(8192 KiB)에서 온 크기입니다.

## 실습 과제

1. **/stats** — `thweb`에 `GET /stats`를 더해 일꾼별 처리 수와 지금 큐에 든 수를 text로 돌려준다. 일꾼별 처리 수는 여러 스레드가 함께 쓰는 공유 배열이므로, 잠그거나 `atomic`(`<stdatomic.h>`)으로 지킨다.
2. **묶음 크기 실험** — `psum dyn`의 `CHUNK`를 1 · 100 · 10000 · 1000000으로 바꿔 T=8 시간을 재고, 뮤텍스 대신 `atomic_fetch_add`로 바꿔 다시 잰다. 표와 해석 세 줄.
3. **가득 찬 큐(도전)** — `jq_tryput`을 만들어 큐가 가득 차면 메인이 기다리지 않고 바로 `503 Service Unavailable`을 보내고 닫게 한다. 일꾼 1개로 `/slow` 20개를 동시에 보내 몇 개가 503을 받는지 확인한다.

제출: 소스, Makefile, 실행 기록 `lab.txt`, 과제마다 "무엇을 바꿨고 무엇을 확인했나" 세 줄.
