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

int kb_read_line(char *buf, int max_len)
{
    if (!buf || max_len <= 0) return 0;

    int pos = 0;

    /* Switch to blocking mode */
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    fcntl(STDIN_FILENO, F_SETFL, flags & ~O_NONBLOCK);

    while (1) {
        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) <= 0) continue;

        /* ENTER */
        if (ch == '\n' || ch == '\r') {
            buf[pos] = '\0';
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

    /* Restore non-blocking mode */
    fcntl(STDIN_FILENO, F_SETFL, flags);

    return pos;
}
