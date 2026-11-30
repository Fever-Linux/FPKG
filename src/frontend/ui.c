#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "ui.h"

#define C_RESET   "\033[0m"
#define C_RED     "\033[31m"
#define C_GREEN   "\033[32m"
#define C_YELLOW  "\033[33m"
#define C_BLUE    "\033[34m"
#define C_CYAN    "\033[36m"

static int g_color = 0;
static int g_quiet = 0;

static const char *cc(const char *code) {
    return g_color ? code : "";
}

void ui_init(const ui_opts_t *o) {
    g_color = o ? o->color : 0;
    g_quiet = o ? o->quiet : 0;
}

static void vmsg(const char *prefix, const char *code, const char *fmt, va_list ap) {
    fprintf(stderr, "%s%s%s", cc(code), prefix, cc(C_RESET));
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void ui_out(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    fputc('\n', stdout);
    va_end(ap);
}

void ui_ok(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vmsg("FPKG: ", C_GREEN, fmt, ap);
    va_end(ap);
}

void ui_info(const char *fmt, ...) {
    if (g_quiet) return;
    va_list ap;
    va_start(ap, fmt);
    vmsg("FPKG: ", C_BLUE, fmt, ap);
    va_end(ap);
}

void ui_status(const char *fmt, ...) {
    if (g_quiet) return;
    va_list ap;
    va_start(ap, fmt);
    vmsg("FPKG: ", C_CYAN, fmt, ap);
    va_end(ap);
}

void ui_warn(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vmsg("FPKG: Warning: ", C_YELLOW, fmt, ap);
    va_end(ap);
}

void ui_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vmsg("FPKG: Error: ", C_RED, fmt, ap);
    va_end(ap);
}

void ui_field(const char *label, const char *value) {
    printf("  %s%s%s: %s\n", cc(C_CYAN), label, cc(C_RESET), value);
}

void ui_fieldf(const char *label, const char *fmt, ...) {
    printf("  %s%s%s: ", cc(C_CYAN), label, cc(C_RESET));
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
    fputc('\n', stdout);
}

void ui_table(size_t cols, const char *const *rows, size_t nrows) {
    if (!nrows || !cols) return;
    size_t *w = calloc(cols, sizeof(*w));
    if (!w) return;

    for (size_t r = 0; r < nrows; r++)
        for (size_t c = 0; c < cols; c++) {
            size_t len = strlen(rows[r * cols + c]);
            if (len > w[c]) w[c] = len;
        }

    for (size_t r = 0; r < nrows; r++) {
        for (size_t c = 0; c < cols; c++) {
            if (c) fputc(' ', stdout);
            printf("%-*s", (int)w[c], rows[r * cols + c]);
        }
        fputc('\n', stdout);
    }
    free(w);
}

int ui_confirm(const char *fmt, ...) {
    fprintf(stderr, "%sFPKG: %s", cc(C_YELLOW), cc(C_RESET));
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, " %s[Y/n]%s ", cc(C_YELLOW), cc(C_RESET));
    fflush(stderr);

    char buf[16];
    if (!fgets(buf, sizeof(buf), stdin)) return 0;
    return buf[0] == '\n' || buf[0] == 'y' || buf[0] == 'Y';
}

void ui_banner(void) {
    printf("%s", cc(C_GREEN));
    printf("███████╗███████╗██╗   ██╗███████╗██████╗ ██████╗ ██╗  ██╗ ██████╗ \n");
    printf("██╔════╝██╔════╝██║   ██║██╔════╝██╔══██╗██╔══██╗██║ ██╔╝██╔════╝ \n");
    printf("█████╗  █████╗  ██║   ██║█████╗  ██████╔╝██████╔╝█████╔╝ ██║  ███╗\n");
    printf("██╔══╝  ██╔══╝  ╚██╗ ██╔╝██╔══╝  ██╔══██╗██╔═══╝ ██╔═██╗ ██║   ██║\n");
    printf("██║     ███████╗ ╚████╔╝ ███████╗██║  ██║██║     ██║  ██╗╚██████╔╝\n");
    printf("╚═╝     ╚══════╝  ╚═══╝  ╚══════╝╚═╝  ╚═╝╚═╝     ╚═╝  ╚═╝ ╚═════╝ \n");
    printf("%s", cc(C_RESET));
    printf("Welcome to FeverPKG!\n");
}
