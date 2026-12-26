#include "../include/keyboard.h"
#include <termios.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>

/* ── Module State ───────────────────────────────────────── */

static struct termios original_termios;
static int raw_mode_active = 0;
static int original_flags  = 0;

/* ── Restore ───────────────────────────────────────────── */

void kb_restore(void)
{
    if (!raw_mode_active) return;

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &original_termios);
    fcntl(STDIN_FILENO, F_SETFL, original_flags);

    raw_mode_active = 0;
}

/* ── Init ─────────────────────────────────────────────── */

void kb_init(void)
{
    if (raw_mode_active) return;

    if (tcgetattr(STDIN_FILENO, &original_termios) == -1) return;

    original_flags = fcntl(STDIN_FILENO, F_GETFL, 0);

    struct termios raw = original_termios;

    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN]  = 0;
    raw.c_cc[VTIME] = 0;

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    fcntl(STDIN_FILENO, F_SETFL, original_flags | O_NONBLOCK);

    raw_mode_active = 1;
    atexit(kb_restore);
}

/* ── Non-blocking key ─────────────────────────────────── */

int kb_key_pressed(void)
{
    unsigned char ch;
    int n = read(STDIN_FILENO, &ch, 1);

    if (n <= 0) return 0;

    if (ch == 27) {
        unsigned char seq[2];

        if (read(STDIN_FILENO, &seq[0], 1) <= 0) return KEY_ESCAPE;
        if (read(STDIN_FILENO, &seq[1], 1) <= 0) return KEY_ESCAPE;

        if (seq[0] == '[') {
            switch (seq[1]) {
                case 'A': return KEY_UP;
                case 'B': return KEY_DOWN;
                case 'C': return KEY_RIGHT;
                case 'D': return KEY_LEFT;
            }
        }
        return KEY_ESCAPE;
    }

    return (int)ch;
}

/* ── Echo helper ──────────────────────────────────────── */

/*
 * Write all `len` bytes to stdout. write() may write fewer bytes than asked
 * (a partial write) or be interrupted by a signal (EINTR), so loop until
 * everything is out. On a real error, give up: echo is cosmetic.
 */
static void kb_echo(const char *s, size_t len)
{
    while (len > 0) {
        ssize_t n = write(STDOUT_FILENO, s, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            return;
        }
        s   += n;
        len -= (size_t)n;
    }
}

/* ── Blocking line read ───────────────────────────────── */

/*
 * Read one line into buf. Returns its length, or -1 at end of input (EOF).
 *
 * The read blocks: the process sleeps in the kernel until a byte arrives,
 * instead of polling in a loop (a busy-wait). kb_init() leaves the terminal
 * with VMIN=0 so kb_key_pressed() can return at once; here we set VMIN=1,
 * VTIME=0 ("wait for at least one byte, no timeout") and clear O_NONBLOCK,
 * then put both back before returning.
 *
 * EOF: read() returning 0 (stdin closed, e.g. the end of a pipe), or Ctrl-D
 * on an empty line, which raw mode delivers as the byte 0x04.
 */
int kb_read_line(char *buf, int max_len)
{
    if (!buf || max_len <= 0) return 0;

    int pos = 0;
    int eof = 0;

    /* Switch to blocking mode */
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    fcntl(STDIN_FILENO, F_SETFL, flags & ~O_NONBLOCK);

    struct termios saved_tio;
    int tio_changed = 0;
    if (raw_mode_active && tcgetattr(STDIN_FILENO, &saved_tio) == 0) {
        struct termios blocking = saved_tio;
        blocking.c_cc[VMIN]  = 1;
        blocking.c_cc[VTIME] = 0;
        tio_changed = (tcsetattr(STDIN_FILENO, TCSANOW, &blocking) == 0);
    }

    while (1) {
        unsigned char ch;
        ssize_t n = read(STDIN_FILENO, &ch, 1);

        if (n < 0 && errno == EINTR) continue;   /* interrupted by a signal */
        if (n <= 0) { eof = 1; break; }          /* EOF or read error */

        /* Ctrl-D on an empty line */
        if (ch == 4 && pos == 0) { eof = 1; break; }

        /* ENTER */
        if (ch == '\n' || ch == '\r') {
            kb_echo("\n", 1);
            break;
        }

        /* BACKSPACE */
        if (ch == KEY_BACKSPACE || ch == 8) {
            if (pos > 0) {
                pos--;
                kb_echo("\b \b", 3);
            }
            continue;
        }

        /* Ignore control chars */
        if (ch < 32 && ch != '\t') continue;

        /* Normal character */
        if (pos < max_len - 1) {
            buf[pos++] = (char)ch;
            kb_echo((const char *)&ch, 1);
        }
    }

    buf[pos] = '\0';

    /* Restore the previous terminal settings and file flags */
    if (tio_changed) tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
    fcntl(STDIN_FILENO, F_SETFL, flags);

    if (eof) {
        kb_echo("\n", 1);
        /* A last line without a trailing newline still counts; the next
           call hits EOF again and returns -1. */
        return pos > 0 ? pos : -1;
    }
    return pos;
}
