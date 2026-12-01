#ifndef FPKG_BACKEND_H
#define FPKG_BACKEND_H

#include <stddef.h>

#ifndef FPKG_DEFAULT_REPO
#define FPKG_DEFAULT_REPO "https://mirror.kenraaliskuutteri.org/repo.json"
#endif

typedef enum {
    FPKG_OK = 0,
    FPKG_ERR_UNKNOWN,
    FPKG_ERR_INVALID_PACKAGE,
    FPKG_ERR_DEPENDENCY,
    FPKG_ERR_PERMISSION,
    FPKG_ERR_EXECUTION,
    FPKG_ERR_IO,
    FPKG_ERR_CONFLICT,
    FPKG_ERR_NETWORK,
    FPKG_ERR_NOT_FOUND
} fpkg_status_t;

typedef struct {
    char db_root[512];
    char cache[512];
    char repo[512];
    int verbose;
} fpkg_ctx_t;

typedef struct {
    char name[128];
    char version[64];
    char deps[512];
    char checksum[65];
    char type[16];
} fpkg_pkg_info_t;

typedef struct {
    char name[128];
    char version[64];
    char url[512];
    char checksum[65];
} fpkg_repo_pkg_t;

typedef struct {
    fpkg_repo_pkg_t *pkgs;
    size_t count;
    size_t cap;
} fpkg_repo_t;

/* lifecycle */
fpkg_status_t fpkg_init(fpkg_ctx_t *ctx, const char *db_root, int verbose);
fpkg_status_t fpkg_open_db(fpkg_ctx_t *ctx);

/* operations */
fpkg_status_t fpkg_install_fpkg(fpkg_ctx_t *ctx, const char *fpkg_file);
fpkg_status_t fpkg_install_dir(fpkg_ctx_t *ctx, const char *dir);
fpkg_status_t fpkg_install_pkg(fpkg_ctx_t *ctx, const char *package_name);
fpkg_status_t fpkg_remove(fpkg_ctx_t *ctx, const char *package_name);
fpkg_status_t fpkg_fetch(fpkg_ctx_t *ctx, const char *package_name, char *out_path, size_t outsz);
fpkg_status_t fpkg_update(fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len);
fpkg_status_t fpkg_upgrade(fpkg_ctx_t *ctx);

/* list */
fpkg_status_t fpkg_list(fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len);
int fpkg_is_installed(fpkg_ctx_t *ctx, const char *pkg);
fpkg_status_t fpkg_info(fpkg_ctx_t *ctx, const char *pkg, fpkg_pkg_info_t *info, char ***files, size_t *file_count);
void fpkg_free_filelist(char **files, size_t count);
void fpkg_free_pkg_list(fpkg_pkg_info_t *pkgs);

/* repo */
fpkg_status_t fpkg_repo_load(const fpkg_ctx_t *ctx, fpkg_repo_t *repo);
void fpkg_repo_free(fpkg_repo_t *repo);
const fpkg_repo_pkg_t *fpkg_repo_find(const fpkg_repo_t *repo, const char *name);

/* utils */
const char *fpkg_strerror(fpkg_status_t status);
int fpkg_version_compare(const char *a, const char *b);

#endif
