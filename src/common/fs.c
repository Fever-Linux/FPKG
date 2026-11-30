#define _GNU_SOURCE

#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include "backend_internal.h"

int fs_exists(const char *p) {
    return access(p, F_OK) == 0;
}

int fs_mkdir_p(const char *path) {
    char tmp[512];
    size_t plen = strlen(path);
    if (plen >= sizeof(tmp)) return -1;
    memcpy(tmp, path, plen + 1);
    for (char *p = tmp[0] == '/' ? tmp + 1 : tmp;; p++) {
        if (*p == '/' || *p == 0) {
            char save = *p;
            *p = 0;
            if (*tmp && mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                *p = save;
                return -1;
            }
            *p = save;
            if (!save) break;
        }
    }
    return 0;
}

int fs_copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    char buf[8192];
    size_t n;
    int ok = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = -1;
            break;
        }
    }
    if (ferror(in)) ok = -1;
    fclose(in);
    fclose(out);
    return ok;
}

int fs_remove_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) return unlink(path) == 0 ? 0 : -1;
    struct dirent *e;
    int ok = 0;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[512];
        snprintf(s, sizeof(s), "%s/%s", path, e->d_name);
        if (fs_remove_tree(s) != 0) ok = -1;
    }
    closedir(d);
    if (rmdir(path) != 0) ok = -1;
    return ok;
}

static int dirent_is_dir(const char *path, const struct dirent *e) {
    if (e->d_type == DT_DIR) return 1;
    if (e->d_type == DT_REG) return 0;
    struct stat sb;
    return lstat(path, &sb) == 0 && S_ISDIR(sb.st_mode);
}

static int dirent_is_symlink(const char *path, const struct dirent *e) {
    if (e->d_type == DT_LNK) return 1;
    if (e->d_type != DT_UNKNOWN) return 0;
    struct stat sb;
    return lstat(path, &sb) == 0 && S_ISLNK(sb.st_mode);
}

static int in_list(const char *p, char **skip, size_t skip_count) {
    for (size_t i = 0; i < skip_count; i++)
        if (skip[i] && strcmp(skip[i], p) == 0) return 1;
    return 0;
}

static int walk(const char *src, const char *dst, char ***files, size_t *count) {
    DIR *d = opendir(src);
    if (!d) return 0;
    struct dirent *e;
    fs_mkdir_p(dst);

    int ok = 1;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[512], t[512];
        snprintf(s, sizeof(s), "%s/%s", src, e->d_name);
        snprintf(t, sizeof(t), "%s/%s", dst, e->d_name);

        if (dirent_is_dir(s, e)) {
            if (!walk(s, t, files, count)) ok = 0;
        } else if (dirent_is_symlink(s, e)) {
            char target[1024];
            ssize_t n = readlink(s, target, sizeof(target) - 1);
            if (n < 0) {
                ok = 0;
                continue;
            }
            target[n] = 0;
            unlink(t);
            if (symlink(target, t) != 0) {
                ok = 0;
                continue;
            }
            char **nf = realloc(*files, sizeof(char *) * ((*count) + 1));
            if (!nf) {
                ok = 0;
                continue;
            }
            *files = nf;
            (*files)[*count] = strdup(t);
            if (!(*files)[*count]) {
                ok = 0;
                continue;
            }
            (*count)++;
        } else {
            FILE *in = fopen(s, "rb");
            if (!in) {
                ok = 0;
                continue;
            }
            FILE *out = fopen(t, "wb");
            if (!out) {
                fclose(in);
                ok = 0;
                continue;
            }
            char buf[4096];
            size_t n;
            int bad = 0;
            while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
                if (fwrite(buf, 1, n, out) != n) {
                    bad = 1;
                    break;
                }
            }
            if (ferror(in)) bad = 1;
            fclose(in);
            fclose(out);
            if (bad) {
                ok = 0;
                continue;
            }

            /* Keep the source mode so installed programs stay executable. */
            struct stat sb;
            if (stat(s, &sb) == 0)
                chmod(t, sb.st_mode & 07777);

            char **nf = realloc(*files, sizeof(char *) * ((*count) + 1));
            if (!nf) {
                ok = 0;
                continue;
            }
            *files = nf;
            (*files)[*count] = strdup(t);
            if (!(*files)[*count]) {
                ok = 0;
                continue;
            }
            (*count)++;
        }
    }
    closedir(d);
    return ok;
}

fpkg_status_t fs_copy_tree(const char *src, const char *dst, char ***files, size_t *count) {
    *files = NULL;
    *count = 0;
    return walk(src, dst, files, count) ? FPKG_OK : FPKG_ERR_IO;
}

fpkg_status_t fs_conflict_check(const char *src, const char *dst, char **skip, size_t skip_count) {
    DIR *d = opendir(src);
    if (!d) return FPKG_ERR_IO;
    struct dirent *e;
    fpkg_status_t st = FPKG_OK;
    while ((e = readdir(d)) && st == FPKG_OK) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[512], t[512];
        snprintf(s, sizeof(s), "%s/%s", src, e->d_name);
        snprintf(t, sizeof(t), "%s/%s", dst, e->d_name);
        if (dirent_is_dir(s, e)) {
            st = fs_conflict_check(s, t, skip, skip_count);
        } else if (!in_list(t, skip, skip_count) && fs_exists(t)) {
            st = FPKG_ERR_CONFLICT;
        }
    }
    closedir(d);
    return st;
}
