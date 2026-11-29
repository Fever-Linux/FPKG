#ifndef FPKG_JSON_H
#define FPKG_JSON_H

#include <stddef.h>

typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} json_type_t;

typedef struct json_value json_value_t;

typedef struct {
    char *key;
    json_value_t *value;
} json_pair_t;

struct json_value {
    json_type_t type;
    union {
        int boolean;
        double number;
        char *string;
        struct {
            json_value_t **items;
            size_t len;
            size_t cap;
        } array;
        struct {
            json_pair_t *pairs;
            size_t len;
            size_t cap;
        } object;
    } u;
};

json_value_t *json_parse(const char *text, char *errbuf, size_t errsz);
void json_free(json_value_t *v);
json_value_t *json_object_get(const json_value_t *obj, const char *key);
const char *json_string(const json_value_t *v);

#endif
