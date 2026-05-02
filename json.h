#ifndef JSON_H
#define JSON_H

#include <stddef.h>

typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} json_type;

typedef struct json_value {
    json_type type;
    union {
        int bool_val;
        double num_val;
        char *str_val;
        struct {
            struct json_value **items;
            int count;
            int cap;
        } array;
        struct {
            char **keys;
            struct json_value **vals;
            int count;
            int cap;
        } object;
    };
} json_value;

json_value *json_parse(const char *text);
void json_free(json_value *v);

json_value *json_object_get(const json_value *v, const char *key);
json_value *json_array_get(const json_value *v, int index);
int json_array_size(const json_value *v);
const char *json_string(const json_value *v);
int json_bool(const json_value *v);

json_value *json_new_object(void);
json_value *json_new_array(void);
json_value *json_new_string(const char *s);
json_value *json_new_null(void);
void json_object_set(json_value *obj, const char *key, json_value *val);
void json_array_push(json_value *arr, json_value *val);
void json_object_del(json_value *obj, const char *key);

char *json_print(const json_value *v);

char *json_read_file(const char *path);
int json_write_file(const char *path, const char *data);

#endif
