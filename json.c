#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ─── Parser ─────────────────────────────────────────────────────────────── */

typedef struct {
    const char *src;
    int pos;
} parser;

static void skip_ws(parser *p) {
    while (p->src[p->pos] && isspace((unsigned char)p->src[p->pos]))
        p->pos++;
}

static json_value *parse_value(parser *p);

static char *parse_string_raw(parser *p) {
    if (p->src[p->pos] != '"') return NULL;
    p->pos++;
    int start = p->pos;
    while (p->src[p->pos] && p->src[p->pos] != '"') {
        if (p->src[p->pos] == '\\') p->pos++;
        p->pos++;
    }
    if (p->src[p->pos] != '"') return NULL;
    int len = p->pos - start;
    char *s = malloc(len + 1);
    /* handle escapes */
    int j = 0;
    for (int i = start; i < start + len; i++) {
        if (p->src[i] == '\\') {
            i++;
            switch (p->src[i]) {
                case '"':  s[j++] = '"';  break;
                case '\\': s[j++] = '\\'; break;
                case '/':  s[j++] = '/';  break;
                case 'n':  s[j++] = '\n'; break;
                case 't':  s[j++] = '\t'; break;
                case 'r':  s[j++] = '\r'; break;
                default:   s[j++] = p->src[i]; break;
            }
        } else {
            s[j++] = p->src[i];
        }
    }
    s[j] = '\0';
    p->pos++; /* skip closing quote */
    return s;
}

static json_value *parse_string(parser *p) {
    char *raw = parse_string_raw(p);
    if (!raw) return NULL;
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_STRING;
    v->str_val = raw;
    return v;
}

static json_value *parse_number(parser *p) {
    int start = p->pos;
    if (p->src[p->pos] == '-') p->pos++;
    while (isdigit((unsigned char)p->src[p->pos])) p->pos++;
    if (p->src[p->pos] == '.') {
        p->pos++;
        while (isdigit((unsigned char)p->src[p->pos])) p->pos++;
    }
    if (p->src[p->pos] == 'e' || p->src[p->pos] == 'E') {
        p->pos++;
        if (p->src[p->pos] == '+' || p->src[p->pos] == '-') p->pos++;
        while (isdigit((unsigned char)p->src[p->pos])) p->pos++;
    }
    int len = p->pos - start;
    char *tmp = malloc(len + 1);
    memcpy(tmp, p->src + start, len);
    tmp[len] = '\0';
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_NUMBER;
    v->num_val = strtod(tmp, NULL);
    free(tmp);
    return v;
}

static json_value *parse_array(parser *p) {
    p->pos++; /* skip '[' */
    json_value *v = json_new_array();
    skip_ws(p);
    if (p->src[p->pos] == ']') { p->pos++; return v; }
    while (1) {
        skip_ws(p);
        json_value *item = parse_value(p);
        if (!item) { json_free(v); return NULL; }
        json_array_push(v, item);
        skip_ws(p);
        if (p->src[p->pos] == ',') { p->pos++; continue; }
        if (p->src[p->pos] == ']') { p->pos++; return v; }
        json_free(v); return NULL;
    }
}

static json_value *parse_object(parser *p) {
    p->pos++; /* skip '{' */
    json_value *v = json_new_object();
    skip_ws(p);
    if (p->src[p->pos] == '}') { p->pos++; return v; }
    while (1) {
        skip_ws(p);
        char *key = parse_string_raw(p);
        if (!key) { json_free(v); return NULL; }
        skip_ws(p);
        if (p->src[p->pos] != ':') { free(key); json_free(v); return NULL; }
        p->pos++;
        skip_ws(p);
        json_value *val = parse_value(p);
        if (!val) { free(key); json_free(v); return NULL; }
        json_object_set(v, key, val);
        free(key);
        skip_ws(p);
        if (p->src[p->pos] == ',') { p->pos++; continue; }
        if (p->src[p->pos] == '}') { p->pos++; return v; }
        json_free(v); return NULL;
    }
}

static json_value *parse_value(parser *p) {
    skip_ws(p);
    char c = p->src[p->pos];
    if (c == '"') return parse_string(p);
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '-' || isdigit((unsigned char)c)) return parse_number(p);
    if (strncmp(p->src + p->pos, "true", 4) == 0) {
        p->pos += 4;
        json_value *v = calloc(1, sizeof(json_value));
        v->type = JSON_BOOL; v->bool_val = 1; return v;
    }
    if (strncmp(p->src + p->pos, "false", 5) == 0) {
        p->pos += 5;
        json_value *v = calloc(1, sizeof(json_value));
        v->type = JSON_BOOL; v->bool_val = 0; return v;
    }
    if (strncmp(p->src + p->pos, "null", 4) == 0) {
        p->pos += 4;
        return json_new_null();
    }
    return NULL;
}

json_value *json_parse(const char *text) {
    if (!text) return NULL;
    parser p = { .src = text, .pos = 0 };
    json_value *v = parse_value(&p);
    return v;
}

/* ─── Accessors ──────────────────────────────────────────────────────────── */

json_value *json_object_get(const json_value *v, const char *key) {
    if (!v || v->type != JSON_OBJECT) return NULL;
    for (int i = 0; i < v->object.count; i++) {
        if (strcmp(v->object.keys[i], key) == 0)
            return v->object.vals[i];
    }
    return NULL;
}

json_value *json_array_get(const json_value *v, int index) {
    if (!v || v->type != JSON_ARRAY || index < 0 || index >= v->array.count)
        return NULL;
    return v->array.items[index];
}

int json_array_size(const json_value *v) {
    if (!v || v->type != JSON_ARRAY) return 0;
    return v->array.count;
}

const char *json_string(const json_value *v) {
    if (!v || v->type != JSON_STRING) return NULL;
    return v->str_val;
}

int json_bool(const json_value *v) {
    if (!v || v->type != JSON_BOOL) return 0;
    return v->bool_val;
}

/* ─── Constructors ────────────────────────────────────────────────────────── */

json_value *json_new_object(void) {
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_OBJECT;
    v->object.cap = 8;
    v->object.keys = malloc(sizeof(char*) * v->object.cap);
    v->object.vals = malloc(sizeof(json_value*) * v->object.cap);
    return v;
}

json_value *json_new_array(void) {
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_ARRAY;
    v->array.cap = 8;
    v->array.items = malloc(sizeof(json_value*) * v->array.cap);
    return v;
}

json_value *json_new_string(const char *s) {
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_STRING;
    v->str_val = strdup(s);
    return v;
}

json_value *json_new_null(void) {
    json_value *v = calloc(1, sizeof(json_value));
    v->type = JSON_NULL;
    return v;
}

static void grow(void **arr, int *cap, int needed, size_t elem) {
    if (needed <= *cap) return;
    int nc = *cap;
    while (nc < needed) nc *= 2;
    *arr = realloc(*arr, elem * nc);
    *cap = nc;
}

void json_object_set(json_value *obj, const char *key, json_value *val) {
    if (!obj || obj->type != JSON_OBJECT) return;
    for (int i = 0; i < obj->object.count; i++) {
        if (strcmp(obj->object.keys[i], key) == 0) {
            json_free(obj->object.vals[i]);
            obj->object.vals[i] = val;
            return;
        }
    }
    grow((void**)&obj->object.keys, &obj->object.cap, obj->object.count + 1, sizeof(char*));
    grow((void**)&obj->object.vals, &obj->object.cap, obj->object.count + 1, sizeof(json_value*));
    obj->object.keys[obj->object.count] = strdup(key);
    obj->object.vals[obj->object.count] = val;
    obj->object.count++;
}

void json_array_push(json_value *arr, json_value *val) {
    if (!arr || arr->type != JSON_ARRAY) return;
    grow((void**)&arr->array.items, &arr->array.cap, arr->array.count + 1, sizeof(json_value*));
    arr->array.items[arr->array.count++] = val;
}

void json_object_del(json_value *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT) return;
    for (int i = 0; i < obj->object.count; i++) {
        if (strcmp(obj->object.keys[i], key) == 0) {
            free(obj->object.keys[i]);
            json_free(obj->object.vals[i]);
            memmove(&obj->object.keys[i], &obj->object.keys[i+1],
                    sizeof(char*) * (obj->object.count - i - 1));
            memmove(&obj->object.vals[i], &obj->object.vals[i+1],
                    sizeof(json_value*) * (obj->object.count - i - 1));
            obj->object.count--;
            return;
        }
    }
}

/* ─── Free ───────────────────────────────────────────────────────────────── */

void json_free(json_value *v) {
    if (!v) return;
    switch (v->type) {
        case JSON_STRING:
            free(v->str_val);
            break;
        case JSON_ARRAY:
            for (int i = 0; i < v->array.count; i++)
                json_free(v->array.items[i]);
            free(v->array.items);
            break;
        case JSON_OBJECT:
            for (int i = 0; i < v->object.count; i++) {
                free(v->object.keys[i]);
                json_free(v->object.vals[i]);
            }
            free(v->object.keys);
            free(v->object.vals);
            break;
        default:
            break;
    }
    free(v);
}

/* ─── Print ──────────────────────────────────────────────────────────────── */

static void print_indent(FILE *f, int depth) {
    for (int i = 0; i < depth; i++) fputc(' ', f);
}

static void json_print_impl(FILE *f, const json_value *v, int depth) {
    if (!v) { fprintf(f, "null"); return; }
    switch (v->type) {
        case JSON_NULL:
            fprintf(f, "null");
            break;
        case JSON_BOOL:
            fprintf(f, v->bool_val ? "true" : "false");
            break;
        case JSON_NUMBER: {
            double d = v->num_val;
            if (d == (long long)d && d >= -1e15 && d <= 1e15)
                fprintf(f, "%lld", (long long)d);
            else
                fprintf(f, "%g", d);
            break;
        }
        case JSON_STRING:
            fprintf(f, "\"");
            for (const char *s = v->str_val; *s; s++) {
                switch (*s) {
                    case '"':  fprintf(f, "\\\""); break;
                    case '\\': fprintf(f, "\\\\"); break;
                    case '\n': fprintf(f, "\\n"); break;
                    case '\t': fprintf(f, "\\t"); break;
                    case '\r': fprintf(f, "\\r"); break;
                    default:   fputc(*s, f); break;
                }
            }
            fprintf(f, "\"");
            break;
        case JSON_ARRAY:
            if (v->array.count == 0) { fprintf(f, "[]"); break; }
            fprintf(f, "[\n");
            for (int i = 0; i < v->array.count; i++) {
                print_indent(f, depth + 2);
                json_print_impl(f, v->array.items[i], depth + 2);
                if (i < v->array.count - 1) fprintf(f, ",");
                fprintf(f, "\n");
            }
            print_indent(f, depth);
            fprintf(f, "]");
            break;
        case JSON_OBJECT:
            if (v->object.count == 0) { fprintf(f, "{}"); break; }
            fprintf(f, "{\n");
            for (int i = 0; i < v->object.count; i++) {
                print_indent(f, depth + 2);
                fprintf(f, "\"%s\": ", v->object.keys[i]);
                json_print_impl(f, v->object.vals[i], depth + 2);
                if (i < v->object.count - 1) fprintf(f, ",");
                fprintf(f, "\n");
            }
            print_indent(f, depth);
            fprintf(f, "}");
            break;
    }
}

char *json_print(const json_value *v) {
    /* We'll use open_memstream for dynamic allocation */
    char *out = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&out, &size);
    if (!f) return strdup("{}");
    json_print_impl(f, v, 0);
    fprintf(f, "\n");
    fclose(f);
    return out;
}

/* ─── File I/O ───────────────────────────────────────────────────────────── */

char *json_read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(sz + 1);
    if ((long)fread(buf, 1, sz, f) != sz) { free(buf); fclose(f); return NULL; }
    buf[sz] = '\0';
    fclose(f);
    return buf;
}

int json_write_file(const char *path, const char *data) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "%s", data);
    fclose(f);
    return 0;
}
