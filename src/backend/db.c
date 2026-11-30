#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include "backend_internal.h"

static void path(char *out, const fpkg_ctx_t *ctx, const char *sub) {
    snprintf(out, 600, "%s/%s", ctx->db_root, sub);
}

static void filelist_path(char *out, const fpkg_ctx_t *ctx, const char *pkg);

fpkg_status_t db_init(const fpkg_ctx_t *ctx) {
    if (fs_mkdir_p(ctx->db_root) != 0) return util_errno_status();
    char f[600];
    path(f, ctx, "files");
    if (fs_mkdir_p(f) != 0) return util_errno_status();
    return FPKG_OK;
}

int db_lock(const fpkg_ctx_t *ctx) {
    char p[600];
    path(p, ctx, "lock");
    int fd = open(p, O_CREAT | O_RDWR, 0600);
    if (fd < 0) return -1;
    if (flock(fd, LOCK_EX) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void db_unlock(int fd) {
    if (fd >= 0) {
        flock(fd, LOCK_UN);
        close(fd);
    }
}

int db_has(const fpkg_ctx_t *ctx, const char *name) {
    char p[600];
    path(p, ctx, "installed.db");
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    char line[1024];
    size_t nlen = strlen(name);
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, name, nlen) == 0 && line[nlen] == '|') {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}

static void deps_to_csv(char *out, size_t max, const fpkg_pkg_t *a) {
    size_t off = 0;
    for (size_t i = 0; i < a->dep_count && off < max - 1; i++) {
        if (i) out[off++] = ',';
        size_t dl = strlen(a->deps[i]);
        if (off + dl >= max) dl = max - 1 - off;
        memcpy(out + off, a->deps[i], dl);
        off += dl;
    }
    out[off] = 0;
}

fpkg_status_t db_add(const fpkg_ctx_t *ctx, const fpkg_pkg_t *a) {
    char p[600], t[600];
    path(p, ctx, "installed.db");
    path(t, ctx, "installed.tmp");

    FILE *out = fopen(t, "w");
    if (!out) return FPKG_ERR_IO;

    FILE *in = fopen(p, "r");
    if (in) {
        char line[1024];
        size_t nlen = strlen(a->name);
        while (fgets(line, sizeof(line), in)) {
            if (!(strncmp(line, a->name, nlen) == 0 && line[nlen] == '|'))
                fputs(line, out);
        }
        fclose(in);
    }

    char deps[512];
    deps_to_csv(deps, sizeof(deps), a);
    fprintf(out, "%s|%s|%s|%s|%s\n", a->name, a->version, deps, a->checksum,
            a->type[0] ? a->type : "native");
    fclose(out);

    if (rename(t, p) != 0) return FPKG_ERR_IO;
    return FPKG_OK;
}

fpkg_status_t db_remove(const fpkg_ctx_t *ctx, const char *name) {
    char p[600], t[600];
    path(p, ctx, "installed.db");
    path(t, ctx, "installed.tmp");

    FILE *in = fopen(p, "r");
    if (!in) return FPKG_ERR_IO;
    FILE *out = fopen(t, "w");
    if (!out) {
        fclose(in);
        return FPKG_ERR_IO;
    }

    char line[1024];
    size_t nlen = strlen(name);
    while (fgets(line, sizeof(line), in)) {
        int match = strncmp(line, name, nlen) == 0 && line[nlen] == '|';
        if (!match) fputs(line, out);
    }

    fclose(in);
    fclose(out);
    rename(t, p);

    char list[600];
    filelist_path(list, ctx, name);
    unlink(list);
    return FPKG_OK;
}

fpkg_status_t db_list(const fpkg_ctx_t *ctx, fpkg_pkg_info_t *out, size_t cap, size_t *out_len) {
    char p[600];
    path(p, ctx, "installed.db");
    FILE *f = fopen(p, "r");
    if (!f) {
        *out_len = 0;
        return FPKG_OK;
    }

    size_t i = 0;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len && (line[len-1] == '\n' || line[len-1] == '\r'))
            line[--len] = 0;
        if (!len) continue;

        char *name = line;
        char *v = strchr(name, '|');
        if (!v) continue;
        *v = 0;
        v++;
        char *deps = strchr(v, '|');
        char *sum = NULL;
        char *type = NULL;
        if (deps) {
            *deps = 0;
            deps++;
            sum = strchr(deps, '|');
            if (sum) {
                *sum = 0;
                sum++;
                type = strchr(sum, '|');
                if (type) {
                    *type = 0;
                    type++;
                }
            }
        }

        if (out && i < cap) {
            snprintf(out[i].name, sizeof(out[i].name), "%s", name);
            snprintf(out[i].version, sizeof(out[i].version), "%s", v);
            snprintf(out[i].deps, sizeof(out[i].deps), "%s", deps ? deps : "");
            snprintf(out[i].checksum, sizeof(out[i].checksum), "%s", sum ? sum : "");
            snprintf(out[i].type, sizeof(out[i].type), "%s", (type && type[0]) ? type : "native");
        }
        i++;
    }

    fclose(f);
    *out_len = i;
    return FPKG_OK;
}

static void filelist_path(char *out, const fpkg_ctx_t *ctx, const char *pkg) {
    char dir[600];
    path(dir, ctx, "files");
    snprintf(out, 600, "%.500s/%.90s.list", dir, pkg);
}

fpkg_status_t db_write_filelist(const fpkg_ctx_t *ctx, const char *pkg, char **files, size_t count) {
    char p[600];
    filelist_path(p, ctx, pkg);

    FILE *f = fopen(p, "w");
    if (!f) return FPKG_ERR_IO;

    for (size_t i = 0; i < count; i++)
        fprintf(f, "%s\n", files[i]);

    fclose(f);
    return FPKG_OK;
}

fpkg_status_t db_read_filelist(const fpkg_ctx_t *ctx, const char *pkg, char ***files, size_t *count) {
    char p[600];
    filelist_path(p, ctx, pkg);

    FILE *f = fopen(p, "r");
    if (!f) return FPKG_ERR_IO;

    char **out = NULL;
    size_t n = 0;
    char line[512];

    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        if (len && line[len-1] == '\n') line[len-1] = 0;

        char **nf = realloc(out, sizeof(char *) * (n + 1));
        if (!nf) {
            for (size_t i = 0; i < n; i++) free(out[i]);
            free(out);
            fclose(f);
            return FPKG_ERR_IO;
        }
        out = nf;
        out[n] = strdup(line);
        if (!out[n]) {
            for (size_t i = 0; i < n; i++) free(out[i]);
            free(out);
            fclose(f);
            return FPKG_ERR_IO;
        }
        n++;
    }

    fclose(f);
    *files = out;
    *count = n;
    return FPKG_OK;
}