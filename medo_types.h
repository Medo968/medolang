#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* ── Arena allocator ────────────────────────────────────── */
typedef struct {
    uint8_t *base;
    size_t   size;
    size_t   offset;
} medo_arena_t;

void  medo_arena_init(medo_arena_t *a, void *mem, size_t size);
void *medo_arena_alloc(medo_arena_t *a, size_t size);
char *medo_arena_strdup(medo_arena_t *a, const char *s, size_t len);
void  medo_arena_reset(medo_arena_t *a);

/* ── Value types (1-byte enum + 4-byte payload = 8 bytes total on Xtensa) ── */
typedef enum : uint8_t {
    MEDO_NULL = 0,
    MEDO_INT,
    MEDO_FLOAT,
    MEDO_BOOL,
    MEDO_STRING,
    MEDO_OBJECT,
    MEDO_FUNCTION,
    MEDO_ENUM_VALUE,
    MEDO_LIST,
} medo_type_t;

struct medo_node;   /* forward */
struct medo_value;  /* forward */

typedef struct medo_object_field {
    char *name;
    struct medo_value *value;
    struct medo_object_field *next;
} medo_object_field_t;

typedef struct medo_object {
    char *kind;
    medo_object_field_t *fields;
} medo_object_t;

/* Arena-backed dynamic list for sensor buffers, sequences, and state tables */
typedef struct medo_list {
    struct medo_value *items;
    uint16_t len;
    uint16_t cap;
} medo_list_t;

typedef struct medo_func {
    char *name;
    char **params;
    uint8_t param_count;
    struct medo_node *body;
    struct medo_value (*builtin_func)(struct medo_value*, int, medo_arena_t*);
} medo_func_t;

typedef struct medo_enum_type {
    char  *name;
    char **variants;
    uint8_t variant_count;
    struct medo_enum_type *next;
} medo_enum_type_t;

typedef struct medo_value {
    medo_type_t type;
    union {
        int32_t        i;
        float          f;
        bool           b;
        char          *s;
        medo_object_t *obj;
        medo_func_t   *fn;
        medo_list_t   *list;
        struct {
            medo_enum_type_t *type_ref;
            int16_t index;
        } enum_val;
    } as;
} medo_value_t;

/* ── Constructors ────────────────────────────────────────── */
medo_value_t medo_val_null(void);
medo_value_t medo_val_int(int32_t i);
medo_value_t medo_val_float(float f);
medo_value_t medo_val_bool(bool b);
medo_value_t medo_val_string(medo_arena_t *a, const char *s, size_t len);
medo_value_t medo_val_object(medo_arena_t *a, const char *kind);
medo_value_t medo_val_list(medo_arena_t *a, uint16_t initial_cap);
medo_value_t medo_val_function(medo_func_t *fn);

/* ── Helpers ─────────────────────────────────────────────── */
bool    medo_val_truthy(medo_value_t v);
float   medo_val_as_number(medo_value_t v);
int32_t medo_val_as_int(medo_value_t v);
bool    medo_val_equal(medo_value_t a, medo_value_t b);
void    medo_val_to_string(medo_value_t v, char *buf, size_t buf_len);

/* Object field access */
medo_value_t *medo_object_get(medo_object_t *obj, const char *name);
void medo_object_set(medo_arena_t *a, medo_object_t *obj, const char *name, medo_value_t value);

/* List operations */
bool         medo_list_push(medo_arena_t *a, medo_list_t *list, medo_value_t val);
medo_value_t medo_list_get(medo_list_t *list, int32_t idx);
bool         medo_list_set(medo_list_t *list, int32_t idx, medo_value_t val);
