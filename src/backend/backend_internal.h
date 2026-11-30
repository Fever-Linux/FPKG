#ifndef FPKG_BACKEND_INTERNAL_H
#define FPKG_BACKEND_INTERNAL_H

#include "fpkg/backend.h"
#include "fpkg/json.h"
#include "fpkg/sha256.h"

#define FPKG_DEFAULT_DB_ROOT "/var/lib/feverpkg"
#define FPKG_TMP_TEMPLATE    "/tmp/fpkgXXXXXX"

typedef struct {
    char name[128];
    char version[64];
    char prefix[256];
    char checksum[65];
    char type[16];
    char appimage[128];
    char deps[8][128];
    size_t dep_count;
} fpkg_pkg_t;

/* db */
fpkg_status_t db_init(const fpkg_ctx_t *ctx);
int db_lock(const fpkg_ctx_t *ctx);
void db_unlock(int fd);
int db_has(const fpkg_ctx_t *ctx, const char *name);
fpkg_status_t db_add(const fpkg_ctx_t *ctx, const fpkg_pkg_t *a);
fpkg_status_t db_remove(const fpkg_ctx_t *ctx, const char *name);
fpkg_status_t db_list(const fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len);
fpkg_status_t db_write_filelist(const fpkg_ctx_t *ctx, const char *pkg, char **files, size_t count);
fpkg_status_t db_read_filelist(const fpkg_ctx_t *ctx, const char *pkg, char ***files, size_t *count);

/* pkg */
fpkg_status_t fpkg_pkg_parse(const char *json_path, fpkg_pkg_t *out);

/* fs */
int fs_exists(const char *path);
int fs_mkdir_p(const char *path);
int fs_remove_tree(const char *path);
int fs_copy_file(const char *src, const char *dst);
fpkg_status_t fs_copy_tree(const char *src, const char *dst, char ***files, size_t *count);
fpkg_status_t fs_conflict_check(const char *src, const char *dst, char **skip, size_t skip_count);

/* tar */
int tar_extract(const char *archive, const char *dst, char *sum_out);

/* util */
int util_is_root(void);
fpkg_status_t util_errno_status(void);

/* repo */
fpkg_status_t repo_download(const fpkg_ctx_t *ctx, const fpkg_repo_pkg_t *pkg, char *out_path, size_t outsz);

/* logging */
void fpkg_log_set_verbose(int v);
void fpkg_log_debug(const char *fmt, ...);
void fpkg_log_info(const char *fmt, ...);
void fpkg_log_warn(const char *fmt, ...);
void fpkg_log_error(const char *fmt, ...);

#endif