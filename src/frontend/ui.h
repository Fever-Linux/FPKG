#ifndef FPKG_UI_H
#define FPKG_UI_H

#include <stddef.h>

typedef struct {
    int color;
    int quiet;
} ui_opts_t;

void ui_init(const ui_opts_t *opts);
void ui_out(const char *fmt, ...);
void ui_ok(const char *fmt, ...);
void ui_info(const char *fmt, ...);
void ui_status(const char *fmt, ...);
void ui_warn(const char *fmt, ...);
void ui_error(const char *fmt, ...);
void ui_field(const char *label, const char *value);
void ui_fieldf(const char *label, const char *fmt, ...);
void ui_table(size_t cols, const char *const *rows, size_t nrows);
int ui_confirm(const char *fmt, ...);
void ui_banner(void);

#endif
