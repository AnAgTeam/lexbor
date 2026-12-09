#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <zlib.h>

#include "lexbor/encoding/encoding.h"
#include "lexbor/encoding/multi_lookup.h"

#define CHECK(expr) do { if (!(expr)) {                                        \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1);        \
} } while (0)

enum fault { none, no_memory, wrong_content };
static enum fault fault;
static unsigned attempts;

static voidpf
fail_alloc(voidpf opaque, uInt items, uInt size)
{
    (void) opaque;
    (void) items;
    (void) size;
    return NULL;
}

static int
test_init(z_streamp stream, int window_bits, const char *version, int size)
{
    if (fault == no_memory) {
        stream->zalloc = fail_alloc;
    }
    return inflateInit2_(stream, window_bits, version, size);
}

#define inflateInit2_ test_init
#include "lexbor/core/inflate_table.h"
#undef inflateInit2_

/* Only the test loader sees injected faults. Production calls zlib directly. */
static int
test_inflate(const unsigned char *src, unsigned src_size, void *dst,
             unsigned dst_size)
{
    attempts++;
    int rc = lexbor_inflate_table(src, src_size, dst, dst_size);
    if (rc == Z_OK && fault == wrong_content) {
        ((unsigned char *) dst)[0] ^= 1;
    }
    return rc;
}

#define lexbor_inflate_table test_inflate
#include "lexbor/encoding/multi_packed.c"
#undef lexbor_inflate_table
#undef LXB_ENCODING_PACKED_MAP

static void
test_stream_bounds(void)
{
    /* Final uncompressed DEFLATE block with one payload byte, then a suffix. */
    const unsigned char stream[] = {1, 1, 0, 0xfe, 0xff, 42, 99};
    unsigned char dst[3] = {0, 0, 77};
    CHECK(lexbor_inflate_table(stream, 6, dst, 1) == Z_OK && dst[0] == 42);
    CHECK(lexbor_inflate_table(stream, 5, dst, 1) == Z_DATA_ERROR);
    CHECK(lexbor_inflate_table(stream, 7, dst, 1) == Z_DATA_ERROR);
    CHECK(lexbor_inflate_table(stream, 6, dst, 2) == Z_DATA_ERROR);
    CHECK(lexbor_inflate_table(stream, 6, dst, 0) == Z_DATA_ERROR);
    const unsigned char pair[] = {1, 2, 0, 0xfd, 0xff, 42, 43};
    CHECK(lexbor_inflate_table(pair, sizeof(pair), dst, 1) == Z_DATA_ERROR);
    CHECK(dst[1] == 0 && dst[2] == 77);
}

static void
test_retry(void)
{
    const lxb_char_t big5[] = {0xa4, 0x40};
    const lxb_char_t *data = big5;
    lxb_codepoint_t cp = 0;
    lxb_encoding_decode_t decode = {.buffer_out = &cp, .buffer_length = 1};
    fault = no_memory;
    CHECK(lxb_encoding_decode_big5(&decode, &data, big5 + 2)
          == LXB_STATUS_ERROR_MEMORY_ALLOCATION);
    CHECK(lxb_encoding_decode_big5_single(&decode, &data, big5 + 2)
          == LXB_ENCODING_DECODE_ERROR);
    CHECK(data == big5 && !decode.buffer_used && attempts == 2);
    fault = none;
    CHECK(lxb_encoding_decode_big5_single(&decode, &data, big5 + 2) == 0x4e00);
    CHECK(decode.status == LXB_STATUS_OK && attempts == 3);

    cp = 0x4e00;
    const lxb_codepoint_t *input = &cp;
    lxb_char_t buf[2], *out = buf;
    lxb_encoding_encode_t encode = {.buffer_out = buf, .buffer_length = 2};
    fault = no_memory;
    CHECK(lxb_encoding_encode_big5(&encode, &input, &cp + 1)
          == LXB_STATUS_ERROR_MEMORY_ALLOCATION);
    CHECK(lxb_encoding_encode_big5_single(&encode, &out, buf + 2, cp)
          == LXB_ENCODING_ENCODE_ERROR);
    CHECK(input == &cp && out == buf && !encode.buffer_used);
    fault = none;
    CHECK(lxb_encoding_encode_big5(&encode, &input, &cp + 1) == LXB_STATUS_OK);
    CHECK(encode.buffer_used == 2 && memcmp(buf, big5, 2) == 0);
}

static void
check_euc_kr(void)
{
    lxb_status_t status;
    const lxb_codepoint_t *map = LXB_ENCODING_MAP(lxb_encoding_multi_euc_kr_map,
                                                   &status);
    CHECK(map && !memcmp(map, lxb_encoding_multi_euc_kr_map,
                         sizeof(lxb_encoding_multi_euc_kr_map)));
}

enum { thread_count = 12 };
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static unsigned arrived;

static void *
read_map(void *unused)
{
    (void) unused;
    pthread_mutex_lock(&gate);
    arrived++;
    if (arrived == thread_count) {
        pthread_cond_broadcast(&ready);
    }
    while (arrived < thread_count) {
        pthread_cond_wait(&ready, &gate);
    }
    pthread_mutex_unlock(&gate);
    check_euc_kr();
    return NULL;
}

static void
test_concurrent(void)
{
    pthread_t threads[thread_count];
    unsigned before = attempts;
    for (size_t i = 0; i < thread_count; i++) {
        CHECK(!pthread_create(&threads[i], NULL, read_map, NULL));
    }
    for (size_t i = 0; i < thread_count; i++) {
        CHECK(!pthread_join(threads[i], NULL));
    }
    CHECK(attempts == before + 1);
}

static void
test_corruption(void)
{
    unsigned before = attempts;
    const lxb_char_t sjis[] = {0x83, 0x40}, *data = sjis;
    lxb_encoding_decode_t ctx = {0};
    fault = wrong_content;
    CHECK(lxb_encoding_decode_shift_jis(&ctx, &data, sjis + 2) == LXB_STATUS_ERROR);
    fault = none;
    CHECK(lxb_encoding_decode_shift_jis_single(&ctx, &data, sjis + 2)
          == LXB_ENCODING_DECODE_ERROR);
    CHECK(ctx.status == LXB_STATUS_ERROR && data == sjis && attempts == before + 1);
    CHECK(lxb_encoding_multi_jis0208_map_cache.map == NULL);
}

static void
test_all_tables(void)
{
    lxb_status_t status;
#define CHECK_MAP(type, name, count)                   \
    do {                                                                       \
        const type *map = LXB_ENCODING_MAP(name, &status);                     \
        CHECK(map && memcmp(map, name, sizeof(name)) == 0);                    \
    } while (0);
    LXB_ENCODING_EACH_MAP(CHECK_MAP)
#undef CHECK_MAP
}

int
main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "corrupt") == 0) {
        test_corruption();
        check_euc_kr(); /* Other tables are still usable. */
        return 0;
    }
    test_stream_bounds();
    test_retry();
    test_concurrent();
    test_all_tables();
    return 0;
}
