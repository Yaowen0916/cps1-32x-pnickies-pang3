# Host harness: translated C + harness.c, TRACE hook on.
# prog_exec.c has IDLE_PC=0x2091C (flow entry returns, R_ resume executes).
CC ?= clang
CFLAGS ?= -O1 -DHOST -DTRACE -I../work -Wall -Wno-unused-variable
PROG ?= ../work/prog_exec.c
harness: harness.c $(PROG) ../work/rt.h
	$(CC) $(CFLAGS) -o harness harness.c $(PROG)
clean:
	rm -f harness
