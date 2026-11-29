#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "backend_internal.h"

static void remove_empty_parents(const char *path) {
    char d[512];
    snprintf(d, sizeof(d), "%s", path);
    for (;;) {
        char *slash = strrchr(d, '/');
        if (!slash || slash == d) break;
        *slash = 0;
        if (strcmp(d, "/") == 0) break;
        if (rmdir(d) != 0) break;
    }
}

fpkg_status_t fpkg_remove(fpkg_ctx_t *ctx, const char *pkg) {
    if (!util_is_root()) return FPKG_ERR_PERMISSION;

    int lk = db_lock(ctx);
    if (lk < 0) return FPKG_ERR_IO;

    char **files = NULL;
    size_t count = 0;
    if (db_read_filelist(ctx, pkg, &files, &count) != FPKG_OK) {
        db_unlock(lk);
        return FPKG_ERR_NOT_FOUND;
    }

    for (size_t i = 0; i < count; i++) {
        unlink(files[i]);
        remove_empty_parents(files[i]);
    }

    fpkg_free_filelist(files, count);
    db_remove(ctx, pkg);
    db_unlock(lk);
    return FPKG_OK;
}
