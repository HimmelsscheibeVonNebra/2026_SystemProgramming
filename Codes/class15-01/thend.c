/* thend.c — 스레드가 끝나는 다섯 가지 길
 * 사용법: ./thend join | exit | return | pexit | cancel        */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void say(const char *msg)
{
    printf("%s\n", msg);
    fflush(stdout);
}

static void *ticker(void *arg)        /* 0.3초마다 한 번, 다섯 번 센다 */
{
    (void)arg;
    for (int i = 1; i <= 5; i++) {
        printf("  [일꾼] %d\n", i);
        fflush(stdout);
        usleep(300000);               /* 취소 요청은 여기서 받아들인다 */
    }
    say("  [일꾼] 다 셌다 — return");
    return (void *)"다 셌다";
}

static void *quitter(void *arg)       /* 0.7초 뒤에 exit를 부른다 */
{
    (void)arg;
    usleep(700000);
    say("  [다른 스레드] exit(0)");
    exit(0);
}

int main(int argc, char *argv[])
{
    const char *m = argc > 1 ? argv[1] : "join";
    pthread_t w, q;
    void *ret;
    pthread_create(&w, NULL, ticker, NULL);
    if (strcmp(m, "join") == 0) {             /* ① 끝날 때까지 기다린다 */
        pthread_join(w, &ret);
        printf("main: join이 받은 값 \"%s\"\n", (char *)ret);
    } else if (strcmp(m, "exit") == 0) {      /* ② 누군가 exit를 부른다 */
        pthread_create(&q, NULL, quitter, NULL);
        pthread_join(w, NULL);
        say("main: 이 줄은 찍히지 않는다");
    } else if (strcmp(m, "return") == 0) {    /* ③ main이 먼저 return */
        usleep(500000);
        say("main: return — 프로세스가 끝난다");
        return 0;
    } else if (strcmp(m, "pexit") == 0) {     /* ④ main만 pthread_exit */
        usleep(500000);
        say("main: pthread_exit — main 스레드만 끝난다");
        pthread_exit(NULL);
    } else if (strcmp(m, "cancel") == 0) {    /* ⑤ 밖에서 취소한다 */
        usleep(500000);
        say("main: pthread_cancel");
        pthread_cancel(w);
        pthread_join(w, &ret);
        say(ret == PTHREAD_CANCELED ? "main: join이 받은 값 "
            "PTHREAD_CANCELED" : "main: ?");
    } else {
        fprintf(stderr, "사용법: %s join|exit|return|pexit|cancel\n",
                argv[0]);
        return 2;
    }
    return 0;
}
