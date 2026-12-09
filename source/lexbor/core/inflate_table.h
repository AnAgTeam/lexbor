#ifndef LEXBOR_INFLATE_TABLE_H
#define LEXBOR_INFLATE_TABLE_H

#include <zlib.h>

static inline int
lexbor_inflate_table(const unsigned char *src, unsigned src_size,
                       void *dst, unsigned dst_size)
{
    z_stream stream = {0};

    stream.next_in = (Bytef *) src;
    stream.avail_in = src_size;
    stream.next_out = dst;
    stream.avail_out = dst_size;

    int status = inflateInit2(&stream, -MAX_WBITS);
    if (status != Z_OK) {
        return status;
    }

    status = inflate(&stream, Z_FINISH);
    int end_status = inflateEnd(&stream);
    if (status != Z_STREAM_END) {
        return status == Z_MEM_ERROR ? Z_MEM_ERROR : Z_DATA_ERROR;
    }
    if (stream.total_in != src_size || stream.total_out != dst_size) {
        return Z_DATA_ERROR;
    }
    return end_status;
}

#endif /* LEXBOR_INFLATE_TABLE_H */
