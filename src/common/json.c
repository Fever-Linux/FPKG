#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fpkg/json.h"

typedef struct {
    const char *src;
    const char *pos;
    char *err;
    size_t errsz;
} parser_t;

static void fail(parser_t *p, const char *msg) {
    if (p->errsz && !p->err[0])
        snprintf(p->err, p->errsz, "%s (at offset %td)", msg, p->pos - p->src);
}

static void skip_ws(parser_t *p) {
    while (*p->pos == ' ' || *p->pos == '\t' || *p->pos == '\n' || *p->pos == '\r')
        p->pos++;
}

static json_value_t *parse_value(parser_t *p);
static json_value_t *parse_array(parser_t *p);
static json_value_t *parse_object(parser_t *p);

static json_value_t *value_new(json_type_t t) {
    json_value_t *v = calloc(1, sizeof(*v));
    if (v) v->type = t;
    return v;
}

static void utf8_encode(unsigned int cp, char out[4], int *len) {
    if (cp < 0x80) {
        out[0] = (char)cp;
        *len = 1;
    } else if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        *len = 2;
    } else if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        *len = 3;
    } else {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        *len = 4;
    }
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char *parse_string(parser_t *p) {
    if (*p->pos != '"') {
        fail(p, "expected string");
        return NULL;
    }
    p->pos++;
    char *out = malloc(1);
    if (!out) return NULL;
    size_t len = 0, cap = 1;

    for (;;) {
        unsigned char c = (unsigned char)*p->pos;
        if (!c) {
            fail(p, "unterminated string");
            free(out);
            return NULL;
        }
        if (c == '"') {
            p->pos++;
            break;
        }
        if (c == '\\') {
            p->pos++;
            char esc = *p->pos;
            if (!esc) {
                fail(p, "unterminated escape");
                free(out);
                return NULL;
            }
            p->pos++;
            char add[4];
            int alen = 0;
            switch (esc) {
                case '"': add[0] = '"'; alen = 1; break;
                case '\\': add[0] = '\\'; alen = 1; break;
                case '/': add[0] = '/'; alen = 1; break;
                case 'b': add[0] = '\b'; alen = 1; break;
                case 'f': add[0] = '\f'; alen = 1; break;
                case 'n': add[0] = '\n'; alen = 1; break;
                case 'r': add[0] = '\r'; alen = 1; break;
                case 't': add[0] = '\t'; alen = 1; break;
                case 'u': {
                    unsigned int cp = 0;
                    for (int i = 0; i < 4; i++) {
                        int h = hexval(p->pos[i]);
                        if (h < 0) {
                            fail(p, "invalid \\u escape");
                            free(out);
                            return NULL;
                        }
                        cp = (cp << 4) | (unsigned int)h;
                    }
                    p->pos += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p->pos[0] == '\\' && p->pos[1] == 'u') {
                        unsigned int lo = 0;
                        int ok = 1;
                        for (int i = 2; i < 6; i++) {
                            int h = hexval(p->pos[i]);
                            if (h < 0) { ok = 0; break; }
                            lo = (lo << 4) | (unsigned int)h;
                        }
                        if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            p->pos += 6;
                        }
                    }
                    utf8_encode(cp, add, &alen);
                    break;
                }
                default:
                    fail(p, "invalid escape");
                    free(out);
                    return NULL;
            }
            if (len + (size_t)alen + 1 > cap) {
                char *nb = realloc(out, cap * 2 + 8);
                if (!nb) {
                    free(out);
                    return NULL;
                }
                out = nb;
                cap = cap * 2 + 8;
            }
            memcpy(out + len, add, (size_t)alen);
            len += (size_t)alen;
            continue;
        }
        if (len + 2 > cap) {
            char *nb = realloc(out, cap * 2 + 8);
            if (!nb) {
                free(out);
                return NULL;
            }
            out = nb;
            cap = cap * 2 + 8;
        }
        out[len++] = (char)c;
        p->pos++;
    }
    out[len] = 0;
    return out;
}

static json_value_t *parse_array(parser_t *p) {
    p->pos++;
    json_value_t *v = value_new(JSON_ARRAY);
    if (!v) return NULL;
    skip_ws(p);
    if (*p->pos == ']') {
        p->pos++;
        return v;
    }
    for (;;) {
        json_value_t *item = parse_value(p);
        if (!item) {
            json_free(v);
            return NULL;
        }
        if (v->u.array.len == v->u.array.cap) {
            size_t nc = v->u.array.cap ? v->u.array.cap * 2 : 4;
            json_value_t **ni = realloc(v->u.array.items, sizeof(*ni) * nc);
            if (!ni) {
                json_free(item);
                json_free(v);
                return NULL;
            }
            v->u.array.items = ni;
            v->u.array.cap = nc;
        }
        v->u.array.items[v->u.array.len++] = item;
        skip_ws(p);
        if (*p->pos == ',') {
            p->pos++;
            continue;
        }
        if (*p->pos == ']') {
            p->pos++;
            return v;
        }
        fail(p, "expected ',' or ']'");
        json_free(v);
        return NULL;
    }
}

static json_value_t *parse_object(parser_t *p) {
    p->pos++;
    json_value_t *v = value_new(JSON_OBJECT);
    if (!v) return NULL;
    skip_ws(p);
    if (*p->pos == '}') {
        p->pos++;
        return v;
    }
    for (;;) {
        skip_ws(p);
        if (*p->pos != '"') {
            fail(p, "expected object key");
            json_free(v);
            return NULL;
        }
        char *key = parse_string(p);
        if (!key) {
            json_free(v);
            return NULL;
        }
        skip_ws(p);
        if (*p->pos != ':') {
            fail(p, "expected ':'");
            free(key);
            json_free(v);
            return NULL;
        }
        p->pos++;
        json_value_t *val = parse_value(p);
        if (!val) {
            free(key);
            json_free(v);
            return NULL;
        }
        if (v->u.object.len == v->u.object.cap) {
            size_t nc = v->u.object.cap ? v->u.object.cap * 2 : 4;
            json_pair_t *np = realloc(v->u.object.pairs, sizeof(*np) * nc);
            if (!np) {
                free(key);
                json_free(val);
                json_free(v);
                return NULL;
            }
            v->u.object.pairs = np;
            v->u.object.cap = nc;
        }
        v->u.object.pairs[v->u.object.len].key = key;
        v->u.object.pairs[v->u.object.len].value = val;
        v->u.object.len++;
        skip_ws(p);
        if (*p->pos == ',') {
            p->pos++;
            continue;
        }
        if (*p->pos == '}') {
            p->pos++;
            return v;
        }
        fail(p, "expected ',' or '}'");
        json_free(v);
        return NULL;
    }
}

static json_value_t *parse_value(parser_t *p) {
    skip_ws(p);
    char c = *p->pos;
    switch (c) {
        case '{': return parse_object(p);
        case '[': return parse_array(p);
        case '"': {
            char *s = parse_string(p);
            if (!s) return NULL;
            json_value_t *v = value_new(JSON_STRING);
            if (!v) {
                free(s);
                return NULL;
            }
            v->u.string = s;
            return v;
        }
        case 't':
            if (strncmp(p->pos, "true", 4) == 0) {
                p->pos += 4;
                json_value_t *v = value_new(JSON_BOOL);
                if (v) v->u.boolean = 1;
                return v;
            }
            break;
        case 'f':
            if (strncmp(p->pos, "false", 5) == 0) {
                p->pos += 5;
                return value_new(JSON_BOOL);
            }
            break;
        case 'n':
            if (strncmp(p->pos, "null", 4) == 0) {
                p->pos += 4;
                return value_new(JSON_NULL);
            }
            break;
        default:
            break;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char *end;
        double d = strtod(p->pos, &end);
        if (end == p->pos) {
            fail(p, "invalid number");
            return NULL;
        }
        const char *q;
        for (q = p->pos; q < end; q++)
            if (!strchr("0123456789.eE+-", *q)) break;
        if (q != end) {
            fail(p, "invalid number");
            return NULL;
        }
        json_value_t *v = value_new(JSON_NUMBER);
        if (!v) return NULL;
        v->u.number = d;
        p->pos = end;
        return v;
    }
    fail(p, "unexpected character");
    return NULL;
}

json_value_t *json_parse(const char *text, char *errbuf, size_t errsz) {
    parser_t p = { text, text, errbuf, errsz };
    if (errbuf && errsz) errbuf[0] = 0;
    skip_ws(&p);
    json_value_t *v = parse_value(&p);
    if (!v) return NULL;
    skip_ws(&p);
    if (*p.pos) {
        fail(&p, "trailing data after JSON value");
        json_free(v);
        return NULL;
    }
    return v;
}

void json_free(json_value_t *v) {
    if (!v) return;
    switch (v->type) {
        case JSON_STRING:
            free(v->u.string);
            break;
        case JSON_ARRAY:
            for (size_t i = 0; i < v->u.array.len; i++)
                json_free(v->u.array.items[i]);
            free(v->u.array.items);
            break;
        case JSON_OBJECT:
            for (size_t i = 0; i < v->u.object.len; i++) {
                free(v->u.object.pairs[i].key);
                json_free(v->u.object.pairs[i].value);
            }
            free(v->u.object.pairs);
            break;
        default:
            break;
    }
    free(v);
}

json_value_t *json_object_get(const json_value_t *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT) return NULL;
    for (size_t i = 0; i < obj->u.object.len; i++)
        if (strcmp(obj->u.object.pairs[i].key, key) == 0)
            return obj->u.object.pairs[i].value;
    return NULL;
}

const char *json_string(const json_value_t *v) {
    if (!v || v->type != JSON_STRING) return NULL;
    return v->u.string;
}
