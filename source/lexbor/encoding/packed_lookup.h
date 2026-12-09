#ifndef LEXBOR_ENCODING_PACKED_LOOKUP_H
#define LEXBOR_ENCODING_PACKED_LOOKUP_H

typedef struct {
    void *map;
    bool corrupt;
} lxb_encoding_map_state_t;

#define LXB_ENCODING_MAP(name, status) name ## _get(status)
#define LXB_ENCODING_AT(name, offset) name ## _at(offset)

#define LXB_ENCODING_LOOKUP(type, name, count)                                 \
    extern lxb_encoding_map_state_t name ## _cache;                                               \
    type *name ## _prepare(lxb_status_t *status);                              \
                                                                               \
    static inline type *name ## _get(lxb_status_t *status)                     \
    {                                                                          \
        type *map = __atomic_load_n(&name ## _cache.map, __ATOMIC_ACQUIRE);        \
        return map != NULL ? map : name ## _prepare(status);                   \
    }                                                                          \
                                                                               \
    static inline int32_t name ## _at(size_t index)                            \
    {                                                                          \
        lxb_status_t status;                                                   \
        const type *map = name ## _get(&status);                               \
        return map != NULL ? (int32_t) map[index] : -(int32_t) status;         \
    }

#endif /* LEXBOR_ENCODING_PACKED_LOOKUP_H */
