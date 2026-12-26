/*
 * test_dispatch.c — Tests for the shell's command dispatcher (shell.c)
 *
 * Links the real shell.c, vfs.c and scheduler.c and checks what each
 * command prints through shell_execute(). The last group feeds stdin from a
 * pipe and runs the full shell_run() loop to check that end of input (EOF)
 * shuts the shell down. alarm() is a watchdog: if a regression makes the
 * loop hang, SIGALRM kills the test with a non-zero exit instead.
 */
#include "test_util.h"
#include "../include/shell.h"
#include "../include/memory.h"
#include "../include/string.h"
#include "../include/vfs.h"
#include "../include/scheduler.h"

static char test_ram[VIRTUAL_RAM_SIZE];

/* Tokenize a command line the way shell_run() does, execute it, and return
   everything it printed. */
static const char *cmd(const char *line)
{
    char buf[CMD_BUF_SIZE];
    char *tokens[MAX_TOKENS];
    str_copy(buf, line, CMD_BUF_SIZE);
    int count = str_split(buf, ' ', tokens, MAX_TOKENS);

    capture_start();
    shell_execute(tokens, count);
    return capture_end();
}

static void test_basic(void)
{
    printf("\n--- basic commands ---\n");
    ASSERT(contains(cmd("help"), "starttask"), "help lists the commands");
    ASSERT(contains(cmd("echo hello   world"), "hello world\n"), "echo joins its arguments");
    ASSERT(contains(cmd("foobar"), "Unknown command: foobar"), "unknown command is reported");
    ASSERT(cmd("")[0] == '\0', "empty line prints nothing");
}

static void test_calc(void)
{
    printf("\n--- calc ---\n");
    ASSERT(contains(cmd("calc 6 * 7"), "Result: 42"), "calc 6 * 7 = 42");
    ASSERT(contains(cmd("calc -3 - 4"), "Result: -7"), "calc handles negative numbers");
    ASSERT(contains(cmd("calc 17 % 5"), "Result: 2"), "calc 17 % 5 = 2");
    ASSERT(contains(cmd("calc 1 / 0"), "division by zero"), "division by zero is caught");
    ASSERT(contains(cmd("calc 1 ^ 2"), "invalid operator"), "unknown operator is rejected");
    ASSERT(contains(cmd("calc 1"), "Usage: calc"), "missing operands print usage");
}

static void test_memory_cmds(void)
{
    printf("\n--- alloc / free / memmap ---\n");
    ASSERT(contains(cmd("alloc some text"), "Allocated 9 bytes: \"some text\""), "alloc stores text on the heap");
    ASSERT(contains(cmd("memmap"), "USED"), "memmap shows a used block");
    ASSERT(contains(cmd("free"), "Memory freed"), "free releases it");
    ASSERT(contains(cmd("free"), "Nothing to free"), "a second free has nothing to release");
    ASSERT(contains(cmd("alloc"), "Usage: alloc"), "alloc without text prints usage");
}

static void test_files(void)
{
    printf("\n--- file commands ---\n");
    ASSERT(contains(cmd("write n.txt hi there"), "Written 8 bytes to 'n.txt'"), "write stores text");
    ASSERT(contains(cmd("read n.txt"), "hi there"), "read prints it back");
    cmd("touch t.txt");
    const char *out = cmd("ls");
    ASSERT(contains(out, "n.txt  8 B") && contains(out, "t.txt  0 B"), "ls lists both files with sizes");
    cmd("write .dot x");
    ASSERT(!contains(cmd("ls"), ".dot") && contains(cmd("ls -a"), ".dot"), "ls -a shows hidden files");
    ASSERT(contains(cmd("rm n.txt"), "Removed 'n.txt'"), "rm deletes a file");
    ASSERT(contains(cmd("read n.txt"), "File not found"), "a removed file is gone");
    ASSERT(contains(cmd("touch"), "Usage: touch"), "touch without a name prints usage");
    ASSERT(contains(cmd("write onlyname"), "Usage: write"), "write without text prints usage");
}

static void test_run(void)
{
    printf("\n--- run ---\n");
    cmd("write s.sh echo from script");
    const char *out = cmd("run s.sh");
    ASSERT(contains(out, "> echo from script") && contains(out, "from script\n"), "run executes a stored command");
    ASSERT(contains(cmd("run nope.sh"), "File not found"), "run on a missing file reports it");
    ASSERT(contains(cmd("run"), "Usage: run"), "run without a file prints usage");

    /* A script that runs itself used to recurse until the stack overflowed. */
    cmd("write r.sh run r.sh");
    out = cmd("run r.sh");
    ASSERT(contains(out, "run nested too deeply (limit 16)"), "self-recursive script stops with an error");
    ASSERT(count_of(out, "> run r.sh") == MAX_RUN_DEPTH, "...after exactly MAX_RUN_DEPTH (16) levels");
    ASSERT(contains(cmd("run s.sh"), "from script"), "run works normally afterwards (depth reset)");
}

static void test_tasks(void)
{
    printf("\n--- task commands ---\n");
    ASSERT(contains(cmd("tasks"), "No active tasks"), "tasks with none running");
    ASSERT(contains(cmd("starttask"), "Started task ID: 1"), "starttask starts task 1");
    ASSERT(contains(cmd("tasks"), "Task ID: 1 |"), "tasks lists it");
    ASSERT(contains(cmd("kill 1"), "Task killed"), "kill 1 stops it");
    ASSERT(contains(cmd("kill 1"), "Task not found"), "killing it again fails");
    ASSERT(contains(cmd("kill"), "Usage: kill"), "kill without an ID prints usage");
}

static void test_exit(void)
{
    printf("\n--- exit ---\n");
    shell_init();
    ASSERT(shell_is_running(), "shell is running after shell_init()");
    cmd("exit");
    ASSERT(!shell_is_running(), "exit stops the shell");
    shell_init();
}

/* Run shell_run() with `input` as stdin, then put stdin back. */
static const char *run_with_stdin(const char *input)
{
    int fds[2];
    if (pipe(fds) != 0) return "";
    ssize_t want = (ssize_t)str_length(input);
    if (write(fds[1], input, (size_t)want) != want) return "";
    close(fds[1]);                       /* closing the write end => EOF */

    int saved_stdin = dup(STDIN_FILENO);
    dup2(fds[0], STDIN_FILENO);
    close(fds[0]);

    shell_init();
    alarm(5);                            /* watchdog against a hang */
    capture_start();
    shell_run();
    const char *out = capture_end();
    alarm(0);

    dup2(saved_stdin, STDIN_FILENO);
    close(saved_stdin);
    return out;
}

static void test_eof(void)
{
    printf("\n--- end of input (EOF) ---\n");
    const char *out = run_with_stdin("echo piped\n");
    ASSERT(contains(out, "piped\n") && contains(out, "Shutting down"),
           "shell_run runs piped commands and exits at EOF without 'exit'");

    out = run_with_stdin("echo no newline");
    ASSERT(contains(out, "no newline\n") && contains(out, "Shutting down"),
           "a last line without a newline still runs");

    out = run_with_stdin("");
    ASSERT(contains(out, "Shutting down"), "empty input shuts down immediately");
}

int main(void)
{
    printf("╔═══════════════════════════════════════════╗\n");
    printf("║   Shell Dispatcher — Test Suite           ║\n");
    printf("╚═══════════════════════════════════════════╝\n");

    mem_init(test_ram, VIRTUAL_RAM_SIZE);
    vfs_init();
    sched_init();
    shell_init();

    test_basic();
    test_calc();
    test_memory_cmds();
    test_files();
    test_run();
    test_tasks();
    test_exit();
    test_eof();

    return print_results();
}
