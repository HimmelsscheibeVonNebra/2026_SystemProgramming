/* netcalc.c — IPv4 주소와 프리픽스로 네트워크를 계산한다
 * 사용: ./netcalc 주소/프리픽스 [상대주소]
 *   예: ./netcalc 10.14.1.10/24 10.14.2.20 */
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 32비트를 8비트씩 점으로 끊어 0과 1로 찍는다 (a는 호스트 순서) */
static void bits(uint32_t a)
{
    for (int i = 31; i >= 0; i--) {
        putchar((a >> i) & 1 ? '1' : '0');
        if (i % 8 == 0 && i > 0)
            putchar('.');
    }
}

/* 이름표, 점 표기, 비트를 한 줄에 */
static void show(const char *label, uint32_t a)
{
    struct in_addr in = { .s_addr = htonl(a) };   /* 호스트 → 네트워크 */
    char s[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &in, s, sizeof s);
    printf("%s %-15s  ", label, s);
    bits(a);
    putchar('\n');
}

/* "10.14.1.10" → 호스트 순서의 32비트 정수 */
static int parse(const char *s, uint32_t *a)
{
    struct in_addr in;
    if (inet_pton(AF_INET, s, &in) != 1)
        return -1;
    *a = ntohl(in.s_addr);                         /* 네트워크 → 호스트 */
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "사용: %s 주소/프리픽스 [상대주소]\n", argv[0]);
        return 2;
    }
    char buf[64];
    snprintf(buf, sizeof buf, "%s", argv[1]);
    char *slash = strchr(buf, '/');
    int prefix = slash ? atoi(slash + 1) : 32;
    if (slash)
        *slash = '\0';

    uint32_t addr;
    if (parse(buf, &addr) < 0 || prefix < 0 || prefix > 32) {
        fprintf(stderr, "netcalc: 잘못된 주소: %s\n", argv[1]);
        return 1;
    }
    uint32_t mask = prefix ? 0xFFFFFFFFu << (32 - prefix) : 0;
    uint32_t net = addr & mask;                    /* 네트워크 부분만 */
    uint32_t bcast = net | ~mask;                  /* 호스트 부분을 모두 1 */

    show("주소        ", addr);
    show("마스크      ", mask);
    show("네트워크    ", net);
    show("브로드캐스트", bcast);
    if (prefix <= 30) {
        uint64_t n = (1ull << (32 - prefix)) - 2;  /* 네트워크 · 브로드캐스트 뺌 */
        printf("호스트       %llu개 (호스트 부분 %d비트)\n",
               (unsigned long long)n, 32 - prefix);
    }

    struct in_addr in;
    inet_pton(AF_INET, buf, &in);
    const unsigned char *m = (const unsigned char *)&in.s_addr;
    printf("바이트 순서  메모리 %02x %02x %02x %02x · s_addr 0x%08x"
           " · ntohl 0x%08x\n", m[0], m[1], m[2], m[3], in.s_addr, addr);

    if (argc > 2) {
        uint32_t other;
        if (parse(argv[2], &other) < 0) {
            fprintf(stderr, "netcalc: 잘못된 주소: %s\n", argv[2]);
            return 1;
        }
        show("상대        ", other);
        if ((other & mask) == net)
            printf("→ 같은 네트워크: 직접 보낸다 (ARP로 상대의 MAC을 묻는다)\n");
        else
            printf("→ 다른 네트워크: 게이트웨이(라우터)에게 맡긴다\n");
    }
    return 0;
}
