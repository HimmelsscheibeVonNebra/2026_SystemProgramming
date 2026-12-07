/* jobq.h — 스레드 풀의 일감 큐: 정수(일 번호 · fd)를 담는 원형 큐
 * 뮤텍스 하나 + 조건 변수 둘 (13주차 2차시 thqueue와 같은 틀)     */
#ifndef JOBQ_H
#define JOBQ_H
#include <pthread.h>

#define QSIZE 8                     /* 큐의 칸 수 */

struct jobq {
    pthread_mutex_t lock;
    pthread_cond_t not_empty, not_full;
    int q[QSIZE], head, count;      /* 맨 앞 위치, 든 개수 */
    int stop;                       /* 1이면 더 넣지 않는다 */
};
#define JOBQ_INIT {.lock = PTHREAD_MUTEX_INITIALIZER,           \
                   .not_empty = PTHREAD_COND_INITIALIZER,       \
                   .not_full = PTHREAD_COND_INITIALIZER}

static int jq_put(struct jobq *jq, int v)   /* 넣는다. 멈췄으면 0 */
{
    pthread_mutex_lock(&jq->lock);
    while (jq->count == QSIZE && !jq->stop)
        pthread_cond_wait(&jq->not_full, &jq->lock);
    int ok = !jq->stop;
    if (ok) {
        jq->q[(jq->head + jq->count) % QSIZE] = v;
        jq->count++;
        pthread_cond_signal(&jq->not_empty);
    }
    pthread_mutex_unlock(&jq->lock);
    return ok;
}

static int jq_get(struct jobq *jq)          /* 꺼낸다. 끝이면 -1 */
{
    pthread_mutex_lock(&jq->lock);
    while (jq->count == 0 && !jq->stop)
        pthread_cond_wait(&jq->not_empty, &jq->lock);
    int v = -1;                     /* 비었고 멈췄으면 끝 */
    if (jq->count > 0) {
        v = jq->q[jq->head];
        jq->head = (jq->head + 1) % QSIZE;
        jq->count--;
        pthread_cond_signal(&jq->not_full);
    }
    pthread_mutex_unlock(&jq->lock);
    return v;
}

/* 멈춘다. discard면 남은 것을 버리고 그 수를 돌려준다 */
static int jq_stop(struct jobq *jq, int discard)
{
    pthread_mutex_lock(&jq->lock);
    int dropped = discard ? jq->count : 0;
    if (discard)
        jq->count = 0;
    jq->stop = 1;
    pthread_cond_broadcast(&jq->not_empty);  /* 잠든 쪽을 모두 깨운다 */
    pthread_cond_broadcast(&jq->not_full);
    pthread_mutex_unlock(&jq->lock);
    return dropped;
}
#endif
