/* xlsxgen.c — a small DSL compiler that emits a valid .xlsx (Excel) file.
 *
 * Language (xlsxbuild):
 *   - `sheet "name"` starts a new worksheet (multiple supported)
 *   - `cell R C value` — a cell (unquoted number = numeric, quoted = text)
 *   - `formula R C =SUM(...)` — a formula cell
 *   - `header R C "text"` — a bold header cell
 *   - `width C n` — set the width of column C (only for the current sheet)
 *   - `#` comments; quoted strings may contain spaces.
 *
 * Reuses the shared ZIP writer + string builder (core_zip, core_build).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_zip.h"
#include "core_build.h"

#define MAXTOK 8
#define TOKLEN 256
#define MAXSHEET 16
#define MAXCELL 4096
#define MAXCOLW 256

typedef struct { char tok[MAXTOK][TOKLEN]; int nt; long line; } Line;
typedef struct { int r, c; char *v; int is_formula; int is_header; } Cell;
typedef struct { char name[128]; Cell cells[MAXCELL]; int nc; float colw[MAXCOLW]; } Sheet;

static const char *g_file = "<stdin>";
static int g_err = 0;
static Sheet g_sheets[MAXSHEET];
static int g_nsheets = 0;
static int g_cur = 0;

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
static void cell_add(int r, int c, const char *v, int formula, int header) {
    Sheet *sh = &g_sheets[g_cur];
    if (sh->nc >= MAXCELL) return;
    Cell *cl = &sh->cells[sh->nc++];
    cl->r = r; cl->c = c; cl->v = dup_s(v); cl->is_formula = formula; cl->is_header = header;
}
static void col_letter(int c, char *out) {
    int len = 0; char tmp[8];
    while (c > 0) { int m = (c-1)%26; tmp[len++] = (char)('A'+m); c = (c-1)/26; }
    for (int i=0;i<len;i++) out[i] = tmp[len-1-i];
    out[len] = 0;
}
static int sheet_maxrow(Sheet *sh) {
    int mr = 0;
    for (int i=0;i<sh->nc;i++) if (sh->cells[i].r > mr) mr = sh->cells[i].r;
    return mr;
}
static char *sheet_xml(Sheet *sh) {
    SB b = {0};
    sb_str(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">");
    /* column widths */
    int anyw = 0;
    for (int c=1;c<MAXCOLW;c++) if (sh->colw[c] > 0) anyw = 1;
    if (anyw) {
        sb_str(&b, "<cols>");
        for (int c=1;c<MAXCOLW;c++) if (sh->colw[c] > 0) {
            sb_str(&b, "<col min=\""); sb_num(&b,c); sb_str(&b,"\" max=\""); sb_num(&b,c);
            sb_str(&b,"\" width=\""); sb_num(&b,(long)(sh->colw[c]*256)); sb_str(&b,"\" customWidth=\"1\"/>");
        }
        sb_str(&b, "</cols>");
    }
    sb_str(&b, "<sheetData>");
    int maxr = sheet_maxrow(sh);
    for (int r=1;r<=maxr;r++) {
        int any = 0;
        for (int i=0;i<sh->nc;i++) if (sh->cells[i].r == r) any = 1;
        if (!any) continue;
        sb_str(&b, "<row r=\""); sb_num(&b,r); sb_str(&b,"\">");
        for (int i=0;i<sh->nc;i++) {
            Cell *cl = &sh->cells[i];
            if (cl->r != r) continue;
            char cltr[8]; col_letter(cl->c, cltr);
            sb_str(&b, "<c r=\""); sb_str(&b,cltr); sb_num(&b,r); sb_str(&b,"\"");
            if (cl->is_header) sb_str(&b, " s=\"1\"");
            if (cl->is_formula) {
                sb_str(&b, " t=\"str\"><f>"); sb_esc(&b, cl->v); sb_str(&b, "</f></c>");
            } else if (is_num(cl->v)) {
                sb_str(&b, "><v>"); sb_str(&b, cl->v); sb_str(&b, "</v></c>");
            } else {
                sb_str(&b, " t=\"inlineStr\"><is><t>"); sb_esc(&b, cl->v); sb_str(&b, "</t></is></c>");
            }
        }
        sb_str(&b, "</row>");
    }
    sb_str(&b, "</sheetData></worksheet>");
    return sb_done(&b);
}
static char *styles_xml(void) {
    return strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><fonts count=\"2\"><font/><font><b/></font></fonts><fills count=\"1\"><fill><patternFill patternType=\"none\"/></fill></fills><borders count=\"1\"><border/></borders><cellStyleXfs count=\"1\"><xf/></cellStyleXfs><cellXfs count=\"2\"><xf xfId=\"0\"/><xf xfId=\"0\" applyFont=\"1\" fontId=\"1\"/></cellXfs></styleSheet>");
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

    int cap = 256, n = 0;
    Line *lines = malloc((size_t)cap * sizeof(Line));
    char buf[2048];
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

    memset(g_sheets, 0, sizeof g_sheets);
    g_nsheets = 0; g_cur = 0;
    /* If no `sheet` line appears, seed one default sheet. */
    int seen_sheet = 0;
    for (int i=0;i<n;i++) if (!strcmp(lines[i].tok[0],"sheet")) seen_sheet = 1;
    if (!seen_sheet) {
        snprintf(g_sheets[0].name, sizeof g_sheets[0].name, "Sheet1");
        g_nsheets = 1; g_cur = 0;
    }

    for (int i=0;i<n;i++) {
        Line *ln = &lines[i];
        const char *kw = ln->tok[0];
        if (!strcmp(kw,"sheet") && ln->nt>=2) {
            if (g_nsheets < MAXSHEET) {
                snprintf(g_sheets[g_nsheets].name, sizeof g_sheets[g_nsheets].name, "%s", ln->tok[1]);
                g_cur = g_nsheets;
                g_nsheets++;
            }
        } else if (!strcmp(kw,"cell") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            if (r<1) r=1;
            if (c<1) c=1;
            cell_add(r,c,ln->tok[3],0,0);
        } else if (!strcmp(kw,"formula") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            if (r<1) r=1;
            if (c<1) c=1;
            cell_add(r,c,ln->tok[3],1,0);
        } else if (!strcmp(kw,"header") && ln->nt>=4) {
            int r=atoi(ln->tok[1]), c=atoi(ln->tok[2]);
            if (r<1) r=1;
            if (c<1) c=1;
            cell_add(r,c,ln->tok[3],0,1);
        } else if (!strcmp(kw,"width") && ln->nt>=3) {
            int c=atoi(ln->tok[1]);
            if (c>=1 && c<MAXCOLW) g_sheets[g_cur].colw[c] = (float)atof(ln->tok[2]);
        } else {
            diag(ln->line, "unknown statement");
        }
    }

    /* ---- package the xlsx ---- */
    mz_zip_archive z;
    memset(&z,0,sizeof z);
    if (!mz_zip_writer_init_file(&z, out, 0)) { fprintf(stderr,"xlsxgen: cannot create %s\n",out); return 1; }
    char *s;

    SB ct={0};
    sb_str(&ct,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>");
    for (int i=0;i<g_nsheets;i++) {
        sb_str(&ct,"<Override PartName=\"/xl/worksheets/sheet");
        sb_num(&ct,i+1);
        sb_str(&ct,".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>");
    }
    sb_str(&ct,"<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/></Types>");
    s=sb_done(&ct); mz_zip_writer_add_mem(&z,"[Content_Types].xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB rr={0};
    sb_str(&rr,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    s=sb_done(&rr); mz_zip_writer_add_mem(&z,"_rels/.rels",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB wb={0};
    sb_str(&wb,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>");
    for (int i=0;i<g_nsheets;i++) {
        sb_str(&wb,"<sheet name=\"");
        sb_esc(&wb,g_sheets[i].name);
        sb_str(&wb,"\" sheetId=\""); sb_num(&wb,i+1);
        sb_str(&wb,"\" r:id=\"rId"); sb_num(&wb,i+1); sb_str(&wb,"\"/>");
    }
    sb_str(&wb,"</sheets></workbook>");
    s=sb_done(&wb); mz_zip_writer_add_mem(&z,"xl/workbook.xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    SB wr={0};
    sb_str(&wr,"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    for (int i=0;i<g_nsheets;i++) {
        sb_str(&wr,"<Relationship Id=\"rId"); sb_num(&wr,i+1);
        sb_str(&wr,"\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet");
        sb_num(&wr,i+1); sb_str(&wr,".xml\"/>");
    }
    sb_str(&wr,"</Relationships>");
    s=sb_done(&wr); mz_zip_writer_add_mem(&z,"xl/_rels/workbook.xml.rels",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    for (int i=0;i<g_nsheets;i++) {
        char p[64];
        snprintf(p,sizeof p,"xl/worksheets/sheet%d.xml",i+1);
        s = sheet_xml(&g_sheets[i]);
        mz_zip_writer_add_mem(&z,p,s,strlen(s),MZ_DEFAULT_COMPRESSION);
        free(s);
    }

    s = styles_xml(); mz_zip_writer_add_mem(&z,"xl/styles.xml",s,strlen(s),MZ_DEFAULT_COMPRESSION); free(s);

    if (!mz_zip_writer_finalize_archive(&z)) { fprintf(stderr,"xlsxgen: finalize failed\n"); return 1; }
    mz_zip_writer_end(&z);

    for (int i=0;i<g_nsheets;i++)
        for (int j=0;j<g_sheets[i].nc;j++) free(g_sheets[i].cells[j].v);
    free(lines);
    printf("xlsxgen: wrote %s\n", out);
    return g_err ? 1 : 0;
}
