# Mini OS

A simulated command-line OS in C with a shell, an in-memory file system, a custom heap allocator and a task table.

[![CI](https://github.com/Pranay0083/Mini-OS/actions/workflows/ci.yml/badge.svg)](https://github.com/Pranay0083/Mini-OS/actions/workflows/ci.yml)

![Mini OS demo: creating, listing and reading files, starting and killing tasks, and printing the heap map](docs/media/demo.gif)

Mini OS runs as an ordinary program in your terminal. Strings, arithmetic and memory allocation are written from scratch instead of using `<string.h>`, `<math.h>` and `malloc`: the contents of every file you create live in a 64 KiB block of "virtual RAM" managed by a first-fit allocator with block splitting and coalescing. The C library is still used for terminal input/output and the clock (see [Constraints](#constraints)).

## Quick start

Needs a C99 compiler (clang or gcc), `make`, and macOS or Linux (the keyboard layer uses POSIX `termios`).

```bash
git clone https://github.com/Pranay0083/Mini-OS.git
cd Mini-OS
make run        # build, then start the shell; type `help`, and `exit` or Ctrl-D to quit
```

---

## Architecture

```
Input → Parse → Execute → Output
keyboard.c → string.c → shell.c → screen.c
                           ↓
                    memory.c + math.c
                           ↓
                    vfs.c + scheduler.c
```

| Layer | Components |
|-------|-----------|
| Application | shell.c (REPL + dispatch), vfs.c (file system), scheduler.c (task manager) |
| Libraries | memory.c, string.c, math.c, screen.c, keyboard.c |
| Host interface (C library / POSIX) | stdio.h, stdlib.h, termios.h, fcntl.h, unistd.h, time.h |

---

## Shell Commands

| Command | Description |
|---------|-------------|
| `help` | Show available commands |
| `echo <text>` | Print text to console |
| `clear` | Clear the screen |
| `alloc <text>` | Allocate memory and store text |
| `free` | Free the last allocation |
| `calc <a> <op> <b>` | Calculator (+, -, *, /, %) |
| `memmap` | Show heap memory map |
| `ls [-a]` | List files with sizes (-a for hidden files) |
| `touch <name>` | Create empty file (names up to 31 characters, 32 files max) |
| `write <name> <text>` | Write to file (auto-creates if needed) |
| `read <name>` | Read file contents |
| `rm <name>` | Delete file |
| `run <name>` | Execute file as script (scripts may call `run` up to 16 levels deep) |
| `starttask` | Add a task to the task table (up to 4) and record its start time |
| `tasks` | List tasks with seconds elapsed since they started |
| `kill <id>` | Remove a task from the table |
| `exit` | Shut down Mini OS (Ctrl-D on an empty line or end of piped input does the same) |

---

## Building & Running

```bash
make            # Build ./mini_os
./mini_os       # Run
make run        # Build and run in one step
make test       # Build and run the 7 test programs (208 checks)
make clean      # Remove binaries
```

The compiler defaults to `cc` (clang on macOS, usually gcc on Linux). Pick one with `make CC=gcc` or `make CC=clang`.

### Example session

```
$ ./mini_os
Mini OS v1.0 — Type 'help' for commands.

mini-os:/$ touch hello.txt
mini-os:/$ write hello.txt hello world
Written 11 bytes to 'hello.txt'

mini-os:/$ read hello.txt
hello world

mini-os:/$ ls
  hello.txt  11 B
1 file(s)

mini-os:/$ rm hello.txt
Removed 'hello.txt'

mini-os:/$ starttask
Started task ID: 1
[Tasks running in background]

mini-os:/$ tasks
Task ID: 1 | elapsed time (s): 3

mini-os:/$ kill 1
Task killed

mini-os:/$ calc 42 * 10
Result: 420

mini-os:/$ exit
Shutting down...
```

---

## Testing

| Test Suite | Tests | Coverage |
|-----------|-------|---------|
| `test_memory.c` | 20 | Alloc, free, splitting, coalescing, stress, edge cases |
| `test_math.c` | 28 | abs, min/max, clamp, div/mod, AABB, point-in-rect, distance, PRNG |
| `test_string.c` | 39 | length, copy, compare, concat, itoa, atoi, starts_with, find, split, reverse |
| `test_shell.c` | 38 | The libraries used together: tokenizing a command line, storing it on the heap, matching command names, printing |
| `test_vfs.c` | 30 | create, write, read, list (incl. hidden files), delete, 32-file and 31-char name limits, out-of-memory writes, no heap leaks |
| `test_scheduler.c` | 13 | start, list, kill, the 4-task limit, ID numbering, elapsed time |
| `test_dispatch.c` | 40 | Every shell command through the real `shell_execute()`, the `run` depth limit, and `shell_run()` exiting at end of piped input |

Each "test" is one assertion; every suite prints its own pass/fail count and exits non-zero on a failure. All 208 pass with `-Wall -Wextra -Werror -std=c99` on Apple clang 21 and GCC 13, also at `-O2 -D_FORTIFY_SOURCE=2`, and CI runs them on every push. The command tests capture what each command prints by redirecting stdout into a temporary file (`dup2()`), shared through `tests/test_util.h`.

The interactive keyboard path (raw terminal mode, backspace, Ctrl-D) is not covered by automated tests; it was checked by hand in a pseudo-terminal.

---

## Project Structure

```
Mini-OS/
├── src/
│   ├── main.c          # System bootstrap
│   ├── shell.c         # REPL loop + command dispatch
│   ├── vfs.c           # Virtual File System
│   ├── scheduler.c     # Task table (start, list, kill, elapsed time)
│   ├── memory.c        # Virtual heap allocator
│   ├── string.c        # String parser (no <string.h>)
│   ├── keyboard.c      # Raw terminal input
│   ├── screen.c        # Screen output
│   └── math.c          # Arithmetic engine
├── include/
│   ├── shell.h, memory.h, string.h, math.h
│   ├── keyboard.h, screen.h
│   ├── vfs.h, scheduler.h
├── tests/
│   ├── test_memory.c, test_math.c, test_string.c, test_shell.c
│   ├── test_vfs.c, test_scheduler.c, test_dispatch.c
│   └── test_util.h     # ASSERT + stdout capture for the newer suites
├── docs/media/         # Demo GIF, social preview and the scripts that make them
├── project-report/     # Project report (LaTeX source and PDF)
├── .github/workflows/  # CI
├── Makefile
└── README.md
```

---

## Constraints

- **No `<string.h>`**: custom `string.c`
- **No `<math.h>`**: custom `math.c`
- **No `malloc`/`free`**: custom `memory.c` manages a static 64 KiB array declared in `main.c`
- **`shell.c`, `vfs.c`, `string.c` and `math.c` include only project headers.**
- **The C library is used at the edges:**
  - `screen.c`: `<stdio.h>` for output (`fputs`, `printf`, `fflush`)
  - `memory.c`: `<stdio.h>` `printf` in `mem_dump()` (the `memmap` command)
  - `keyboard.c`: `<termios.h>`, `<fcntl.h>`, `<unistd.h>`, `<errno.h>` for raw terminal input, `<stdlib.h>` for `atexit()`
  - `scheduler.c`: `<time.h>` for `time()`
- **C99**: builds with `-Wall -Wextra -Werror -std=c99`

It is a hosted program linked against libc, not a freestanding (`-ffreestanding`) kernel.

---

## Known Issues

- `alloc`/`free` tracks only the most recent allocation (single-slot demo)
- `calc` uses integer arithmetic only
- `run` executes newline-separated commands, but `write` cannot store a newline, so in practice a script holds one command
- Terminal may need `reset` if program is killed abnormally

---

Educational project. MIT License.
