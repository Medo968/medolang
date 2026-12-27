/**
 * Medo DSL — Compiled AST loader (MAS2 compact + MAS1 legacy)
 * ============================================================
 * Single linear pass, zero-copy strings, dynamic arena estimation.
 */
#include "medo_ast_load.h"
#include "medo_ast_wire.h"
#include <string.h>
#include <stdio.h>

static uint8_t  rd_u8 (const uint8_t *p) { return p[0]; }
static int16_t  rd_i16(const uint8_t *p) { return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint16_t rd_u16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }
static float rd_f32(const uint8_t *p) {
    float f;
    memcpy(&f, p, sizeof(float));
    return f;
}
static int64_t rd_i64(const uint8_t *p) {
    uint64_t lo = rd_u32(p);
    uint64_t hi = rd_u32(p + 4);
    uint64_t v = lo | (hi << 32);
    int64_t out;
    memcpy(&out, &v, 8);
    return out;
}
static double rd_f64(const uint8_t *p) {
    double d;
    memcpy(&d, p, sizeof(double));
    return d;
}

typedef struct {
    const uint8_t *blob;
    size_t         blob_len;
    bool           is_v2;
    uint16_t       node_count;
    uint32_t       list_count, branch_count, param_count, string_bytes;
    int32_t        root_index;
    const uint8_t *node_table;
    const uint8_t *list_table;
    const uint8_t *branch_table;
    const uint8_t *param_table;
    const uint8_t *string_table;
    medo_node_t   *nodes;
    char          *err;
    size_t         err_len;
    bool           failed;
} load_ctx_t;

static void fail(load_ctx_t *c, const char *msg) {
    if (c->failed) return;
    c->failed = true;
    if (c->err && c->err_len) snprintf(c->err, c->err_len, "AST error: %s", msg);
}

static char *resolve_str(load_ctx_t *c, int32_t off) {
    if (off < 0 || c->failed) return NULL;
    if ((uint32_t)off >= c->string_bytes) { fail(c, "string offset out of range"); return NULL; }
    const uint8_t *s = c->string_table + off;
    uint32_t max = c->string_bytes - (uint32_t)off;
    uint32_t i = 0;
    while (i < max && s[i] != 0) i++;
    if (i == max) { fail(c, "unterminated string"); return NULL; }
    return (char *)s;
}

static medo_node_t *resolve_node(load_ctx_t *c, int32_t idx) {
    if (idx < 0 || c->failed) return NULL;
    if ((uint32_t)idx >= c->node_count) { fail(c, "node index out of range"); return NULL; }
    return &c->nodes[idx];
}

static medo_node_list_t *build_list(medo_arena_t *arena, load_ctx_t *c, int32_t off, uint16_t count) {
    if (c->failed || count == 0) return NULL;
    if (off < 0 || (uint32_t)off + count > c->list_count) { fail(c, "list range OOB"); return NULL; }
    medo_node_list_t *head = NULL, *tail = NULL;
    for (uint16_t i = 0; i < count; i++) {
        int32_t node_idx = rd_i32(c->list_table + (size_t)(off + i) * 4);
        medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(arena, sizeof(medo_node_list_t));
        if (!item) { fail(c, "OOM (list)"); return NULL; }
        item->node = resolve_node(c, node_idx);
        item->next = NULL;
        if (!head) head = item; else tail->next = item;
        tail = item;
    }
    return head;
}

static medo_if_branch_t *build_branches(medo_arena_t *arena, load_ctx_t *c, int32_t off, uint16_t count) {
    if (c->failed || count == 0) return NULL;
    if (off < 0 || (uint32_t)off + count > c->branch_count) { fail(c, "branch range OOB"); return NULL; }
    medo_if_branch_t *head = NULL, *tail = NULL;
    for (uint16_t i = 0; i < count; i++) {
        const uint8_t *rec = c->branch_table + (size_t)(off + i) * 8;
        medo_if_branch_t *br = (medo_if_branch_t *)medo_arena_alloc(arena, sizeof(medo_if_branch_t));
        if (!br) { fail(c, "OOM (branch)"); return NULL; }
        br->cond  = resolve_node(c, rd_i32(rec));
        br->block = resolve_node(c, rd_i32(rec + 4));
        br->next  = NULL;
        if (!head) head = br; else tail->next = br;
        tail = br;
    }
    return head;
}

static char **build_params(medo_arena_t *arena, load_ctx_t *c, int32_t off, uint8_t count) {
    if (c->failed || count == 0) return NULL;
    if (off < 0 || (uint32_t)off + count > c->param_count) { fail(c, "param range OOB"); return NULL; }
    char **params = (char **)medo_arena_alloc(arena, sizeof(char *) * count);
    if (!params) { fail(c, "OOM (params)"); return NULL; }
    for (uint8_t i = 0; i < count; i++) {
        params[i] = resolve_str(c, rd_i32(c->param_table + (size_t)(off + i) * 4));
    }
    return params;
}

size_t medo_ast_estimate_arena(const uint8_t *blob, size_t blob_len) {
    if (!blob || blob_len < MEDO_WIRE_HEADER_SIZE) return 0;
    uint16_t node_count   = rd_u16(blob + 5);
    uint32_t list_count   = rd_u32(blob + 7);
    uint32_t branch_count = rd_u32(blob + 11);
    uint32_t param_count  = rd_u32(blob + 15);
    size_t ast_bytes = (size_t)node_count   * sizeof(medo_node_t)
                     + (size_t)list_count   * sizeof(medo_node_list_t)
                     + (size_t)branch_count * sizeof(medo_if_branch_t)
                     + (size_t)param_count  * sizeof(char *);
    /* Headroom for runtime env frames, builtins (10 entries), and objects */
    size_t need = ast_bytes + 4096;
    if (need < 8192) need = 8192;
    if (need > 24576) need = 24576;
    return need;
}

medo_node_t *medo_ast_load(medo_arena_t *arena, const uint8_t *blob, size_t blob_len,
                            char *err_buf, size_t err_buf_len) {
    load_ctx_t ctx = {0};
    ctx.blob = blob; ctx.blob_len = blob_len;
    ctx.err = err_buf; ctx.err_len = err_buf_len;
    if (err_buf && err_buf_len) err_buf[0] = '\0';

    if (!blob || blob_len < MEDO_WIRE_HEADER_SIZE) { fail(&ctx, "blob too small"); return NULL; }

    size_t rec_size;
    if (memcmp(blob, MEDO_WIRE_MAGIC_V2, 4) == 0 && rd_u8(blob + 4) == MEDO_WIRE_VERSION_V2) {
        ctx.is_v2 = true;
        rec_size = MEDO_WIRE_NODE_SIZE_V2;
    } else if (memcmp(blob, MEDO_WIRE_MAGIC_V1, 4) == 0 && rd_u8(blob + 4) == MEDO_WIRE_VERSION_V1) {
        ctx.is_v2 = false;
        rec_size = MEDO_WIRE_NODE_SIZE_V1;
    } else {
        fail(&ctx, "bad magic/version");
        return NULL;
    }

    ctx.node_count   = rd_u16(blob + 5);
    ctx.list_count   = rd_u32(blob + 7);
    ctx.branch_count = rd_u32(blob + 11);
    ctx.param_count  = rd_u32(blob + 15);
    ctx.string_bytes = rd_u32(blob + 19);
    ctx.root_index   = rd_i32(blob + 23);

    if (ctx.node_count == 0) { fail(&ctx, "empty AST"); return NULL; }

    size_t need = (size_t)MEDO_WIRE_HEADER_SIZE
                + (size_t)ctx.node_count   * rec_size
                + (size_t)ctx.list_count   * 4
                + (size_t)ctx.branch_count * 8
                + (size_t)ctx.param_count  * 4
                + (size_t)ctx.string_bytes;
    if (need > blob_len) { fail(&ctx, "blob truncated"); return NULL; }

    ctx.node_table   = blob + MEDO_WIRE_HEADER_SIZE;
    ctx.list_table   = ctx.node_table   + (size_t)ctx.node_count * rec_size;
    ctx.branch_table = ctx.list_table   + (size_t)ctx.list_count * 4;
    ctx.param_table  = ctx.branch_table + (size_t)ctx.branch_count * 8;
    ctx.string_table = ctx.param_table  + (size_t)ctx.param_count * 4;

    if (ctx.root_index < 0 || (uint32_t)ctx.root_index >= ctx.node_count) {
        fail(&ctx, "root index OOB"); return NULL;
    }

    ctx.nodes = (medo_node_t *)medo_arena_alloc(arena, sizeof(medo_node_t) * ctx.node_count);
    if (!ctx.nodes) { fail(&ctx, "OOM (nodes)"); return NULL; }
    memset(ctx.nodes, 0, sizeof(medo_node_t) * ctx.node_count);

    for (uint16_t i = 0; i < ctx.node_count && !ctx.failed; i++) {
        const uint8_t *rec = ctx.node_table + (size_t)i * rec_size;
        medo_node_t *n = &ctx.nodes[i];

        if (ctx.is_v2) {
            n->kind        = (medo_node_kind_t)rd_u8(rec + 0);
            n->op          = (medo_op_t)rd_u8(rec + 1);
            n->bool_val    = rd_u8(rec + 2) != 0;
            n->param_count = rd_u8(rec + 3);
            n->line        = rd_u16(rec + 4);
            uint16_t list_count = rd_u16(rec + 6);
            n->int_val     = rd_i32(rec + 8);
            n->float_val   = rd_f32(rec + 8);
            n->str_val     = resolve_str(&ctx, rd_i32(rec + 12));
            n->name        = resolve_str(&ctx, rd_i32(rec + 16));
            n->a           = resolve_node(&ctx, rd_i16(rec + 20));
            n->b           = resolve_node(&ctx, rd_i16(rec + 22));
            n->c           = resolve_node(&ctx, rd_i16(rec + 24));
            uint16_t branch_cnt = rd_u16(rec + 26);
            int32_t  list_off   = rd_i32(rec + 28);
            int16_t  branch_off = rd_i16(rec + 32);
            int16_t  param_off  = rd_i16(rec + 34);
            n->list     = build_list(arena, &ctx, list_off, list_count);
            n->branches = build_branches(arena, &ctx, branch_off, branch_cnt);
            n->params   = build_params(arena, &ctx, param_off, n->param_count);
        } else {
            n->kind        = (medo_node_kind_t)rd_u8(rec + 0);
            n->op          = (medo_op_t)rd_u8(rec + 1);
            n->bool_val    = rd_u8(rec + 2) != 0;
            n->line        = rd_u16(rec + 3);
            n->int_val     = (int32_t)rd_i64(rec + 5);
            n->float_val   = (float)rd_f64(rec + 13);
            n->str_val     = resolve_str(&ctx, rd_i32(rec + 21));
            n->name        = resolve_str(&ctx, rd_i32(rec + 25));
            n->a           = resolve_node(&ctx, rd_i32(rec + 29));
            n->b           = resolve_node(&ctx, rd_i32(rec + 33));
            n->c           = resolve_node(&ctx, rd_i32(rec + 37));
            int32_t  list_off   = rd_i32(rec + 41);
            uint16_t list_count = rd_u16(rec + 45);
            int32_t  branch_off = rd_i32(rec + 47);
            uint16_t branch_cnt = rd_u16(rec + 51);
            int32_t  param_off  = rd_i32(rec + 53);
            uint8_t  param_cnt  = rd_u8(rec + 57);
            n->list        = build_list(arena, &ctx, list_off, list_count);
            n->branches    = build_branches(arena, &ctx, branch_off, branch_cnt);
            n->params      = build_params(arena, &ctx, param_off, param_cnt);
            n->param_count = param_cnt;
        }
    }

    if (ctx.failed) return NULL;
    return &ctx.nodes[ctx.root_index];
}
