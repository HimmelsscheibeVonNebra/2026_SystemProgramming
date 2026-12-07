#!/bin/bash
# slowtest.sh — /slow 요청 N개를 동시에 보내고 걸린 시간을 잰다
# 사용법: ./slowtest.sh [N=8] [포트=8080]
n=${1:-8}
port=${2:-8080}
start=$(date +%s.%N)
for i in $(seq "$n"); do
    curl -s "localhost:$port/slow" &      # 동시에 보낸다
done
wait                                      # 응답이 모두 올 때까지
end=$(date +%s.%N)
awk -v s="$start" -v e="$end" -v n="$n" \
    'BEGIN { printf "요청 %d개: %.2f초\n", n, e - s }'
