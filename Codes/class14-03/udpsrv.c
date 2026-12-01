/* udpsrv.c — UDP 메아리 서버: 데이터그램마다 번호를 붙여 돌려준다
 * 사용: ./udpsrv [PORT]   (기본 9300)
 * 연결도 accept도 없다. 소켓 하나로 모든 클라이언트를 받는다. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    int port = argc > 1 ? atoi(argv[1]) : 9300;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);       /* 데이터그램 소켓 */
    if (fd < 0) { perror("socket"); return 1; }

    struct sockaddr_in me = { .sin_family = AF_INET,
                              .sin_port = htons(port),
                              .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(fd, (struct sockaddr *)&me, sizeof me) < 0) {
        perror("bind");
        return 1;
    }
    printf("[udpsrv %d] UDP 포트 %d — listen도 accept도 없다\n", getpid(), port);
    fflush(stdout);

    for (long n = 1;; n++) {
        char buf[2048], out[2100];
        struct sockaddr_in peer;                   /* 보낸 사람이 여기 채워진다 */
        socklen_t plen = sizeof peer;
        ssize_t r = recvfrom(fd, buf, sizeof buf - 1, 0,
                             (struct sockaddr *)&peer, &plen);
        if (r < 0) { perror("recvfrom"); continue; }
        buf[r] = '\0';

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof ip);
        printf("[udpsrv] #%ld  %s:%d 에서 %zd바이트 \"%s\"\n",
               n, ip, ntohs(peer.sin_port), r, buf);
        fflush(stdout);

        int len = snprintf(out, sizeof out, "#%ld %s", n, buf);
        if (sendto(fd, out, len, 0, (struct sockaddr *)&peer, plen) < 0)
            perror("sendto");                      /* 받은 주소로 그대로 답한다 */
    }
}
