UNAME := $(shell uname -s)

ifeq ($(UNAME), Darwin)
    CC      ?= clang
    LDFLAGS  =
else
    CC      ?= gcc
    LDFLAGS  = -lm
endif

BIN_DIR ?= ./bin

CFLAGS  = -O2 -Wall -Wextra -std=c11 -pthread

TARGETS = $(BIN_DIR)/spin $(BIN_DIR)/bench

.PHONY: all clean

all: $(TARGETS)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/spin: spin.c | $(BIN_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(BIN_DIR)/bench: bench.c | $(BIN_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -f $(TARGETS)
