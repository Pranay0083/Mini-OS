/*
 * test_util.h — Shared helpers for the VFS, scheduler and dispatch tests
 *
 * ASSERT counts passes/failures. capture_start()/capture_end() redirect the
 * process's stdout file descriptor into a temporary file, so a test can check
 * exactly what a command printed. That needs POSIX dup()/dup2()/fileno(),
 * hence _POSIX_C_SOURCE, which must be defined before any system header.
 */
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <unistd.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define ASSERT(cond, msg)                                           \
    do {                                                            \
        if (cond) {                                                 \
            tests_passed++;                                         \
            printf("  [PASS] %s\n", msg);                           \
        } else {                                                    \
            tests_failed++;                                         \
            printf("  [FAIL] %s  (line %d)\n", msg, __LINE__);      \
        }                                                           \
    } while (0)

/* ── Output capture ───────────────────────────────────────────────────── */

static char  cap_buf[16384];
static int   cap_saved_fd = -1;
static FILE *cap_file     = NULL;

static void capture_start(void)
{
    fflush(stdout);
    cap_file     = tmpfile();
    cap_saved_fd = dup(STDOUT_FILENO);
    dup2(fileno(cap_file), STDOUT_FILENO);
}

static const char *capture_end(void)
{
    fflush(stdout);
    dup2(cap_saved_fd, STDOUT_FILENO);
    close(cap_saved_fd);
    rewind(cap_file);
    size_t n = fread(cap_buf, 1, sizeof cap_buf - 1, cap_file);
    cap_buf[n] = '\0';
    fclose(cap_file);
    return cap_buf;
}

/* ── Tiny string helpers (the project avoids <string.h>) ──────────────── */

/* Number of non-overlapping occurrences of needle in hay */
static int count_of(const char *hay, const char *needle)
{
    int count = 0;
    if (!needle[0]) return 0;
    for (const char *p = hay; *p; p++) {
        int i = 0;
        while (needle[i] && p[i] == needle[i]) i++;
        if (!needle[i]) { count++; p += i - 1; }
    }
    return count;
}

static int contains(const char *hay, const char *needle)
{
    return count_of(hay, needle) > 0;
}

static int print_results(void)
{
    printf("\n════════════════════════════════════════════\n");
    printf("Results: %d passed, %d failed, %d total\n",
           tests_passed, tests_failed, tests_passed + tests_failed);
    printf("════════════════════════════════════════════\n");
    return tests_failed > 0 ? 1 : 0;
}

#endif /* TEST_UTIL_H */
