/* core_build.c — implementation of the shared string builder and helpers. */
#include "core_build.h"

void sb_grow(SB *s, size_t extra) {
    size_t need = s->n + extra + 1;
    if (need > s->cap) {
        size_t nc = s->cap ? s->cap : 64;
        while (nc < need) nc <<= 1;
        s->p = realloc(s->p, nc);
        s->cap = nc;
    }
}
void sb_c(SB *s, char c) { sb_grow(s, 1); s->p[s->n++] = c; }
void sb_mem(SB *s, const char *t, size_t len) {
    sb_grow(s, len);
    memcpy(s->p + s->n, t, len);
    s->n += len;
}
void sb_str(SB *s, const char *t) { sb_mem(s, t, strlen(t)); }
void sb_num(SB *s, long v) {
    char b[32]; int l = snprintf(b, sizeof b, "%ld", v); sb_mem(s, b, (size_t)l);
}
char *sb_done(SB *s) { sb_grow(s, 0); s->p[s->n] = 0; return s->p; }
void sb_esc(SB *s, const char *t) {
    for (; *t; t++)
        switch (*t) {
            case '&': sb_str(s, "&amp;"); break;
            case '<': sb_str(s, "&lt;"); break;
            case '>': sb_str(s, "&gt;"); break;
            case '"': sb_str(s, "&quot;"); break;
            case '\'': sb_str(s, "&apos;"); break;
            default: sb_c(s, *t);
        }
}
char *dup_s(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    memcpy(p, s, n + 1);
    return p;
}
