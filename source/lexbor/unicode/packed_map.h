/* Large Unicode index maps are generated as little-endian raw DEFLATE streams. */
#ifndef LEXBOR_UNICODE_PACKED_MAP_H
#define LEXBOR_UNICODE_PACKED_MAP_H

#include <dispatch/dispatch.h>
#include <stdlib.h>
#include "lexbor/core/inflate_table.h"

#define LXB_UNICODE_PACKED_MAP(name, type, count)                              \
    static type name[count];                                                  \
    static const type *name ## _published;                                    \
    static dispatch_once_t name ## _once;                                     \
                                                                              \
    static void name ## _unpack(void *unused)                                 \
    {                                                                         \
        (void) unused;                                                        \
        if (lexbor_inflate_table(name ## _deflate, sizeof(name ## _deflate),  \
                                 name, sizeof(name)) != Z_OK) {               \
            abort();                                                          \
        }                                                                     \
        __atomic_store_n(&name ## _published, name, __ATOMIC_RELEASE);        \
    }                                                                         \
                                                                              \
    static inline const type *name ## _get(void)                              \
    {                                                                         \
        const type *map = __atomic_load_n(&name ## _published,                \
                                          __ATOMIC_ACQUIRE);                  \
        if (__builtin_expect(map != NULL, 1)) {                               \
            return map;                                                       \
        }                                                                     \
                                                                              \
        dispatch_once_f(&name ## _once, NULL, name ## _unpack);               \
        return name;                                                          \
    }

#endif /* LEXBOR_UNICODE_PACKED_MAP_H */
