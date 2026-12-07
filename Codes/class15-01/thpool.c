/* thpool.c — 일꾼 스레드를 미리 만들어 두고 일을 큐로 나눠 맡긴다.
 * Ctrl-C(SIGINT)·SIGTERM은 시그널 담당 스레드가 sigwait로 받는다.
 * 사용법: ./thpool pool|spawn 일꾼수 일수 [일 하나의 ms]       */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "jobq.h"

static struct jobq jq = JOBQ_INIT;
static int work_ms;                 /* 일 하나에 걸리는 시간 */

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void *worker(void *arg)      /* 꺼내고, 일하고, 또 꺼낸다 */
{
    long no = (long)arg, done = 0;
    int job;
    while ((job = jq_get(&jq)) >= 0) {
        usleep(work_ms * 1000);     /* 일을 한다 */
        done++;
        if (work_ms > 0)
            printf("  [w%ld] 일 %d 끝\n", no, job);
    }
    return (void *)done;            /* 끝낸 수는 join으로 모은다 */
}

static void *sig_main(void *arg)    /* 시그널 담당: 오면 멈춘다 */
{
    sigset_t *set = arg;
    int sig;
    sigwait(set, &sig);             /* 막아 둔 시그널을 여기서 받는다 */
    int dropped = jq_stop(&jq, 1);  /* 보통 스레드라 잠금도 printf도 된다 */
    printf("[시그널 스레드] %s → 새 일 그만, 큐의 %d개 버림\n",
           strsignal(sig), dropped);
    return NULL;
}

static void *one_job(void *arg)     /* spawn: 일 하나 = 스레드 하나 */
{
    (void)arg;
    usleep(work_ms * 1000);
    return NULL;
}

int main(int argc, char *argv[])
{
    int nw = argc > 3 ? atoi(argv[2]) : 0, nj = argc > 3 ? atoi(argv[3]) : 0;
    if (nw < 1 || nw > 64 || nj < 0 || (strcmp(argv[1], "pool") != 0 &&
                                        strcmp(argv[1], "spawn") != 0)) {
        fprintf(stderr, "사용법: %s pool|spawn 일꾼수(1-64) 일수 [ms]\n",
                argv[0]);
        return 2;
    }
    work_ms = argc > 4 ? atoi(argv[4]) : 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    pthread_t w[64];
    double t0 = now();
    if (strcmp(argv[1], "spawn") == 0) {      /* 비교: 일마다 새 스레드 */
        for (int j = 0; j < nj; j += nw) {
            int m = nj - j < nw ? nj - j : nw;
            for (int k = 0; k < m; k++)
                pthread_create(&w[k], NULL, one_job, NULL);
            for (int k = 0; k < m; k++)
                pthread_join(w[k], NULL);
        }
        printf("spawn: 일꾼 %d, 일 %d개, 스레드 %d개 만듦, %.3f초\n",
               nw, nj, nj, now() - t0);
        return 0;
    }
    sigset_t set;                   /* ① 스레드를 만들기 전에 막는다 */
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    pthread_t st;                   /* ② 시그널 담당 스레드 */
    pthread_create(&st, NULL, sig_main, &set);
    pthread_detach(st);
    for (long i = 0; i < nw; i++)   /* ③ 일꾼 (막힌 마스크를 물려받는다) */
        pthread_create(&w[i], NULL, worker, (void *)(i + 1));
    int sent = 0;                   /* ④ 일을 넣는다. 멈추면 0이 온다 */
    while (sent < nj && jq_put(&jq, sent))
        sent++;
    jq_stop(&jq, 0);                /* ⑤ 다 넣었다: 남은 일은 하고 끝 */
    long done = 0;
    for (int i = 0; i < nw; i++) {
        void *ret;
        pthread_join(w[i], &ret);
        done += (long)ret;
    }
    printf("pool: 일꾼 %d, 넣은 일 %d, 끝낸 일 %ld, 스레드 %d개 만듦, "
           "%.3f초\n", nw, sent, done, nw + 1, now() - t0);
    return 0;
}
