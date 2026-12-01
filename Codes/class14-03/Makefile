CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
PROGS   = netcalc udpsrv udpcli hdrdump

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

test: all
	python3 test_examples.py

clean:
	rm -f $(PROGS) *.pcap
