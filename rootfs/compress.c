/* SPDX-License-Identifier: MIT
 * WNDR software rehost contributors, 2026.
 * Reproducible gzip stream, level five, mtime zero and OS byte 255.
 * Pad the compressed image to a whole sector.
 */
#include <stdio.h>
#include <zlib.h>

int main(void)
{
    unsigned char input[32768], output[32768];
    gz_header header = {0};
    z_stream stream = {0};
    int status;
    header.os = 255;
    if (deflateInit2(&stream, 5, Z_DEFLATED, 15+16, 8, Z_DEFAULT_STRATEGY) != Z_OK ||
        deflateSetHeader(&stream, &header) != Z_OK) return 1;
    do {
        stream.next_in = input;
        stream.avail_in = (unsigned) fread(input, 1, sizeof input, stdin);
        if (ferror(stdin)) return 1;
        int finish = feof(stdin);
        do {
            stream.next_out = output;
            stream.avail_out = sizeof output;
            status = deflate(&stream, finish ? Z_FINISH : Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END) return 1;
            size_t n = sizeof output - stream.avail_out;
            if (fwrite(output, 1, n, stdout) != n) return 1;
        } while (stream.avail_in || (finish && status != Z_STREAM_END));
    } while (status != Z_STREAM_END);
    size_t padding = (512 - stream.total_out % 512) % 512;
    if (deflateEnd(&stream) != Z_OK) return 1;
    static const char zero[512];
    return fwrite(zero, 1, padding, stdout) != padding || fclose(stdout) != 0;
}
