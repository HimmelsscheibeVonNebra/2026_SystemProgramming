/* tharg.c — 스레드에 인자를 넘기고, 결과를 돌려받는다
 * 사용법: ./tharg bad | good | sum [N]                         */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NT 4

static void *greet(void *arg)
{
    usleep(1000);              /* 스레드가 조금 늦게 출발했다고 하자 */
    int no = *(int *)arg;      /* 받은 주소에서 '지금' 값을 읽는다 */
    printf("  스레드가 받은 번호: %d\n", no);
    return NULL;
}

struct part {                  /* 스레드 하나의 몫: 입력과 결과 */
    long from, to;             /* 입력: from..to를 더한다 */
    long sum;                  /* 결과: 여기에 쓴다 */
};

static void *add_range(void *arg)
{
    struct part *p = arg;
    long s = 0;
    for (long i = p->from; i <= p->to; i++)
        s += i;
    p->sum = s;
    return p;                  /* join이 이 주소를 받는다 */
}

int main(int argc, char *argv[])
{
    const char *mode = argc > 1 ? argv[1] : "good";
    pthread_t t[NT];
    if (strcmp(mode, "bad") == 0) {            /* 같은 i의 주소를 넷에게 */
        int i;
        for (i = 0; i < NT; i++)
            pthread_create(&t[i], NULL, greet, &i);
        for (int k = 0; k < NT; k++)
            pthread_join(t[k], NULL);
    } else if (strcmp(mode, "good") == 0) {    /* 스레드마다 자기 칸 */
        int no[NT];
        for (int i = 0; i < NT; i++) {
            no[i] = i;
            pthread_create(&t[i], NULL, greet, &no[i]);
        }
        for (int i = 0; i < NT; i++)
            pthread_join(t[i], NULL);
    } else if (strcmp(mode, "sum") == 0) {     /* 나눠 더하고 모은다 */
        long n = argc > 2 ? atol(argv[2]) : 1000000;
        struct part part[NT];
        for (int i = 0; i < NT; i++) {
            part[i].from = n * i / NT + 1;
            part[i].to = n * (i + 1) / NT;
            pthread_create(&t[i], NULL, add_range, &part[i]);
        }
        long total = 0;
        for (int i = 0; i < NT; i++) {
            void *ret;
            pthread_join(t[i], &ret);          /* 스레드가 return한 값 */
            struct part *p = ret;
            printf("  %7ld..%-7ld 합 %ld\n", p->from, p->to, p->sum);
            total += p->sum;
        }
        printf("모두 더하면 %ld (공식 n(n+1)/2 = %ld)\n",
               total, n * (n + 1) / 2);
    } else {
        fprintf(stderr, "사용법: %s bad | good | sum [N]\n", argv[0]);
        return 2;
    }
    return 0;
}
