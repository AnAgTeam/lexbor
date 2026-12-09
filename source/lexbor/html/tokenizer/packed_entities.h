#ifndef LXB_HTML_TOKENIZER_PACKED_ENTITIES_H
#define LXB_HTML_TOKENIZER_PACKED_ENTITIES_H

#include <pthread.h>
#include "lexbor/core/inflate_table.h"

static inline unsigned
lxb_html_entity_u16(const unsigned char *p)
{
    return (unsigned) p[0] | ((unsigned) p[1] << 8);
}

static int
lxb_html_unpack_entities(void)
{
    lexbor_sbst_entry_static_t *entries = lxb_html_tokenizer_res_entities_sbst;
    unsigned char *raw = (unsigned char *) &lxb_html_tokenizer_res_entities_sbst;
    const size_t count = sizeof(lxb_html_tokenizer_res_entities_sbst)
                         / sizeof(*entries);

    /* Generator format: key, length, then four little-endian uint16 fields
     * (UTF-8 pool offset, left, right, next). Expand backwards in the final
     * array so no unread record is overwritten and no staging buffer is needed. */
    enum { record_size = 10 };
    int status = lexbor_inflate_table(lxb_html_tokenizer_res_entities_sbst_deflate,
                                      sizeof(lxb_html_tokenizer_res_entities_sbst_deflate),
                                      raw, count * record_size);
    if (status != Z_OK) {
        return status;
    }

    for (size_t i = count; i > 0; i--) {
        const unsigned char *p = raw + (i - 1) * record_size;
        unsigned offset = lxb_html_entity_u16(p + 2);
        lexbor_sbst_entry_static_t entry = {
            p[0], offset ? (void *) &lxb_html_tokenizer_res_entities_sbst_values[offset] : NULL,
            p[1], lxb_html_entity_u16(p + 4), lxb_html_entity_u16(p + 6),
            lxb_html_entity_u16(p + 8)
        };
        entries[i - 1] = entry;
    }

    return Z_OK;
}

lxb_status_t
lxb_html_tokenizer_entities_init(void)
{
    static bool ready;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

    if (__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) {
        return LXB_STATUS_OK;
    }

    int status = Z_OK;
    pthread_mutex_lock(&lock);
    if (!__atomic_load_n(&ready, __ATOMIC_RELAXED)) {
        status = lxb_html_unpack_entities();
        if (status == Z_OK) {
            __atomic_store_n(&ready, true, __ATOMIC_RELEASE);
        }
    }
    pthread_mutex_unlock(&lock);

    if (status == Z_MEM_ERROR) {
        return LXB_STATUS_ERROR_MEMORY_ALLOCATION;
    }
    return status == Z_OK ? LXB_STATUS_OK : LXB_STATUS_ERROR;
}

#endif /* LXB_HTML_TOKENIZER_PACKED_ENTITIES_H */
