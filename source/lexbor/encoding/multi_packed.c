#include "lexbor/encoding/base.h"

#if defined(LXB_PACK_ENCODING_MAPS) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#include <pthread.h>
#include "packed_lookup.h"
#include "lexbor/core/inflate_table.h"

static void *
lxb_encoding_prepare_map(lxb_encoding_map_state_t *state, void *original,
                         const unsigned char *src, unsigned src_size,
                         void *dst, unsigned dst_size, uLong checksum,
                         lxb_status_t *status)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

    pthread_mutex_lock(&lock);
    void *map = __atomic_load_n(&state->map, __ATOMIC_RELAXED);
    if (map == NULL && !state->corrupt) {
        map = original;
        if (map == NULL) {
            int rc = lexbor_inflate_table(src, src_size, dst, dst_size);
            if (rc == Z_OK && crc32(0, dst, dst_size) == checksum) {
                map = dst;
            }
            else if (rc != Z_MEM_ERROR) {
                state->corrupt = true;
            }
        }
        if (map != NULL) {
            __atomic_store_n(&state->map, map, __ATOMIC_RELEASE);
        }
    }
    if (map == NULL) {
        *status = state->corrupt ? LXB_STATUS_ERROR
                                 : LXB_STATUS_ERROR_MEMORY_ALLOCATION;
    }
    pthread_mutex_unlock(&lock);
    return map;
}

/* In a static link, a direct reference to a public array pulls in multi_res.o.
 * Its strong initialized pointers then win, even for calls before main().
 * With only codec callers the raw object stays out of the executable. */
#define LXB_ENCODING_PACKED_MAP(type, name, count, checksum)                   \
    __attribute__((weak)) type (*name ## _original)[count];                    \
    lxb_encoding_map_state_t name ## _cache;                                   \
    static type name ## _storage[count];                                       \
                                                                               \
    type *name ## _prepare(lxb_status_t *status)                               \
    {                                                                          \
        return lxb_encoding_prepare_map(&name ## _cache, name ## _original,    \
            name ## _deflate, sizeof(name ## _deflate), name ## _storage,      \
            sizeof(name ## _storage), checksum, status);                       \
    }

#include "multi_packed.inc"
#endif
