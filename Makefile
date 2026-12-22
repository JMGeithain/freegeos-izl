# IZL 3 - Kern und Kommandozeilen-Host fuer Linux/WSL
CC ?= gcc
CFLAGS ?= -std=c89 -pedantic -Wall -Wextra -O2 -g
CORE = core/izl_run.c core/izl_expr.c core/izl_func.c core/izl_util.c core/izl_izt.c

all: build/izlhost

build/izlhost: $(CORE) core/izl.h core/izl_int.h host/izlhost.c
	@mkdir -p build
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200112L -o $@ $(CORE) host/izlhost.c -lm

test: build/izlhost
	sh tests/run_tests.sh

clean:
	rm -rf build

.PHONY: all test clean
