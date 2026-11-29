/* core_build.h — small dynamic string builder + shared writers used by the
 * pptx/docx/xlsx generators. */
#ifndef CORE_BUILD_H
#define CORE_BUILD_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *p; size_t n, cap; } SB;

void sb_grow(SB *s, size_t extra);
void sb_c(SB *s, char c);
void sb_mem(SB *s, const char *t, size_t len);
void sb_str(SB *s, const char *t);
void sb_num(SB *s, long v);
char *sb_done(SB *s);
void sb_esc(SB *s, const char *t);
char *dup_s(const char *s);

#endif
