/* SPDX-License-Identifier: MIT
 * WNDR software rehost contributors, 2026.
 * Write guest files in the order specified by rootfs/layout, preserving the
 * newc layout to stdout. No links or devices are created on the host.
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void fail(const char *reason)
{
    fprintf(stderr, "newc: %s\n", reason);
    exit(1);
}

static void emit(const void *p, size_t n)
{
    if (fwrite(p, 1, n, stdout) != n) fail("write error");
}

static void pad(size_t n, size_t boundary)
{
    static const char zero[512];
    emit(zero, (boundary - n % boundary) % boundary);
}

static void record(const char *line)
{
    char name[256], value[512], mask[27], extra, header[105];
    unsigned ino, mode, links, minor, rmajor, rminor, size = 0;
    struct stat st;
    FILE *input = NULL;

    if (sscanf(line, "%255s %u %o %u %u %u %u %26[0-9a-fA-F] %511s %c",
               name, &ino, &mode, &links, &minor, &rmajor, &rminor,
               mask, value, &extra) != 9) fail("bad layout row");
    if (name[0] == '/' || strstr(name, "..")) fail("unexpected path");

    if (S_ISREG(mode)) {
        if (value[0] == '/' || strstr(value, "..")) fail("unexpected source path");
        int fd = open(value, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode)
            || st.st_size < 0 || st.st_size > 32*1024*1024) fail(value);
        size = (unsigned) st.st_size;
        input = fdopen(fd, "rb");
        if (!input) fail(name);
    } else if (S_ISLNK(mode)) {
        size = (unsigned) strlen(value);
    } else if (!S_ISDIR(mode) && !S_ISCHR(mode)
               && (mode || strcmp(name,"TRAILER!!!"))) fail(name);

    /* Each field has eight hex digits. UID, GID, mtime, dev major and
       checksum are zero. The mask preserves the original writer's case. */
    unsigned len = (unsigned) strlen(name) + 1;
    unsigned fields[13] = {ino, mode, 0, 0, links, 0, size, 0,
                           minor, rmajor, rminor, len, 0};
    for (unsigned i = 0; i < 13; ++i)
        if (snprintf(header + 8*i, 9, "%08x", fields[i]) != 8) fail(name);
    for (size_t j = 0, n = strlen(mask); j < n; ++j) {
        char digit[2] = {mask[n - 1 - j], 0};
        unsigned bits = (unsigned) strtoul(digit, NULL, 16);
        for (unsigned bit = 0; bit < 4; ++bit) {
            size_t pos = 4*j + bit;
            if (bits & (1u << bit)) header[pos] = (char) toupper((unsigned char) header[pos]);
        }
    }

    emit("070701", 6);
    emit(header, 104);
    emit(name, len);
    pad(110 + len, 4);
    if (input) {
        char buf[16384];
        for (unsigned left = size; left; ) {
            unsigned chunk = left < sizeof buf ? left : sizeof buf;
            if (fread(buf, 1, chunk, input) != chunk) fail(name);
            emit(buf, chunk);
            left -= chunk;
        }
        if (getc(input) != EOF || ferror(input) || fclose(input)) fail(name);
    } else if (size) emit(value, size);
    pad(size, 4);
}

int main(void)
{
    char line[1024];
    if (!fgets(line, sizeof line, stdin) || strncmp(line, "name\tinode\t", 11))
        fail("missing layout header");
    while (fgets(line, sizeof line, stdin)) {
        if (!strchr(line, '\n')) fail("incomplete layout row");
        record(line);
    }
    long length = ftell(stdout);
    if (ferror(stdin) || length < 0) fail("use a regular output file");
    pad((size_t) length, 512);
    return fclose(stdout) != 0;
}
