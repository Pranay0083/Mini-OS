/*
 * test_vfs.c — Tests for the in-memory file system (vfs.c)
 *
 * File contents live on the custom heap (memory.c), so these tests also
 * check that deleting and overwriting files gives the memory back.
 */
#include "test_util.h"
#include "../include/vfs.h"
#include "../include/memory.h"
#include "../include/string.h"

static char test_ram[VIRTUAL_RAM_SIZE];
static char big[VIRTUAL_RAM_SIZE + 1];

static void reset(void)
{
    mem_init(test_ram, VIRTUAL_RAM_SIZE);
    vfs_init();
}

static const char *list_output(int show_hidden)
{
    capture_start();
    vfs_list(show_hidden);
    return capture_end();
}

static void test_create(void)
{
    printf("\n--- vfs_create ---\n");
    reset();

    ASSERT(contains(list_output(0), "(empty)"), "new file system lists as empty");

    int rc = vfs_create("a.txt");
    ASSERT(rc == 0, "create 'a.txt' returns 0");
    ASSERT(contains(list_output(0), "a.txt  0 B"), "ls shows 'a.txt' with 0 bytes");

    ASSERT(vfs_create("a.txt") == 0, "creating an existing file is a no-op that returns 0");
    ASSERT(contains(list_output(0), "1 file(s)"), "...and does not add a duplicate");

    capture_start();
    rc = vfs_create("");
    const char *out = capture_end();
    ASSERT(rc == -1 && contains(out, "filename required"), "empty name is rejected");

    capture_start();
    rc = vfs_create(NULL);
    capture_end();
    ASSERT(rc == -1, "NULL name is rejected");
}

static void test_write_read(void)
{
    printf("\n--- vfs_write / vfs_read ---\n");
    reset();

    capture_start();
    int rc = vfs_write("notes.txt", "hello");
    const char *out = capture_end();
    ASSERT(rc == 0, "write to a new file returns 0 (auto-create)");
    ASSERT(contains(out, "Written 5 bytes to 'notes.txt'"), "write prints the byte count");

    char *data = vfs_read("notes.txt");
    ASSERT(data && str_compare(data, "hello") == 0, "read returns what was written");

    capture_start();
    vfs_write("notes.txt", "bye");
    capture_end();
    data = vfs_read("notes.txt");
    ASSERT(data && str_compare(data, "bye") == 0, "overwrite replaces the contents");
    ASSERT(contains(list_output(0), "notes.txt  3 B"), "ls shows the new size");

    capture_start();
    data = vfs_read("missing.txt");
    out = capture_end();
    ASSERT(data == NULL && contains(out, "File not found"), "reading a missing file returns NULL");

    capture_start();
    vfs_create("empty.txt");
    data = vfs_read("empty.txt");
    capture_end();
    ASSERT(data == NULL, "an empty file has no data yet");

    capture_start();
    rc = vfs_write(NULL, "x");
    capture_end();
    ASSERT(rc == -1, "write with a NULL name fails");
}

static void test_hidden(void)
{
    printf("\n--- hidden files ---\n");
    reset();
    capture_start();
    vfs_write("visible", "1");
    vfs_write(".hidden", "2");
    capture_end();

    const char *out = list_output(0);
    ASSERT(contains(out, "visible") && !contains(out, ".hidden"), "ls hides dot-files");
    ASSERT(contains(out, "1 file(s)"), "...and does not count them");

    out = list_output(1);
    ASSERT(contains(out, ".hidden") && contains(out, "2 file(s)"), "ls -a shows dot-files");
}

static void test_delete(void)
{
    printf("\n--- vfs_delete ---\n");
    reset();
    capture_start();
    vfs_write("a", "data");
    int rc = vfs_delete("a");
    const char *out = capture_end();
    ASSERT(rc == 0 && contains(out, "Removed 'a'"), "delete removes the file");

    capture_start();
    char *data = vfs_read("a");
    capture_end();
    ASSERT(data == NULL, "a deleted file cannot be read");

    capture_start();
    rc = vfs_delete("a");
    out = capture_end();
    ASSERT(rc == -1 && contains(out, "File not found"), "deleting a missing file fails");
}

static void test_memory_reuse(void)
{
    printf("\n--- heap usage ---\n");
    reset();
    size_t start = mem_available();

    capture_start();
    for (int round = 0; round < 50; round++) {
        vfs_write("x", "first version of the file");
        vfs_write("x", "second");
        vfs_write("y", "another file");
        vfs_delete("x");
        vfs_delete("y");
    }
    capture_end();

    ASSERT(mem_available() == start, "overwrite + delete return all heap memory (no leak)");
}

static void test_limits(void)
{
    printf("\n--- limits ---\n");
    reset();

    char name[8];
    int ok = 1;
    capture_start();
    for (int i = 0; i < MAX_FILES; i++) {
        name[0] = 'f';
        str_itoa(i, name + 1, 7);
        if (vfs_create(name) != 0) ok = 0;
    }
    int rc = vfs_create("one-too-many");
    const char *out = capture_end();
    ASSERT(ok, "can create MAX_FILES (32) files");
    ASSERT(rc == -1 && contains(out, "File table full"), "file 33 is rejected: table full");

    capture_start();
    vfs_delete("f0");
    rc = vfs_create("one-too-many");
    capture_end();
    ASSERT(rc == 0, "deleting a file frees its slot");

    reset();
    char long_name[MAX_NAME_LEN + 8];
    for (int i = 0; i < MAX_NAME_LEN + 7; i++) long_name[i] = 'n';
    long_name[MAX_NAME_LEN + 7] = '\0';
    capture_start();
    rc = vfs_write(long_name, "data");
    out = capture_end();
    ASSERT(rc == -1 && contains(out, "filename too long"), "a 39-char name is rejected");
    ASSERT(contains(list_output(0), "(empty)"), "...and leaves no truncated file behind");

    long_name[MAX_NAME_LEN - 1] = '\0';   /* exactly 31 characters */
    capture_start();
    rc = vfs_write(long_name, "data");
    capture_end();
    ASSERT(rc == 0 && vfs_read(long_name) != NULL, "a 31-char name is accepted");

    /* Bigger than the whole 64 KiB heap */
    reset();
    capture_start();
    vfs_write("keep", "old");
    for (int i = 0; i < VIRTUAL_RAM_SIZE; i++) big[i] = 'x';
    big[VIRTUAL_RAM_SIZE] = '\0';
    rc = vfs_write("keep", big);
    out = capture_end();
    ASSERT(rc == -1 && contains(out, "out of memory"), "a write larger than the heap fails");
    ASSERT(str_compare(vfs_read("keep"), "old") == 0, "...and keeps the old contents");
}

int main(void)
{
    printf("╔═══════════════════════════════════════════╗\n");
    printf("║   Virtual File System — Test Suite        ║\n");
    printf("╚═══════════════════════════════════════════╝\n");

    test_create();
    test_write_read();
    test_hidden();
    test_delete();
    test_memory_reuse();
    test_limits();

    return print_results();
}
