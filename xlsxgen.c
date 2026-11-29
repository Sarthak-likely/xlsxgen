/* xlsxgen.c — a small DSL compiler that emits a valid .xlsx (Excel) file.
 *
 * Language (xlsxbuild):
 *   - flush-left statements: `sheet "name"`, `cell R C value`,
 *     `formula R C =SUM(...)`, `width C n`, `header R C "text"`
 *   - `#` comments; quoted strings may contain spaces.
 *
 * Reuses the shared ZIP writer + string builder in ../pptxgen/tools.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../pptxgen/tools/core_zip.h"
#include "../pptxgen/tools/core_build.h"

#define MAXTOK 8
#define TOKLEN 256

typedef struct { char tok[MAXTOK][TOKLEN]; int nt; long line; } Line;
typedef struct { int r, c; char *v; int is_formula; } Cell;

static const char *g_file = "<stdin>";
static int g_err = 0;
static SB g_sheet;        /* current sheet XML (sheetData) */
static Cell *g_cells;
static int g_nc, g_cc;
static int g_cur_sheet = 0;
static char g_sheetname[128] = "Sheet1";

static void diag(long line, const char *msg) {
    fprintf(stderr, "xlsxgen: %s:%ld: %s\n", g_file, line, msg);
    g_err++;
}
static void tokenize(const char *s, Line *ln) {
    int i = 0, k = 0;
    while (s[i] && k < MAXTOK) {
        while (s[i] == ' ' || s[i] == '\t') i++;
        if (!s[i]) break;
        int quoted = 0, j = 0;
        if (s[i] == '"') { quoted = 1; i++; }
        while (s[i] && (quoted ? s[i] != '"' : (s[i] != ' ' && s[i] != '\t')) && j < TOKLEN - 1) {
            if (quoted && s[i] == '\\' && s[i+1]) {
                char e = s[i+1];
                if (e == 'n') ln->tok[k][j++] = '\n';
                else if (e == 't') ln->tok[k][j++] = '\t';
                else if (e == '\\') ln->tok[k][j++] = '\\';
                else if (e == '"') ln->tok[k][j++] = '"';
                else { ln->tok[k][j++] = '\\'; ln->tok[k][j++] = e; }
                i += 2;
            } else ln->tok[k][j++] = s[i++];
        }
        if (quoted && s[i] == '"') i++;
        ln->tok[k][j] = 0;
        k++;
    }
    ln->nt = k;
}
static int is_num(const char *s) {
    if (!*s) return 0;
    char *end;
    strtod(s, &end);
    return *end == 0;
}
static void cell_add(int r, int c, const char *v, int is_formula) {
    if (g_nc >= g_cc) {
        g_cc = g_cc ? g_cc*2 : 64;
        g_cells = realloc(g_cells, (size_t)g_cc * sizeof(Cell));
    }
    Cell *cl = &g_cells[g_nc++];
    cl->r = r; cl->c = c; cl->v = dup_s(v); cl->is_formula = is_formula;
}
static char col_letter(int c, char *out) {
    /* 1-based column -> letters (A, B, ... Z, AA...) */
    int len = 0; char tmp[8];
    while (c > 0) { int m = (c-1)%26; tmp[len++] = (char)('A'+m); c = (c-1)/26; }
    for (int i=0;i<len;i++) out[i] = tmp[len-1-i];
    out[len] = 0;
    return 0;
}
static void write_sheet_cells(void) {
    /* group by row */
    int maxr = 0;
    for (int i=0;i<g_nc;i++) if (g_cells[i].r > maxr) maxr = g_cells[i].r;
    sb_str(&g_sheet, "<sheetData>");
    for (int r=1;r<=maxr;r++) {
        int any = 0;
        for (int i=0;i<g_nc;i++) if (g_cells[i].r == r) any = 1;
        if (!any) continue;
        sb_str(&g_sheet, "<row r=\""); sb_num(&g_sheet, r); sb_str(&g_sheet, "\">");
        for (int i=0;i<g_nc;i++) {
            Cell *cl = &g_cells[i];
            if (cl->r != r) continue;
            char cltr[8]; col_letter(cl->c, cltr);
            sb_str(&g_sheet, "<c r=\""); sb_str(&g_sheet, cltr); sb_num(&g_sheet, r); sb_str(&g_sheet, "\"");
            if (cl->is_formula) {
                sb_str(&g_sheet, " t=\"str\"><f>"); sb_esc(&g_sheet, cl->v); sb_str(&g_sheet, "</f></c>");
            } else if (is_num(cl->v)) {
                sb_str(&g_sheet, "><v>"); sb_str(&g_sheet, cl->v); sb_str(&g_sheet, "</v></c>");
            } else {
                sb_str(&g_sheet, " t=\"inlineStr\"><is><t>"); sb_esc(&g_sheet, cl->v); sb_str(&g_sheet, "</t></is></c>");
            }
        }
        sb_str(&g_sheet, "</row>");
    }
    sb_str(&g_sheet, "</sheetData>");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: xlsxgen <input.xlsxbuild> [output.xlsx]\n");
        return 1;
    }
    const char *in = argv[1];
    const char *out = argc > 2 ? argv[2] : "output.xlsx";
    FILE *f = fopen(in, "r");
    if (!f) { fprintf(stderr, "xlsxgen: cannot open %s\n", in); return 1; }

    Line *lines = malloc(256 * sizeof(Line));
    int n = 0, cap = 256;
    char buf[1024];
    while (fgets(buf, sizeof buf, f)) {
        size_t len = strlen(buf);
        while (len && (buf[len-1]=='\n'||buf[len-1]=='\r')) buf[--len]=0;
        const char *body = buf;
        while (*body==' '||*body=='\t') body++;
        if (*body=='#' || !*body) continue;
        if (n >= cap) { cap *= 2; lines = realloc(lines, (size_t)cap*sizeof(Line)); }
        Line *ln = &lines[n];
        memset(ln,0,sizeof *ln);
        ln->line = n+1;
        tokenize(body, ln);
        n++;
    }
    fclose(f);

    g_sheet.p = NULL; g_sheet.n = g_sheet.cap = 0;
    g_cells = NULL; g_nc = g_cc = 0;

    for (int i=0;i<n;i++) {
        Line *ln = &lines[i];
        const char *kw = ln->tok[0];
        if (!strcmp(kw,"sheet") && ln->nt>=2) {
            snprintf(g_sheetname,sizeof g_sheetname,"%s",ln->tok[1]);
            g_cur_sheet++;
        } else if (!strcmp(kw,"cell") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            if (r<1) r=1;
            if (c<1) c=1;
            cell_add(r,c,ln->tok[3],0);
        } else if (!strcmp(kw,"formula") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            cell_add(r,c,ln->tok[3],1);
        } else if (!strcmp(kw,"header") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            cell_add(r,c,ln->tok[3],0);
        } else if (!strcmp(kw,"width") && ln->nt>=3) {
            /* store column widths in a map — keep simple: ignore for basic gen */
            (void)ln;
        } else {
            diag(ln->line, "unknown statement");
        }
    }

    write_sheet_cells();

    /* ---- package the xlsx ---- */
    mz_zip_archive z;
    memset(&z,0,sizeof z);
    if (!mz_zip_writer_init_file(&z, out, 0)) { fprintf(stderr,"xlsxgen: cannot create %s\n",out); return 1; }

    char *s;
    SB ct={0};
    sb_str(&ct,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/><Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/></Types>");
    s=sb_done(&ct); mz_zip_writer_add_mem(&z,"[Content_Types].xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB rr={0};
    sb_str(&rr,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    s=sb_done(&rr); mz_zip_writer_add_mem(&z,"_rels/.rels",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB wb={0};
    sb_str(&wb,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets><sheet name=\"");
    sb_esc(&wb,g_sheetname);
    sb_str(&wb,"\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>");
    s=sb_done(&wb); mz_zip_writer_add_mem(&z,"xl/workbook.xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB wr={0};
    sb_str(&wr,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>");
    s=sb_done(&wr); mz_zip_writer_add_mem(&z,"xl/_rels/workbook.xml.rels",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB sh={0};
    sb_str(&sh,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">");
    sb_mem(&sh, g_sheet.p, g_sheet.n);
    sb_str(&sh,"</worksheet>");
    s=sb_done(&sh); mz_zip_writer_add_mem(&z,"xl/worksheets/sheet1.xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    if (!mz_zip_writer_finalize_archive(&z)) { fprintf(stderr,"xlsxgen: finalize failed\n"); return 1; }
    mz_zip_writer_end(&z);

    free(g_sheet.p);
    for (int i=0;i<g_nc;i++) free(g_cells[i].v);
    free(g_cells);
    free(lines);
    printf("xlsxgen: wrote %s\n", out);
    return g_err ? 1 : 0;
}
