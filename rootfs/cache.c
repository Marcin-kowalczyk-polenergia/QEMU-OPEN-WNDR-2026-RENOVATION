/* SPDX-License-Identifier: MIT
 * WNDR software rehost contributors, 2026.
 * Host utility for the wired guest. Emit the two little-endian indexes.
 * The order determines which providers are tried first.
 */
#include <stdio.h>
#include <string.h>

static const char *const paths[] = {
    "/lib/libz.so.1", "/usr/lib/libz.so.1",
    "/lib/libssl.so.0.9.7", "/lib/libssl.so",
    "/lib/libpthread.so.0", "/lib/libm.so.0",
    "/usr/lib/libevent-2.0.so.5", "/lib/libdl.so.0",
    "/lib/libcrypto.so.0.9.7", "/lib/libcrypto.so",
    "/lib/libcrypt.so.0", "/lib/libc.so.0", "/lib/ld-uClibc.so.0"
};
enum { count = sizeof(paths) / sizeof(paths[0]) };

static void word(unsigned n)
{
    for (int i = 0; i < 4; ++i, n >>= 8) putchar(n & 255);
}

int main(void)
{
    unsigned name[count], path[count], base = 48 + 24 * count, end = base;
    for (int i = 0; i < count; ++i) {
        name[i] = end;
        /* The bytes starting with the final slash have the same length
           as the base name plus its terminating NUL. */
        path[i] = end + strlen(strrchr(paths[i], '/'));
        end = path[i] + strlen(paths[i]) + 1;
    }

    /* The compact index repeats the last row for eight-byte alignment. */
    fwrite("ld.so-1.7.0", 1, 12, stdout);
    word(count + count % 2);
    for (int i = 0; i < count + count % 2; ++i) {
        int j = i < count ? i : count - 1;
        word(1); word(name[j]); word(path[j]);
    }
    fputs("glibc-ld.so.cache1.1", stdout);
    word(count); word(end - base);
    for (int i = 0; i < 5; ++i) word(0);
    for (int i = 0; i < count; ++i) {
        word(1); word(name[i]); word(path[i]);
        word(0); word(0); word(0);
    }
    for (int i = 0; i < count; ++i) {
        fputs(strrchr(paths[i], '/') + 1, stdout); putchar(0);
        fputs(paths[i], stdout); putchar(0);
    }
    return ferror(stdout) || fclose(stdout) != 0;
}
