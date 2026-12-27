#include "medo_types.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

void medo_arena_init(medo_arena_t *a, void *mem, size_t size) {
    a->base = (uint8_t *)mem;
    a->size = size;
    a->offset = 0;
}

void *medo_arena_alloc(medo_arena_t *a, size_t size) {
    size_t aligned = (a->offset + 3u) & ~3u;
    if (aligned + size > a->size) return NULL;
    void *p = a->base + aligned;
    a->offset = aligned + size;
    return p;
}

char *medo_arena_strdup(medo_arena_t *a, const char *s, size_t len) {
    if (!s) return NULL;
    if (len == 0) len = strlen(s);
    char *p = (char *)medo_arena_alloc(a, len + 1);
    if (!p) return NULL;
    memcpy(p, s, len);
    p[len] = '\0';
    return p;
}

void medo_arena_reset(medo_arena_t *a) {
    a->offset = 0;
}

medo_value_t medo_val_null(void) {
    medo_value_t v = { .type = MEDO_NULL };
    return v;
}

medo_value_t medo_val_int(int32_t i) {
    medo_value_t v = { .type = MEDO_INT };
    v.as.i = i;
    return v;
}

medo_value_t medo_val_float(float f) {
    medo_value_t v = { .type = MEDO_FLOAT };
    v.as.f = f;
    return v;
}

medo_value_t medo_val_bool(bool b) {
    medo_value_t v = { .type = MEDO_BOOL };
    v.as.b = b;
    return v;
}

medo_value_t medo_val_string(medo_arena_t *a, const char *s, size_t len) {
    medo_value_t v = { .type = MEDO_STRING };
    v.as.s = medo_arena_strdup(a, s, len);
    return v;
}

medo_value_t medo_val_object(medo_arena_t *a, const char *kind) {
    medo_object_t *obj = (medo_object_t *)medo_arena_alloc(a, sizeof(medo_object_t));
    if (!obj) return medo_val_null();
    obj->kind = kind ? medo_arena_strdup(a, kind, 0) : NULL;
    obj->fields = NULL;
    medo_value_t v = { .type = MEDO_OBJECT };
    v.as.obj = obj;
    return v;
}

medo_value_t medo_val_list(medo_arena_t *a, uint16_t initial_cap) {
    if (initial_cap == 0) initial_cap = 4;
    if (initial_cap > 64) initial_cap = 64;
    medo_list_t *list = (medo_list_t *)medo_arena_alloc(a, sizeof(medo_list_t));
    if (!list) return medo_val_null();
    list->items = (medo_value_t *)medo_arena_alloc(a, sizeof(medo_value_t) * initial_cap);
    if (!list->items) return medo_val_null();
    list->len = 0;
    list->cap = initial_cap;
    medo_value_t v = { .type = MEDO_LIST };
    v.as.list = list;
    return v;
}

medo_value_t medo_val_function(medo_func_t *fn) {
    medo_value_t v = { .type = MEDO_FUNCTION };
    v.as.fn = fn;
    return v;
}

bool medo_val_truthy(medo_value_t v) {
    switch (v.type) {
        case MEDO_NULL: return false;
        case MEDO_BOOL: return v.as.b;
        case MEDO_INT: return v.as.i != 0;
        case MEDO_FLOAT: return v.as.f != 0.0f;
        case MEDO_STRING: return v.as.s && v.as.s[0] != '\0';
        case MEDO_LIST: return v.as.list && v.as.list->len > 0;
        default: return true;
    }
}

float medo_val_as_number(medo_value_t v) {
    if (v.type == MEDO_INT) return (float)v.as.i;
    if (v.type == MEDO_FLOAT) return v.as.f;
    return 0.0f;
}

int32_t medo_val_as_int(medo_value_t v) {
    if (v.type == MEDO_INT) return v.as.i;
    if (v.type == MEDO_FLOAT) return (int32_t)v.as.f;
    return 0;
}

bool medo_val_equal(medo_value_t a, medo_value_t b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case MEDO_NULL: return true;
        case MEDO_BOOL: return a.as.b == b.as.b;
        case MEDO_INT: return a.as.i == b.as.i;
        case MEDO_FLOAT: return a.as.f == b.as.f;
        case MEDO_STRING: return a.as.s && b.as.s && strcmp(a.as.s, b.as.s) == 0;
        default: return false;
    }
}

void medo_val_to_string(medo_value_t v, char *buf, size_t buf_len) {
    if (!buf || buf_len == 0) return;
    switch (v.type) {
        case MEDO_NULL: snprintf(buf, buf_len, "null"); break;
        case MEDO_BOOL: snprintf(buf, buf_len, "%s", v.as.b ? "true" : "false"); break;
        case MEDO_INT: snprintf(buf, buf_len, "%ld", (long)v.as.i); break;
        case MEDO_FLOAT: snprintf(buf, buf_len, "%g", (double)v.as.f); break;
        case MEDO_STRING: snprintf(buf, buf_len, "%s", v.as.s ? v.as.s : ""); break;
        case MEDO_LIST: snprintf(buf, buf_len, "<list len=%u>", v.as.list ? (unsigned)v.as.list->len : 0u); break;
        case MEDO_OBJECT: snprintf(buf, buf_len, "<object %s>", (v.as.obj && v.as.obj->kind) ? v.as.obj->kind : "?"); break;
        case MEDO_FUNCTION: snprintf(buf, buf_len, "<function %s>", (v.as.fn && v.as.fn->name) ? v.as.fn->name : "?"); break;
        default: snprintf(buf, buf_len, "<?>"); break;
    }
}

medo_value_t *medo_object_get(medo_object_t *obj, const char *name) {
    if (!obj || !name) return NULL;
    medo_object_field_t *f = obj->fields;
    while (f) {
        if (f->name && strcmp(f->name, name) == 0) return f->value;
        f = f->next;
    }
    return NULL;
}

void medo_object_set(medo_arena_t *a, medo_object_t *obj, const char *name, medo_value_t value) {
    if (!a || !obj || !name) return;
    medo_object_field_t *f = obj->fields;
    while (f) {
        if (f->name && strcmp(f->name, name) == 0) {
            *f->value = value;
            return;
        }
        f = f->next;
    }
    medo_object_field_t *newf = (medo_object_field_t *)medo_arena_alloc(a, sizeof(medo_object_field_t));
    if (!newf) return;
    newf->name = medo_arena_strdup(a, name, 0);
    newf->value = (medo_value_t *)medo_arena_alloc(a, sizeof(medo_value_t));
    if (!newf->name || !newf->value) return;
    *newf->value = value;
    newf->next = obj->fields;
    obj->fields = newf;
}

bool medo_list_push(medo_arena_t *a, medo_list_t *list, medo_value_t val) {
    if (!a || !list) return false;
    if (list->len >= list->cap) {
        uint16_t new_cap = (uint16_t)(list->cap * 2);
        if (new_cap > 128) return false;
        medo_value_t *new_items = (medo_value_t *)medo_arena_alloc(a, sizeof(medo_value_t) * new_cap);
        if (!new_items) return false;
        memcpy(new_items, list->items, sizeof(medo_value_t) * list->len);
        list->items = new_items;
        list->cap = new_cap;
    }
    list->items[list->len++] = val;
    return true;
}

medo_value_t medo_list_get(medo_list_t *list, int32_t idx) {
    if (!list || list->len == 0) return medo_val_null();
    if (idx < 0) idx += list->len;
    if (idx < 0 || idx >= list->len) return medo_val_null();
    return list->items[idx];
}

bool medo_list_set(medo_list_t *list, int32_t idx, medo_value_t val) {
    if (!list || list->len == 0) return false;
    if (idx < 0) idx += list->len;
    if (idx < 0 || idx >= list->len) return false;
    list->items[idx] = val;
    return true;
}
