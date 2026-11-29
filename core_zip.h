/* core_zip.h — minimal ZIP writer (stored entries + CRC32) shared by the
 * pptx/docx/xlsx generators. API-compatible with the functions we used from
 * miniz, so existing generator code links unchanged. */
#ifndef CORE_ZIP_H
#define CORE_ZIP_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef unsigned int mz_uint;
typedef uint16_t mz_uint16;
typedef uint32_t mz_uint32;
typedef uint64_t mz_uint64;
typedef int mz_bool;
#define MZ_DEFAULT_COMPRESSION (-1)

typedef struct {
    FILE *f;                 /* file sink (NULL when heap) */
    unsigned char *mem;      /* heap sink */
    size_t mem_len, mem_cap;
    struct mz_cd { char *name; mz_uint32 crc, csize, usize, off; } *cd;
    int ncd, cd_cap;
    mz_uint32 cd_size;
} mz_zip_archive;

mz_uint32 mz_crc32(mz_uint32 crc, const void *p, size_t n);
mz_bool mz_zip_writer_init_file(mz_zip_archive *z, const char *path, mz_uint64 reserve);
mz_bool mz_zip_writer_init_heap(mz_zip_archive *z, size_t reserve, size_t initial);
mz_bool mz_zip_writer_add_mem(mz_zip_archive *z, const char *name, const void *buf, size_t size, mz_uint level);
mz_bool mz_zip_writer_add_file(mz_zip_archive *z, const char *name, const char *src, const void *comment, mz_uint16 csz, mz_uint level);
mz_bool mz_zip_writer_finalize_archive(mz_zip_archive *z);
mz_bool mz_zip_writer_end(mz_zip_archive *z);
mz_bool mz_zip_writer_finalize_heap_archive(mz_zip_archive *z, void **ppBuf, size_t *pSize);

#endif
