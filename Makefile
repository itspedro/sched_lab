UNAME := $(shell uname -s)

ifeq ($(UNAME), Darwin)
    CC      ?= clang
    LDFLAGS  =
else
    CC      ?= gcc
    LDFLAGS  = -lm
endif

BIN_DIR = bin

CFLAGS  = -O2 -Wall -Wextra -std=c11 -pthread

TARGETS = spin bench

.PHONY: all clean

all: $(TARGETS)

spin: spin.c
	$(CC) $(CFLAGS) $< -o $(BIN_DIR)/$@ $(LDFLAGS)

bench: bench.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -f $(TARGETS)
