# Host unit tests for the pure core logic (Linux or macOS): make -C tests
CC ?= cc
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
CORE := ../components/core
SRCS := test_core.c $(wildcard $(CORE)/src/*.c)

all: run

build/test_core: $(SRCS) $(wildcard $(CORE)/include/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE -I$(CORE)/include $(SRCS) -o $@

run: build/test_core
	./build/test_core

clean:
	rm -rf build

.PHONY: all run clean
