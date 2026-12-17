# Host tests of the unchanged firmware sources (C99). Run: make
LIB=../lib/vkmq
SRC=$(LIB)/vkmq_core.c $(LIB)/vkmq_a.c $(LIB)/vkmq_b.c
all: host_test host_campaign host_mc host_fi host_slow
	./host_test
	./host_fi > ../../results/fault_injection.txt
	./host_slow > ../../results/slow_clock_campaign.txt
	./host_campaign > ../../results/clock_campaign.txt
	./host_mc > ../../results/firmware_monte_carlo.txt
host_test: host_test.c $(SRC)
	cc -std=c99 -Wall -Wextra -O1 -I$(LIB) host_test.c $(SRC) -o $@
host_campaign: host_campaign.c $(SRC)
	cc -std=c99 -O2 -I$(LIB) host_campaign.c $(SRC) -o $@
host_mc: host_mc.c $(SRC)
	cc -std=c99 -O2 -I$(LIB) host_mc.c $(SRC) -o $@
host_fi: host_fi.c $(SRC)
	cc -std=c99 -O2 -I$(LIB) host_fi.c $(SRC) -o $@
host_slow: host_slow.c $(SRC)
	cc -std=c99 -O2 -I$(LIB) host_slow.c $(SRC) -o $@
clean:
	rm -f host_test host_campaign host_mc host_fi host_slow
