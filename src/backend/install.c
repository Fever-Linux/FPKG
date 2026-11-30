#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "backend_internal.h"

static fpkg_status_t install_fpkg(fpkg_ctx_t *ctx, const char *fpkg_file, int depth);
static fpkg_status_t install_dir(fpkg_ctx_t *ctx, const char *dir, int depth);
static fpkg_status_t install_from_repo(fpkg_ctx_t *ctx, const char *pkg, int depth);

static int in_filelist(const char *p, char **files, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (files[i] && !strcmp(files[i], p)) return 1;
    return 0;
}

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

static void rollback_files(char **files, size_t count) {
    for (size_t i = 0; i < count; i++) {
        unlink(files[i]);
        remove_empty_parents(files[i]);
    }
}

static void prune_orphans(char **old_files, size_t old_count, char **new_files, size_t new_count) {
    for (size_t i = 0; i < old_count; i++) {
        if (!old_files[i]) continue;
        if (!in_filelist(old_files[i], new_files, new_count)) {
            unlink(old_files[i]);
            remove_empty_parents(old_files[i]);
        }
    }
}

static fpkg_status_t install_tree(fpkg_ctx_t *ctx, const char *root, const fpkg_pkg_t *pkg) {
    char payload[512];
    snprintf(payload, sizeof(payload), "%s/payload", root);
    if (!fs_exists(payload)) {
        snprintf(payload, sizeof(payload), "%s/files", root);
        if (!fs_exists(payload)) return FPKG_ERR_INVALID_PACKAGE;
    }

    if (fs_mkdir_p(pkg->prefix) != 0) return FPKG_ERR_IO;

    char **old_files = NULL;
    size_t old_count = 0;
    db_read_filelist(ctx, pkg->name, &old_files, &old_count);

    if (!strcmp(pkg->type, "appimage")) {
        char src[600], dst[600], link[600];
        snprintf(src, sizeof(src), "%.460s/%.127s", payload, pkg->appimage);
        snprintf(dst, sizeof(dst), "%.460s/%.127s", pkg->prefix, pkg->appimage);
        snprintf(link, sizeof(link), "/usr/local/bin/%.100s", pkg->name);

        if (!fs_exists(src)) {
            fpkg_free_filelist(old_files, old_count);
            return FPKG_ERR_INVALID_PACKAGE;
        }

        int old_has_dst = in_filelist(dst, old_files, old_count);
        int old_has_link = in_filelist(link, old_files, old_count);
        if ((fs_exists(dst) && !old_has_dst) || (fs_exists(link) && !old_has_link)) {
            fpkg_free_filelist(old_files, old_count);
            return FPKG_ERR_CONFLICT;
        }

        char *files[2];
        size_t count = 0;

        if (fs_copy_file(src, dst) != 0) {
            fpkg_free_filelist(old_files, old_count);
            return FPKG_ERR_IO;
        }
        chmod(dst, 0755);
        files[count++] = dst;

        unlink(link);
        if (symlink(dst, link) == 0)
            files[count++] = link;

        char **heap_files = malloc(sizeof(char *) * count);
        for (size_t i = 0; i < count; i++) heap_files[i] = strdup(files[i]);

        if (db_add(ctx, pkg) != FPKG_OK ||
            db_write_filelist(ctx, pkg->name, heap_files, count) != FPKG_OK) {
            rollback_files(heap_files, count);
            fpkg_free_filelist(heap_files, count);
            db_remove(ctx, pkg->name);
            fpkg_free_filelist(old_files, old_count);
            return FPKG_ERR_IO;
        }

        prune_orphans(old_files, old_count, files, count);
        fpkg_free_filelist(heap_files, count);
        fpkg_free_filelist(old_files, old_count);
        fpkg_log_info("installed %s %s", pkg->name, pkg->version);
        return FPKG_OK;
    }

    fpkg_status_t cst = fs_conflict_check(payload, pkg->prefix, old_files, old_count);
    if (cst != FPKG_OK) {
        fpkg_free_filelist(old_files, old_count);
        return cst;
    }

    char **files = NULL;
    size_t count = 0;
    if (fs_copy_tree(payload, pkg->prefix, &files, &count) != FPKG_OK) {
        rollback_files(files, count);
        fpkg_free_filelist(files, count);
        fpkg_free_filelist(old_files, old_count);
        return FPKG_ERR_IO;
    }

    if (db_add(ctx, pkg) != FPKG_OK ||
        db_write_filelist(ctx, pkg->name, files, count) != FPKG_OK) {
        rollback_files(files, count);
        fpkg_free_filelist(files, count);
        db_remove(ctx, pkg->name);
        fpkg_free_filelist(old_files, old_count);
        return FPKG_ERR_IO;
    }

    prune_orphans(old_files, old_count, files, count);
    fpkg_free_filelist(files, count);
    fpkg_free_filelist(old_files, old_count);
    fpkg_log_info("installed %s %s", pkg->name, pkg->version);
    return FPKG_OK;
}

static fpkg_status_t install_fpkg(fpkg_ctx_t *ctx, const char *fpkg_file, int depth) {
    if (depth > 16) return FPKG_ERR_DEPENDENCY;
    if (!util_is_root()) return FPKG_ERR_PERMISSION;

    fpkg_log_debug("installing %s", fpkg_file);

    char tmp[] = FPKG_TMP_TEMPLATE;
    if (!mkdtemp(tmp)) return FPKG_ERR_IO;

    char sum[65] = "";
    if (tar_extract(fpkg_file, tmp, sum) != FPKG_OK) {
        fs_remove_tree(tmp);
        return FPKG_ERR_INVALID_PACKAGE;
    }

    char json[512];
    snprintf(json, sizeof(json), "%s/fpkg.json", tmp);

    fpkg_pkg_t pkg;
    if (fpkg_pkg_parse(json, &pkg) != FPKG_OK) {
        fs_remove_tree(tmp);
        return FPKG_ERR_INVALID_PACKAGE;
    }

    if (pkg.checksum[0] && strcmp(sum, pkg.checksum) != 0) {
        fpkg_log_warn("checksum mismatch for %s", fpkg_file);
        fs_remove_tree(tmp);
        return FPKG_ERR_INVALID_PACKAGE;
    }

    for (size_t i = 0; i < pkg.dep_count; i++) {
        if (!db_has(ctx, pkg.deps[i])) {
            fpkg_status_t st = install_from_repo(ctx, pkg.deps[i], depth + 1);
            if (st != FPKG_OK) {
                fs_remove_tree(tmp);
                return st;
            }
        }
    }

    fpkg_status_t st = install_tree(ctx, tmp, &pkg);
    fs_remove_tree(tmp);
    return st;
}

static fpkg_status_t install_dir(fpkg_ctx_t *ctx, const char *dir, int depth) {
    if (depth > 16) return FPKG_ERR_DEPENDENCY;
    if (!util_is_root()) return FPKG_ERR_PERMISSION;

    fpkg_log_debug("installing directory %s", dir);

    char json[512];
    snprintf(json, sizeof(json), "%s/fpkg.json", dir);

    fpkg_pkg_t pkg;
    if (fpkg_pkg_parse(json, &pkg) != FPKG_OK) return FPKG_ERR_INVALID_PACKAGE;

    for (size_t i = 0; i < pkg.dep_count; i++) {
        if (!db_has(ctx, pkg.deps[i])) {
            fpkg_status_t st = install_from_repo(ctx, pkg.deps[i], depth + 1);
            if (st != FPKG_OK) return st;
        }
    }

    return install_tree(ctx, dir, &pkg);
}

fpkg_status_t fpkg_install_fpkg(fpkg_ctx_t *ctx, const char *fpkg_file) {
    int lk = db_lock(ctx);
    if (lk < 0) return FPKG_ERR_IO;
    fpkg_status_t st = install_fpkg(ctx, fpkg_file, 0);
    db_unlock(lk);
    return st;
}

fpkg_status_t fpkg_install_dir(fpkg_ctx_t *ctx, const char *dir) {
    int lk = db_lock(ctx);
    if (lk < 0) return FPKG_ERR_IO;
    fpkg_status_t st = install_dir(ctx, dir, 0);
    db_unlock(lk);
    return st;
}

static fpkg_status_t install_from_repo(fpkg_ctx_t *ctx, const char *pkg, int depth) {
    fpkg_repo_t repo;
    fpkg_status_t st = fpkg_repo_load(ctx, &repo);
    if (st != FPKG_OK) return st;

    const fpkg_repo_pkg_t *rp = fpkg_repo_find(&repo, pkg);
    if (!rp) {
        fpkg_repo_free(&repo);
        return FPKG_ERR_NOT_FOUND;
    }

    char path[512];
    st = repo_download(ctx, rp, path, sizeof(path));
    fpkg_repo_free(&repo);
    if (st != FPKG_OK) return st;

    return install_fpkg(ctx, path, depth);
}

fpkg_status_t fpkg_install_pkg(fpkg_ctx_t *ctx, const char *pkg) {
    int lk = db_lock(ctx);
    if (lk < 0) return FPKG_ERR_IO;
    fpkg_status_t st = install_from_repo(ctx, pkg, 0);
    db_unlock(lk);
    return st;
}

fpkg_status_t fpkg_upgrade(fpkg_ctx_t *ctx) {
    size_t n = 0;
    fpkg_status_t st = fpkg_update(ctx, NULL, 0, &n);
    if (st != FPKG_OK) return st;
    if (!n) return FPKG_OK;

    fpkg_pkg_info_t *up = malloc(sizeof(*up) * n);
    if (!up) return FPKG_ERR_IO;
    st = fpkg_update(ctx, up, n, &n);
    if (st != FPKG_OK) {
        free(up);
        return st;
    }

    int lk = db_lock(ctx);
    if (lk < 0) {
        free(up);
        return FPKG_ERR_IO;
    }
    for (size_t i = 0; i < n; i++) {
        st = install_from_repo(ctx, up[i].name, 0);
        if (st != FPKG_OK) break;
    }
    db_unlock(lk);
    free(up);
    return st;
}
