/* core_zip.c — implementation of the minimal ZIP writer shared by the
 * pptx/docx/xlsx generators. Produces valid ZIP archives with stored
 * (uncompressed) entries and a table-driven CRC32. */
#include "core_zip.h"

static mz_uint32 mz_crc_table[256];
static int mz_crc_init;
static void mz_crc_build(void){
    mz_uint i,j;
    for(i=0;i<256;i++){ mz_uint c=i; for(j=0;j<8;j++) c=(c&1)?(c>>1)^0xEDB88320u:(c>>1); mz_crc_table[i]=c; }
}
mz_uint32 mz_crc32(mz_uint32 crc, const void *p, size_t n){
    const unsigned char *q=(const unsigned char*)p;
    if(!mz_crc_init){ mz_crc_build(); mz_crc_init=1; }
    crc ^= 0xFFFFFFFFu;
    while(n--) crc = mz_crc_table[(crc ^ *q++) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

static size_t mz_sink(mz_zip_archive *z, const void *p, size_t n){
    if(z->f) return fwrite(p,1,n,z->f)==n ? n : 0;
    if(z->mem_len + n > z->mem_cap){
        size_t nc = z->mem_cap ? z->mem_cap : 1024;
        while(nc < z->mem_len + n) nc <<= 1;
        z->mem = realloc(z->mem, nc);
        z->mem_cap = nc;
    }
    memcpy(z->mem + z->mem_len, p, n);
    z->mem_len += n;
    return n;
}
static mz_uint64 mz_pos(mz_zip_archive *z){
    return z->f ? (mz_uint64)ftell(z->f) : (mz_uint64)z->mem_len;
}
static void mz_w16(unsigned char *d, mz_uint v){ d[0]=(unsigned char)(v&0xFF); d[1]=(unsigned char)((v>>8)&0xFF); }
static void mz_w32(unsigned char *d, mz_uint32 v){ d[0]=(unsigned char)(v&0xFF); d[1]=(unsigned char)((v>>8)&0xFF); d[2]=(unsigned char)((v>>16)&0xFF); d[3]=(unsigned char)((v>>24)&0xFF); }

static mz_bool mz_cd_push(mz_zip_archive *z, const char *name, mz_uint32 crc, mz_uint32 csize, mz_uint32 usize, mz_uint32 off){
    if(z->ncd >= z->cd_cap){
        z->cd_cap = z->cd_cap ? z->cd_cap*2 : 16;
        z->cd = realloc(z->cd, (size_t)z->cd_cap * sizeof(*z->cd));
    }
    struct mz_cd *e = &z->cd[z->ncd++];
    size_t l = strlen(name);
    e->name = malloc(l+1); memcpy(e->name,name,l+1);
    e->crc=crc; e->csize=csize; e->usize=usize; e->off=off;
    return 1;
}
static mz_bool mz_local_header(mz_zip_archive *z, const char *name, mz_uint32 crc, mz_uint32 csize, mz_uint32 usize){
    unsigned char h[30];
    size_t nl = strlen(name);
    mz_uint32 off = (mz_uint32)mz_pos(z);
    memset(h,0,sizeof h);
    mz_w32(h,0x04034b50u);
    mz_w16(h+4,20);
    mz_w16(h+6,0x0800);
    mz_w16(h+8,0);
    mz_w16(h+10,0); mz_w16(h+12,0x21);
    mz_w32(h+14,crc);
    mz_w32(h+18,csize);
    mz_w32(h+22,usize);
    mz_w16(h+26,(mz_uint)nl);
    mz_w16(h+28,0);
    if(mz_sink(z,h,sizeof h)!=sizeof h) return 0;
    if(mz_sink(z,name,nl)!=nl) return 0;
    return mz_cd_push(z,name,crc,csize,usize,off);
}

mz_bool mz_zip_writer_init_file(mz_zip_archive *z, const char *path, mz_uint64 reserve){
    (void)reserve;
    memset(z,0,sizeof *z);
    z->f = fopen(path,"wb");
    return z->f != NULL;
}
mz_bool mz_zip_writer_init_heap(mz_zip_archive *z, size_t reserve, size_t initial){
    (void)reserve; (void)initial;
    memset(z,0,sizeof *z);
    return 1;
}
mz_bool mz_zip_writer_add_mem(mz_zip_archive *z, const char *name, const void *buf, size_t size, mz_uint level){
    (void)level;
    mz_uint32 crc = mz_crc32(0,buf,size);
    if(!mz_local_header(z,name,crc,(mz_uint32)size,(mz_uint32)size)) return 0;
    return mz_sink(z,buf,size) == size;
}
mz_bool mz_zip_writer_add_file(mz_zip_archive *z, const char *name, const char *src, const void *comment, mz_uint16 csz, mz_uint level){
    (void)comment;(void)csz;(void)level;
    FILE *fs = fopen(src,"rb");
    if(!fs) return 0;
    unsigned char buf[8192];
    size_t n; mz_uint32 crc=0; mz_uint64 size=0;
    while((n=fread(buf,1,sizeof buf,fs))>0){ crc=mz_crc32(crc,buf,n); size+=n; }
    fclose(fs);
    if(!mz_local_header(z,name,crc,(mz_uint32)size,(mz_uint32)size)) return 0;
    fs=fopen(src,"rb"); if(!fs) return 0;
    mz_bool ok=1;
    while((n=fread(buf,1,sizeof buf,fs))>0){ if(mz_sink(z,buf,n)!=n){ ok=0; break; } }
    fclose(fs);
    return ok;
}
mz_bool mz_zip_writer_finalize_archive(mz_zip_archive *z){
    mz_uint32 cd_off = (mz_uint32)mz_pos(z);
    int i;
    for(i=0;i<z->ncd;i++){
        struct mz_cd *e=&z->cd[i];
        unsigned char h[46];
        size_t nl=strlen(e->name);
        memset(h,0,sizeof h);
        mz_w32(h,0x02014b50u);
        mz_w16(h+4,20); mz_w16(h+6,20);
        mz_w16(h+8,0x0800); mz_w16(h+10,0);
        mz_w16(h+12,0); mz_w16(h+14,0x21);
        mz_w32(h+16,e->crc);
        mz_w32(h+20,e->csize);
        mz_w32(h+24,e->usize);
        mz_w16(h+28,(mz_uint)nl);
        mz_w16(h+30,0); mz_w16(h+32,0); mz_w16(h+34,0);
        mz_w16(h+36,0); mz_w32(h+38,0);
        mz_w32(h+42,e->off);
        if(mz_sink(z,h,sizeof h)!=sizeof h) return 0;
        if(mz_sink(z,e->name,nl)!=nl) return 0;
    }
    z->cd_size = (mz_uint32)(mz_pos(z) - cd_off);
    {
        unsigned char eo[22];
        memset(eo,0,sizeof eo);
        mz_w32(eo,0x06054b50u);
        mz_w16(eo+4,0); mz_w16(eo+6,0);
        mz_w16(eo+8,(mz_uint)z->ncd); mz_w16(eo+10,(mz_uint)z->ncd);
        mz_w32(eo+12,z->cd_size);
        mz_w32(eo+16,cd_off);
        mz_w16(eo+20,0);
        if(mz_sink(z,eo,sizeof eo)!=sizeof eo) return 0;
    }
    return 1;
}
mz_bool mz_zip_writer_end(mz_zip_archive *z){
    if(z->f){ fclose(z->f); z->f=NULL; }
    if(z->cd){ for(int i=0;i<z->ncd;i++) free(z->cd[i].name); free(z->cd); z->cd=NULL; }
    if(z->mem){ free(z->mem); z->mem=NULL; }
    z->mem_len=z->mem_cap=0; z->ncd=0;
    return 1;
}
mz_bool mz_zip_writer_finalize_heap_archive(mz_zip_archive *z, void **ppBuf, size_t *pSize){
    if(!mz_zip_writer_finalize_archive(z)) return 0;
    *ppBuf = z->mem;
    *pSize = z->mem_len;
    z->mem = NULL; z->mem_len = z->mem_cap = 0;
    return 1;
}
