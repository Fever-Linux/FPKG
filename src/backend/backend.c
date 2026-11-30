#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "backend_internal.h"

fpkg_status_t fpkg_init(fpkg_ctx_t *ctx, const char *db_root, int verbose) {
    if (!ctx) return FPKG_ERR_UNKNOWN;

    ctx->verbose = verbose;
    fpkg_log_set_verbose(verbose);

    const char *root = db_root ? db_root : FPKG_DEFAULT_DB_ROOT;
    snprintf(ctx->db_root, sizeof(ctx->db_root), "%s", root);
    snprintf(ctx->cache, sizeof(ctx->cache), "%s/cache", root);

    const char *repo = getenv("FPKG_REPO");
    if (repo)
        snprintf(ctx->repo, sizeof(ctx->repo), "%s", repo);
    else
        ctx->repo[0] = 0;

    return FPKG_OK;
}

/* Create the database and cache directories and make sure they are writable.
   Only commands that need the database call this, so read-only commands
   (help, list, ...) keep working without root access. */
fpkg_status_t fpkg_open_db(fpkg_ctx_t *ctx) {
    fpkg_status_t st = db_init(ctx);
    if (st != FPKG_OK) return st;
    if (fs_mkdir_p(ctx->cache) != 0) return util_errno_status();

    int fd = db_lock(ctx);
    if (fd < 0) return util_errno_status();
    db_unlock(fd);
    return FPKG_OK;
}

const char *fpkg_strerror(fpkg_status_t s) {
    switch (s) {
        case FPKG_OK: return "ok";
        case FPKG_ERR_UNKNOWN: return "unknown error";
        case FPKG_ERR_INVALID_PACKAGE: return "invalid fpkg package";
        case FPKG_ERR_DEPENDENCY: return "unresolved dependency";
        case FPKG_ERR_PERMISSION: return "permission denied (need root)";
        case FPKG_ERR_EXECUTION: return "execution failed";
        case FPKG_ERR_IO: return "I/O error";
        case FPKG_ERR_CONFLICT: return "file conflict with another package";
        case FPKG_ERR_NETWORK: return "network error";
        case FPKG_ERR_NOT_FOUND: return "not found";
        default: return "unknown error, please report any issues at https://github.com/Kenraaliskuutteri/FeverPKG/issues";
    }
}
