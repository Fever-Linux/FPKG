#include <stdlib.h>
#include <string.h>
#include "backend_internal.h"

fpkg_status_t fpkg_list(fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len) {
    return db_list(ctx, out, cap, out_len);
}

int fpkg_is_installed(fpkg_ctx_t *ctx, const char *pkg) {
    return db_has(ctx, pkg);
}

fpkg_status_t fpkg_info(fpkg_ctx_t *ctx, const char *pkg, fpkg_pkg_info_t *info, char ***files, size_t *file_count) {
    size_t n = 0;
    fpkg_status_t st = db_list(ctx, NULL, 0, &n);
    if (st != FPKG_OK) return st;

    fpkg_pkg_info_t *pkgs = NULL;
    if (n) {
        pkgs = malloc(sizeof(*pkgs) * n);
        if (!pkgs) return FPKG_ERR_IO;
        st = db_list(ctx, pkgs, n, &n);
        if (st != FPKG_OK) {
            free(pkgs);
            return st;
        }
    }

    size_t i;
    for (i = 0; i < n; i++)
        if (!strcmp(pkgs[i].name, pkg)) break;
    if (i == n) {
        free(pkgs);
        return FPKG_ERR_NOT_FOUND;
    }

    *info = pkgs[i];
    free(pkgs);
    return db_read_filelist(ctx, pkg, files, file_count);
}

void fpkg_free_filelist(char **files, size_t count) {
    if (!files) return;
    for (size_t i = 0; i < count; i++) free(files[i]);
    free(files);
}

void fpkg_free_pkg_list(fpkg_pkg_info_t *pkgs) {
    free(pkgs);
}
