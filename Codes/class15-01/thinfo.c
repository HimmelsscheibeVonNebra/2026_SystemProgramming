/* thinfo.c — 스레드는 무엇을 함께 보고 무엇을 따로 가지나
 * 사용법: ./thinfo [스레드 수] [끝나기 전에 잠들 초]          */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int global = 0;          /* 전역 변수: 프로세스에 하나뿐이다 */
static int nap;          /* 스레드가 끝나기 전에 잠들 초 */

static void show(const char *name)
{
    int local = 0;       /* 지역 변수: 부른 스레드의 스택에 놓인다 */
    printf("%-9s %5d %5d  %p  %p  %p\n", name, getpid(), gettid(),
           (void *)&global, (void *)&local, (void *)&errno);
    fflush(stdout);
}

static void *worker(void *arg)
{
    long no = (long)arg;
    char name[16];
    snprintf(name, sizeof name, "worker-%ld", no);
    pthread_setname_np(pthread_self(), name);   /* ps에 보일 이름 */
    errno = (int)no;     /* 이 스레드의 errno만 바뀐다 */
    show(name);
    sleep(nap);
    return NULL;
}

int main(int argc, char *argv[])
{
    int n = argc > 1 ? atoi(argv[1]) : 2;
    nap = argc > 2 ? atoi(argv[2]) : 0;
    if (n < 1 || n > 64) {
        fprintf(stderr, "사용법: %s [스레드 수 1-64] [초]\n", argv[0]);
        return 2;
    }
    pthread_t tid[64];
    printf("%-9s %5s %5s  %-14s  %-14s  %s\n",
           "name", "pid", "tid", "&global", "&local", "&errno");
    show("main");
    errno = 99;          /* main의 errno에 표시를 해 둔다 */
    for (long i = 0; i < n; i++) {
        int err = pthread_create(&tid[i], NULL, worker, (void *)(i + 1));
        if (err != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(err));
            return 1;
        }
        usleep(20000);   /* 줄이 차례대로 나오게 조금 쉰다 */
    }
    for (int i = 0; i < n; i++)
        pthread_join(tid[i], NULL);
    int saved = errno;
    printf("main의 errno = %d (스레드들이 바꾼 값이 아니다)\n", saved);
    return 0;
}
