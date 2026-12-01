#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "backend_internal.h"

static int exec_download(const char *url, const char *out) {
    pid_t pid = fork();
    if (pid == 0) {
        execlp("curl", "curl", "-fsSL", "-o", out, url, (char *)NULL);
        execlp("wget2", "wget2", "-q", "-O", out, url, (char *)NULL);
        execlp("wget", "wget", "-q", "-O", out, url, (char *)NULL);
        _exit(127);
    }
    if (pid < 0) return -1;
    int wst;
    if (waitpid(pid, &wst, 0) < 0) return -1;
    return WIFEXITED(wst) && WEXITSTATUS(wst) == 0 ? 0 : -1;
}

static int is_url(const char *s) {
    return strncmp(s, "http://", 7) == 0 || strncmp(s, "https://", 8) == 0;
}

static char *read_all(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 8192, len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n;
    while ((n = fread(buf + len, 1, cap - len, f)) > 0) {
        len += n;
        if (len == cap) {
            char *nb = realloc(buf, cap * 2);
            if (!nb) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = nb;
            cap *= 2;
        }
    }
    fclose(f);
    buf[len] = 0;
    *len_out = len;
    return buf;
}

fpkg_status_t fpkg_repo_load(const fpkg_ctx_t *ctx, fpkg_repo_t *repo) {
    memset(repo, 0, sizeof(*repo));
    if (!ctx->repo[0]) return FPKG_ERR_NOT_FOUND;

    char local[600];
    int remote = is_url(ctx->repo);
    int temp_file = 0;
    if (remote) {
        if (fs_mkdir_p(ctx->cache) == 0 && access(ctx->cache, W_OK) == 0) {
            snprintf(local, sizeof(local), "%s/repo-index.json", ctx->cache);
        } else {
            snprintf(local, sizeof(local), "%s", FPKG_TMP_TEMPLATE);
            int fd = mkstemp(local);
            if (fd < 0) return util_errno_status();
            close(fd);
            temp_file = 1;
        }
        if (exec_download(ctx->repo, local) != 0) {
            if (temp_file) unlink(local);
            return FPKG_ERR_NETWORK;
        }
    } else {
        snprintf(local, sizeof(local), "%s", ctx->repo);
    }

    size_t len = 0;
    char *buf = read_all(local, &len);
    if (temp_file) unlink(local);
    if (!buf) return remote ? FPKG_ERR_NETWORK : FPKG_ERR_IO;

    char err[128];
    json_value_t *root = json_parse(buf, err, sizeof(err));
    free(buf);
    if (!root) return FPKG_ERR_IO;

    json_value_t *pkgs = json_object_get(root, "packages");
    if (!pkgs || pkgs->type != JSON_ARRAY) {
        json_free(root);
        return FPKG_ERR_IO;
    }

    for (size_t i = 0; i < pkgs->u.array.len; i++) {
        json_value_t *p = pkgs->u.array.items[i];
        const char *name = json_string(json_object_get(p, "name"));
        const char *version = json_string(json_object_get(p, "version"));
        const char *url = json_string(json_object_get(p, "url"));
        if (!name || !version || !url) continue;

        if (repo->count == repo->cap) {
            size_t nc = repo->cap ? repo->cap * 2 : 8;
            fpkg_repo_pkg_t *np = realloc(repo->pkgs, sizeof(*np) * nc);
            if (!np) {
                fpkg_repo_free(repo);
                json_free(root);
                return FPKG_ERR_IO;
            }
            repo->pkgs = np;
            repo->cap = nc;
        }
        fpkg_repo_pkg_t *rp = &repo->pkgs[repo->count];
        snprintf(rp->name, sizeof(rp->name), "%s", name);
        snprintf(rp->version, sizeof(rp->version), "%s", version);
        snprintf(rp->url, sizeof(rp->url), "%s", url);
        const char *sum = json_string(json_object_get(p, "checksum"));
        snprintf(rp->checksum, sizeof(rp->checksum), "%s", sum ? sum : "");
        repo->count++;
    }

    json_free(root);
    return FPKG_OK;
}

void fpkg_repo_free(fpkg_repo_t *repo) {
    free(repo->pkgs);
    memset(repo, 0, sizeof(*repo));
}

const fpkg_repo_pkg_t *fpkg_repo_find(const fpkg_repo_t *repo, const char *name) {
    const fpkg_repo_pkg_t *best = NULL;
    for (size_t i = 0; i < repo->count; i++) {
        if (strcmp(repo->pkgs[i].name, name)) continue;
        if (!best || fpkg_version_compare(repo->pkgs[i].version, best->version) > 0)
            best = &repo->pkgs[i];
    }
    return best;
}

fpkg_status_t repo_download(const fpkg_ctx_t *ctx, const fpkg_repo_pkg_t *pkg, char *out_path, size_t outsz) {
    char local[800];
    if (fs_mkdir_p(ctx->cache) != 0) return util_errno_status();
    snprintf(local, sizeof(local), "%.520s/%.120s-%.60s.fpkg", ctx->cache, pkg->name, pkg->version);

    if (is_url(pkg->url)) {
        if (exec_download(pkg->url, local) != 0)
            return FPKG_ERR_NETWORK;
    } else {
        if (fs_copy_file(pkg->url, local) != 0)
            return FPKG_ERR_IO;
    }

    if (pkg->checksum[0]) {
        char sum[65];
        if (!sha256_file(local, sum) || strcmp(sum, pkg->checksum) != 0)
            return FPKG_ERR_INVALID_PACKAGE;
    }

    snprintf(out_path, outsz, "%s", local);
    return FPKG_OK;
}

fpkg_status_t fpkg_fetch(fpkg_ctx_t *ctx, const char *pkg, char *out_path, size_t outsz) {
    fpkg_repo_t repo;
    fpkg_status_t st = fpkg_repo_load(ctx, &repo);
    if (st != FPKG_OK) return st;

    const fpkg_repo_pkg_t *rp = fpkg_repo_find(&repo, pkg);
    if (!rp) {
        fpkg_repo_free(&repo);
        return FPKG_ERR_NOT_FOUND;
    }

    st = repo_download(ctx, rp, out_path, outsz);
    fpkg_repo_free(&repo);
    return st;
}

fpkg_status_t fpkg_update(fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len) {
    fpkg_repo_t repo;
    fpkg_status_t st = fpkg_repo_load(ctx, &repo);
    if (st != FPKG_OK) {
        *out_len = 0;
        return st;
    }

    size_t n = 0;
    db_list(ctx, NULL, 0, &n);
    fpkg_pkg_info_t *pkgs = NULL;
    if (n) {
        pkgs = malloc(sizeof(*pkgs) * n);
        if (!pkgs) {
            fpkg_repo_free(&repo);
            return FPKG_ERR_IO;
        }
        db_list(ctx, pkgs, n, &n);
    }

    size_t avail = 0;
    for (size_t i = 0; i < n; i++) {
        const fpkg_repo_pkg_t *rp = fpkg_repo_find(&repo, pkgs[i].name);
        if (rp && fpkg_version_compare(rp->version, pkgs[i].version) > 0) {
            if (out && avail < cap) {
                snprintf(out[avail].name, sizeof(out[avail].name), "%s", pkgs[i].name);
                snprintf(out[avail].version, sizeof(out[avail].version), "%s", rp->version);
                out[avail].deps[0] = 0;
                out[avail].checksum[0] = 0;
            }
            avail++;
        }
    }

    free(pkgs);
    fpkg_repo_free(&repo);
    *out_len = avail;
    return FPKG_OK;
}
