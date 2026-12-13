# Host harness: translated C + harness.c, TRACE hook on.
# PROG selects generated C (default M1 prog_single.c; M2 prog_exec.c after rerun)
CC ?= clang
CFLAGS ?= -O0 -DHOST -DTRACE -I../work -Wall -Wno-unused-variable
PROG ?= ../work/prog_exec.c
# prog_exec.c has IDLE_PC=0x9F2; for prog_single.c build with CFLAGS without -DPNICK_IDLE_BUILD
CFLAGS += -DPNICK_IDLE_BUILD
harness: harness.c $(PROG) ../work/rt.h
	$(CC) $(CFLAGS) -o harness harness.c $(PROG)
clean:
	rm -f harness
