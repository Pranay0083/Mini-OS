# ══════════════════════════════════════════════════════════════════════
#  Mini OS — Makefile
#  A simulated command-line OS in C (runs as a normal user program)
#
#  Structure:
#    main.c     → Entry point (clean bootstrap)
#    shell.c    → Shell REPL loop and commands
#    memory.c   → Virtual heap allocator
#    string.c   → String parser (strlen, strcpy, strcmp, split, itoa)
#    keyboard.c → Keyboard input handler
#    screen.c   → Screen output layer (print, clear)
#    math.c     → Arithmetic engine
#    vfs.c      → In-memory file system
#    scheduler.c→ Task table
# ══════════════════════════════════════════════════════════════════════

# cc is clang on macOS and gcc on most Linux systems; override with `make CC=gcc`.
CC ?= cc
CFLAGS = -Wall -Wextra -Werror -std=c99

SRC = src/main.c src/shell.c src/memory.c src/math.c src/string.c src/screen.c src/keyboard.c src/vfs.c src/scheduler.c

TARGET = mini_os

.PHONY: all run test clean

all:
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

# Build and start the shell in one step
run: all
	./$(TARGET)

# Tests
TESTS = test_memory test_math test_string test_shell test_vfs test_scheduler test_dispatch

test: $(TESTS)
	@echo ""
	@echo "Running all tests..."
	@echo ""
	@./test_memory
	@echo ""
	@./test_math
	@echo ""
	@./test_string
	@echo ""
	@./test_shell
	@echo ""
	@./test_vfs
	@echo ""
	@./test_scheduler
	@echo ""
	@./test_dispatch
	@echo ""
	@echo "All tests completed."

test_memory: tests/test_memory.c src/memory.c
	$(CC) $(CFLAGS) -o $@ $^

test_math: tests/test_math.c src/math.c
	$(CC) $(CFLAGS) -o $@ $^

test_string: tests/test_string.c src/string.c
	$(CC) $(CFLAGS) -o $@ $^

test_shell: tests/test_shell.c src/memory.c src/math.c src/string.c src/screen.c
	$(CC) $(CFLAGS) -o $@ $^

test_vfs: tests/test_vfs.c src/vfs.c src/memory.c src/string.c src/screen.c | tests/test_util.h
	$(CC) $(CFLAGS) -o $@ $^

test_scheduler: tests/test_scheduler.c src/scheduler.c src/string.c src/screen.c | tests/test_util.h
	$(CC) $(CFLAGS) -o $@ $^

test_dispatch: tests/test_dispatch.c $(filter-out src/main.c,$(SRC)) | tests/test_util.h
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(TARGET) $(TESTS)