/* deadlock.c — 잠금 둘을 반대 순서로 잡으면 서로 기다리다 멈춘다
 * 사용법: ./deadlock bad | order | try                           */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static pthread_mutex_t A = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t B = PTHREAD_MUTEX_INITIALIZER;
static const char *mode;

struct plan {                  /* 누가 어떤 순서로 잡나 */
    const char *who, *n1, *n2;
    pthread_mutex_t *first, *second;
    int backoff_ms;            /* try: 물러설 때 쉬는 시간 */
};

static void *both(void *arg)
{
    struct plan *p = arg;
    pthread_mutex_lock(p->first);
    printf("%s: %s 잠금\n", p->who, p->n1);
    usleep(100000);            /* 상대가 다른 하나를 잡을 틈 */
    if (strcmp(mode, "try") == 0) {
        while (pthread_mutex_trylock(p->second) == EBUSY) {
            printf("%s: %s가 잠겨 있다 → %s를 놓고 물러선다\n",
                   p->who, p->n2, p->n1);
            pthread_mutex_unlock(p->first);
            usleep(p->backoff_ms * 1000);
            pthread_mutex_lock(p->first);
        }
    } else {
        printf("%s: %s를 기다린다\n", p->who, p->n2);
        pthread_mutex_lock(p->second);
    }
    printf("%s: %s · %s 둘 다 잡았다 → 일하고 푼다\n",
           p->who, p->n1, p->n2);
    pthread_mutex_unlock(p->second);
    pthread_mutex_unlock(p->first);
    return NULL;
}

int main(int argc, char *argv[])
{
    mode = argc > 1 ? argv[1] : "bad";
    if (strcmp(mode, "bad") && strcmp(mode, "order") && strcmp(mode, "try")) {
        fprintf(stderr, "사용법: %s bad | order | try\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);  /* 파이프로 보내도 줄마다 내보낸다 */
    struct plan p1 = {"t1", "A", "B", &A, &B, 30};
    struct plan p2 = {"t2", "B", "A", &B, &A, 70};      /* 반대 순서 */
    if (strcmp(mode, "order") == 0)
        p2 = (struct plan){"t2", "A", "B", &A, &B, 70}; /* 같은 순서 */
    pthread_t t1, t2;
    pthread_create(&t1, NULL, both, &p1);
    pthread_create(&t2, NULL, both, &p2);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    printf("main: 둘 다 끝났다\n");
    return 0;
}
