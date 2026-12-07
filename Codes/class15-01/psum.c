/* psum.c — 소수 세기를 스레드 T개로 나눈다
 *   block: 범위를 미리 T등분해서 나눠 준다
 *   dyn  : 작은 묶음을 공유 카운터에서 하나씩 집어 간다
 * 사용법: ./psum block|dyn T N   ([0, N)의 소수를 센다)        */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHUNK 10000              /* dyn: 한 번에 집어 가는 수의 개수 */

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static long count_range(long from, long to)   /* [from, to)의 소수 */
{
    long c = 0;
    for (long n = from < 2 ? 2 : from; n < to; n++) {
        int prime = 1;
        for (long d = 2; d * d <= n; d++)
            if (n % d == 0) { prime = 0; break; }
        c += prime;
    }
    return c;
}

struct worker {
    long from, to;               /* block: 맡은 범위 [from, to) */
    long count, chunks;          /* 결과: 찾은 소수, 맡은 묶음 수 */
    double sec;                  /* 이 스레드가 일한 시간 */
};

static long limit;               /* [0, limit)에서 센다 */
static long next_start;          /* dyn: 다음 묶음의 시작 (공유) */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void *run_block(void *arg)
{
    struct worker *w = arg;
    double t0 = now();
    w->count = count_range(w->from, w->to);
    w->chunks = 1;
    w->sec = now() - t0;
    return NULL;
}

static void *run_dyn(void *arg)
{
    struct worker *w = arg;
    double t0 = now();
    for (;;) {
        pthread_mutex_lock(&lock);      /* 다음 묶음을 집는다 */
        long from = next_start;
        next_start += CHUNK;
        pthread_mutex_unlock(&lock);
        if (from >= limit)
            break;
        long to = from + CHUNK < limit ? from + CHUNK : limit;
        w->count += count_range(from, to);
        w->chunks++;
    }
    w->sec = now() - t0;
    return NULL;
}

int main(int argc, char *argv[])
{
    int t = argc == 4 ? atoi(argv[2]) : 0;
    if (t < 1 || t > 64 || (strcmp(argv[1], "block") != 0 &&
                            strcmp(argv[1], "dyn") != 0)) {
        fprintf(stderr, "사용법: %s block|dyn T(1-64) N\n", argv[0]);
        return 2;
    }
    int dyn = strcmp(argv[1], "dyn") == 0;
    limit = atol(argv[3]);
    struct worker w[64] = {0};
    pthread_t tid[64];
    double t0 = now();
    for (int i = 0; i < t; i++) {
        w[i].from = limit * i / t;
        w[i].to = limit * (i + 1) / t;
        pthread_create(&tid[i], NULL, dyn ? run_dyn : run_block, &w[i]);
    }
    long total = 0;
    for (int i = 0; i < t; i++) {
        pthread_join(tid[i], NULL);
        total += w[i].count;     /* join 뒤에 읽으니 잠글 필요가 없다 */
    }
    double wall = now() - t0;
    for (int i = 0; i < t; i++)
        printf("  t%d  소수 %6ld  묶음 %3ld  %.2f초\n",
               i, w[i].count, w[i].chunks, w[i].sec);
    printf("%s T=%d: 소수 %ld개, 걸린 시간 %.2f초\n",
           argv[1], t, total, wall);
    return 0;
}
