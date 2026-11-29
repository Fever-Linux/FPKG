#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "backend_internal.h"

#define TAR_BLOCK 512

typedef struct {
    char name[100];
    char mode[8];
    char uid[8];
    char gid[8];
    char size[12];
    char mtime[12];
    char chksum[8];
    char typeflag;
    char linkname[100];
    char magic[6];
    char version[2];
    char uname[32];
    char gname[32];
    char devmajor[8];
    char devminor[8];
    char prefix[155];
    char pad[12];
} tar_header_t;

static long long octval(const char *p, size_t n) {
    if ((unsigned char)*p & 0x80) {
        unsigned long long v = (unsigned char)*p & 0x7f;
        for (size_t i = 1; i < n; i++)
            v = (v << 8) | (unsigned char)p[i];
        return (long long)v;
    }
    unsigned long long v = 0;
    for (size_t i = 0; i < n && p[i] >= '0' && p[i] <= '7'; i++)
        v = (v << 3) + (unsigned long long)(p[i] - '0');
    return (long long)v;
}

static int valid_checksum(const unsigned char *h) {
    unsigned int sum = 0;
    for (int i = 0; i < TAR_BLOCK; i++) {
        if (i >= 148 && i < 156) sum += ' ';
        else sum += h[i];
    }
    unsigned int stored = 0;
    for (int i = 0; i < 6; i++) {
        unsigned char ch = h[148 + i];
        if (ch < '0' || ch > '7') return 0;
        stored = (stored << 3) + (unsigned int)(ch - '0');
    }
    return stored == sum;
}

static int safe_path(const char *p) {
    if (p[0] == '/') return 0;
    const char *c = p;
    while (*c) {
        if (c[0] == '.' && c[1] == '.' && (c[2] == '/' || c[2] == 0)) return 0;
        c = strchr(c, '/');
        if (!c) break;
        c++;
    }
    return 1;
}

static int is_fpkg_json(const char *name) {
    const char *slash = strrchr(name, '/');
    return strcmp(slash ? slash + 1 : name, "fpkg.json") == 0;
}

static void pax_lookup(const char *data, size_t n, const char *key, char *out, size_t outsz) {
    size_t klen = strlen(key);
    const char *p = data;
    const char *end = data + n;
    while (p < end) {
        long long len = 0;
        const char *q = p;
        while (q < end && *q >= '0' && *q <= '9') {
            len = len * 10 + (*q - '0');
            q++;
        }
        if (q >= end || *q != ' ' || len <= 0 || p + len > end) break;
        const char *rec = q + 1;
        if ((long long)klen < len && memcmp(rec, key, klen) == 0 && rec[klen] == '=') {
            const char *v = rec + klen + 1;
            size_t vl = (size_t)((p + len - 1) - v);
            if (vl >= outsz) vl = outsz - 1;
            memcpy(out, v, vl);
            out[vl] = 0;
            return;
        }
        p += len;
    }
}

static int read_data(FILE *f, long long size, unsigned char **out, size_t *outlen) {
    *out = NULL;
    *outlen = 0;
    if (size < 0 || size > (1LL << 30)) return -1;
    unsigned char *buf = malloc((size_t)size + 1);
    if (!buf) return -1;
    if (size > 0 && fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        return -1;
    }
    *out = buf;
    *outlen = (size_t)size;
    long long pad = (TAR_BLOCK - (size % TAR_BLOCK)) % TAR_BLOCK;
    unsigned char tmp[512];
    while (pad > 0) {
        size_t take = pad < 512 ? (size_t)pad : 512;
        if (fread(tmp, 1, take, f) != take) return -1;
        pad -= (long long)take;
    }
    return 0;
}

static void mkdir_parents(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    char *slash = strrchr(tmp, '/');
    if (!slash) return;
    *slash = 0;
    fs_mkdir_p(tmp);
}

int tar_extract(const char *archive, const char *dst, char *sum_out) {
    FILE *f = fopen(archive, "rb");
    if (!f) return -1;

    sha256_ctx_t hctx;
    int hashing = sum_out != NULL;
    if (hashing) sha256_init(&hctx);

    unsigned char block[TAR_BLOCK];
    char longname[1024] = "";
    char longlink[1024] = "";
    int status = -1;

    for (;;) {
        if (fread(block, 1, TAR_BLOCK, f) != TAR_BLOCK) break;

        int zero = 1;
        for (int i = 0; i < TAR_BLOCK; i++) {
            if (block[i]) { zero = 0; break; }
        }
        if (zero) {
            status = 0;
            break;
        }
        if (!valid_checksum(block)) break;

        tar_header_t *h = (tar_header_t *)block;
        long long size = octval(h->size, 12);
        if (size < 0) break;

        char full[1024];
        if (h->prefix[0])
            snprintf(full, sizeof(full), "%s/%s", h->prefix, h->name);
        else
            snprintf(full, sizeof(full), "%s", h->name);

        switch (h->typeflag) {
            case 'L': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                snprintf(longname, sizeof(longname), "%.*s", (int)dlen, (const char *)data);
                free(data);
                break;
            }
            case 'K': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                snprintf(longlink, sizeof(longlink), "%.*s", (int)dlen, (const char *)data);
                free(data);
                break;
            }
            case 'x':
            case 'g': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                pax_lookup((const char *)data, dlen, "path", longname, sizeof(longname));
                pax_lookup((const char *)data, dlen, "linkpath", longlink, sizeof(longlink));
                free(data);
                break;
            }
            case '0':
            case '\0':
            case '7':
            case ' ': {
                char namebuf[1024];
                if (longname[0]) {
                    snprintf(namebuf, sizeof(namebuf), "%s", longname);
                    longname[0] = 0;
                } else {
                    snprintf(namebuf, sizeof(namebuf), "%s", full);
                }
                if (!safe_path(namebuf)) goto done;

                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;

                char outpath[1024];
                snprintf(outpath, sizeof(outpath), "%.200s/%.800s", dst, namebuf);
                mkdir_parents(outpath);

                FILE *of = fopen(outpath, "wb");
                if (!of) {
                    free(data);
                    goto done;
                }
                if (dlen > 0 && fwrite(data, 1, dlen, of) != dlen) {
                    fclose(of);
                    free(data);
                    goto done;
                }
                fclose(of);
                long long mode = octval(h->mode, 8);
                if (mode & 07777) chmod(outpath, (mode_t)(mode & 07777));
                if (hashing && !is_fpkg_json(namebuf))
                    sha256_update(&hctx, data, dlen);
                free(data);
                break;
            }
            case '5': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                free(data);
                char namebuf[1024];
                if (longname[0]) {
                    snprintf(namebuf, sizeof(namebuf), "%s", longname);
                    longname[0] = 0;
                } else {
                    snprintf(namebuf, sizeof(namebuf), "%s", full);
                }
                if (!safe_path(namebuf)) goto done;
                char outpath[1024];
                snprintf(outpath, sizeof(outpath), "%.200s/%.800s", dst, namebuf);
                fs_mkdir_p(outpath);
                long long mode = octval(h->mode, 8);
                if (mode & 07777) chmod(outpath, (mode_t)(mode & 07777));
                break;
            }
            case '2': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                free(data);
                char namebuf[1024], linkbuf[1024];
                if (longname[0]) {
                    snprintf(namebuf, sizeof(namebuf), "%s", longname);
                    longname[0] = 0;
                } else {
                    snprintf(namebuf, sizeof(namebuf), "%s", full);
                }
                if (longlink[0]) {
                    snprintf(linkbuf, sizeof(linkbuf), "%s", longlink);
                    longlink[0] = 0;
                } else {
                    snprintf(linkbuf, sizeof(linkbuf), "%s", h->linkname);
                }
                if (!safe_path(namebuf) || !safe_path(linkbuf)) goto done;
                char outpath[1024];
                snprintf(outpath, sizeof(outpath), "%.200s/%.800s", dst, namebuf);
                mkdir_parents(outpath);
                unlink(outpath);
                if (symlink(linkbuf, outpath) != 0) goto done;
                break;
            }
            case '1': {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                free(data);
                char namebuf[1024], linkbuf[1024];
                if (longname[0]) {
                    snprintf(namebuf, sizeof(namebuf), "%s", longname);
                    longname[0] = 0;
                } else {
                    snprintf(namebuf, sizeof(namebuf), "%s", full);
                }
                if (longlink[0]) {
                    snprintf(linkbuf, sizeof(linkbuf), "%s", longlink);
                    longlink[0] = 0;
                } else {
                    snprintf(linkbuf, sizeof(linkbuf), "%s", h->linkname);
                }
                if (!safe_path(namebuf) || !safe_path(linkbuf)) goto done;
                char outpath[1024], linkdst[1024];
                snprintf(outpath, sizeof(outpath), "%.200s/%.800s", dst, namebuf);
                snprintf(linkdst, sizeof(linkdst), "%.200s/%.800s", dst, linkbuf);
                mkdir_parents(outpath);
                unlink(outpath);
                if (link(linkdst, outpath) != 0) goto done;
                break;
            }
            default: {
                unsigned char *data;
                size_t dlen;
                if (read_data(f, size, &data, &dlen) != 0) goto done;
                free(data);
                break;
            }
        }
    }

done:
    fclose(f);
    if (status == 0 && hashing) {
        unsigned char h[32];
        sha256_final(&hctx, h);
        sha256_hex(h, sum_out);
    }
    return status;
}
