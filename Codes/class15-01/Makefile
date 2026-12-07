CC = gcc
CFLAGS = -Wall -Wextra -O2 -g -pthread
PROGS = thinfo tharg thend psum deadlock thpool thfork thweb

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

thpool thweb: jobq.h

# ThreadSanitizer로 데이터 경쟁을 찾는다 (넓게 보기)
tsan: tharg_tsan
tharg_tsan: tharg.c
	$(CC) -Wall -O1 -g -pthread -fsanitize=thread -o $@ $<

test: all
	python3 test_examples.py

clean:
	rm -f $(PROGS) tharg_tsan

.PHONY: all test clean tsan
