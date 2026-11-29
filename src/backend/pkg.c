#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend_internal.h"

static void setstr(char *out, size_t max, const char *s) {
    if (!s) {
        out[0] = 0;
        return;
    }
    snprintf(out, max, "%s", s);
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

fpkg_status_t fpkg_pkg_parse(const char *json_path, fpkg_pkg_t *out) {
    size_t len = 0;
    char *buf = read_all(json_path, &len);
    if (!buf) return FPKG_ERR_INVALID_PACKAGE;

    char err[128];
    json_value_t *root = json_parse(buf, err, sizeof(err));
    free(buf);
    if (!root) return FPKG_ERR_INVALID_PACKAGE;

    const char *name = json_string(json_object_get(root, "name"));
    const char *version = json_string(json_object_get(root, "version"));
    if (!name || !version) {
        json_free(root);
        return FPKG_ERR_INVALID_PACKAGE;
    }

    memset(out, 0, sizeof(*out));
    setstr(out->name, sizeof(out->name), name);
    setstr(out->version, sizeof(out->version), version);
    setstr(out->prefix, sizeof(out->prefix), json_string(json_object_get(root, "prefix")));
    setstr(out->checksum, sizeof(out->checksum), json_string(json_object_get(root, "checksum")));

    const char *type = json_string(json_object_get(root, "type"));
    setstr(out->type, sizeof(out->type), type ? type : "native");

    if (!strcmp(out->type, "appimage")) {
        const char *ai = json_string(json_object_get(root, "appimage"));
        if (!ai) {
            json_free(root);
            return FPKG_ERR_INVALID_PACKAGE;
        }
        setstr(out->appimage, sizeof(out->appimage), ai);
        if (!out->prefix[0])
            snprintf(out->prefix, sizeof(out->prefix), "/opt/%s", out->name);
    } else if (!out->prefix[0]) {
        snprintf(out->prefix, sizeof(out->prefix), "/");
    }

    json_value_t *deps = json_object_get(root, "deps");
    if (deps && deps->type == JSON_ARRAY) {
        for (size_t i = 0; i < deps->u.array.len && out->dep_count < 8; i++) {
            const char *d = json_string(deps->u.array.items[i]);
            if (d) setstr(out->deps[out->dep_count++], sizeof(out->deps[0]), d);
        }
    }

    json_free(root);
    return FPKG_OK;
}
