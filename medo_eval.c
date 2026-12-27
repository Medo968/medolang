#include "medo_eval.h"
#include "medo_builtins.h"
#include "medo_hw_libs.h"
#include "kernel.h"
#include <string.h>
#include <stdio.h>

static medo_value_t eval_node(medo_node_t *node, medo_env_t **env, medo_arena_t *arena);
static medo_value_t eval_block(medo_node_t *node, medo_env_t **env, medo_arena_t *arena);

typedef enum { MEDO_SIG_NONE, MEDO_SIG_RETURN, MEDO_SIG_BREAK } medo_signal_t;
static medo_signal_t s_signal = MEDO_SIG_NONE;

/* 8-slot direct-mapped variable cache keyed by (scope, name[0], ptr/hash) for O(1) lookups */
#define ENV_CACHE_SZ 8
typedef struct {
    medo_env_t *scope;
    const char *name;
    medo_env_t *entry;
} env_cache_slot_t;

static env_cache_slot_t s_cache[ENV_CACHE_SZ];

static void env_cache_clear(void) {
    memset(s_cache, 0, sizeof(s_cache));
}

static inline uint32_t cache_idx(const char *name) {
    return (uint32_t)(((unsigned char)name[0] * 31u + ((uintptr_t)name >> 2)) & (ENV_CACHE_SZ - 1u));
}

static inline medo_env_t *env_find(medo_env_t *env, const char *name) {
    if (!env || !name) return NULL;
    uint32_t slot = cache_idx(name);
    char c0 = name[0];

    /* Fast path: direct-mapped O(1) cache hit */
    env_cache_slot_t *cs = &s_cache[slot];
    if (cs->scope == env && cs->name &&
        (cs->name == name || (cs->name[0] == c0 && strcmp(cs->name, name) == 0))) {
        return cs->entry;
    }

    medo_env_t *orig = env;
    while (env) {
        for (medo_env_t *cur = env; cur; cur = cur->next) {
            if (cur->name && (cur->name == name || (cur->name[0] == c0 && strcmp(cur->name, name) == 0))) {
                cs->scope = orig;
                cs->name  = cur->name;
                cs->entry = cur;
                return cur;
            }
        }
        env = env->parent;
    }
    return NULL;
}

void env_set(medo_env_t **env, const char *name, medo_value_t val, medo_arena_t *arena) {
    if (!name) return;
    medo_env_t *existing = env_find(*env, name);
    if (existing) { existing->value = val; return; }
    medo_env_t *new_e = (medo_env_t *)medo_arena_alloc(arena, sizeof(medo_env_t));
    if (!new_e) return;
    new_e->name = medo_arena_strdup(arena, name, strlen(name));
    new_e->value = val;
    new_e->next = *env;
    new_e->parent = (*env) ? (*env)->parent : NULL;
    *env = new_e;
}

static inline medo_value_t *env_get(medo_env_t *env, const char *name) {
    medo_env_t *found = env_find(env, name);
    return found ? &found->value : NULL;
}

static medo_value_t eval_node(medo_node_t *node, medo_env_t **env, medo_arena_t *arena) {
    if (!node || medos_ring2_should_stop()) return medo_val_null();

    switch (node->kind) {
        case MEDO_NODE_PROGRAM:
        case MEDO_NODE_BLOCK:
            return eval_block(node, env, arena);

        case MEDO_NODE_VAR_DECL: {
            medo_value_t val = eval_node(node->a, env, arena);
            env_set(env, node->name, val, arena);
            return val;
        }
        case MEDO_NODE_MEMBER_ASSIGN: {
            medo_value_t obj = eval_node(node->a, env, arena);
            if (obj.type != MEDO_OBJECT) return medo_val_null();
            medo_value_t val = eval_node(node->b, env, arena);
            medo_object_set(arena, obj.as.obj, node->name, val);
            return val;
        }
        case MEDO_NODE_FUNC_DECL: {
            medo_func_t *fn = (medo_func_t *)medo_arena_alloc(arena, sizeof(medo_func_t));
            if (!fn) return medo_val_null();
            fn->name = node->name;
            fn->params = node->params;
            fn->param_count = node->param_count;
            fn->body = node->a;
            fn->builtin_func = NULL;
            medo_value_t v = medo_val_function(fn);
            env_set(env, node->name, v, arena);
            return v;
        }
        case MEDO_NODE_USE_BLOCK:
            return medo_hw_use(node->name, node->list, env, arena);
        case MEDO_NODE_ENUM_DECL:
            return medo_val_null();
        case MEDO_NODE_IF: {
            medo_if_branch_t *br = node->branches;
            while (br) {
                if (br->cond) {
                    if (medo_val_truthy(eval_node(br->cond, env, arena)))
                        return eval_node(br->block, env, arena);
                } else {
                    return eval_node(br->block, env, arena);
                }
                br = br->next;
            }
            return medo_val_null();
        }
        case MEDO_NODE_FOR: {
            while (!medos_ring2_should_stop()) {
                if (!medo_val_truthy(eval_node(node->a, env, arena))) break;
                eval_node(node->b, env, arena);
                if (s_signal == MEDO_SIG_BREAK) { s_signal = MEDO_SIG_NONE; break; }
                if (s_signal == MEDO_SIG_RETURN) break;
            }
            return medo_val_null();
        }
        case MEDO_NODE_BREAK:
            s_signal = MEDO_SIG_BREAK;
            return medo_val_null();
        case MEDO_NODE_RETURN: {
            medo_value_t v = node->a ? eval_node(node->a, env, arena) : medo_val_null();
            s_signal = MEDO_SIG_RETURN;
            return v;
        }
        case MEDO_NODE_DO_CHAIN: {
            medo_node_list_t *list = node->list;
            medo_value_t last = medo_val_null();
            while (list && !medos_ring2_should_stop()) {
                last = eval_node(list->node, env, arena);
                list = list->next;
            }
            if (node->c && !medos_ring2_should_stop()) eval_node(node->c, env, arena);
            return last;
        }
        case MEDO_NODE_EXPR_STMT:
            return eval_node(node->a, env, arena);
        case MEDO_NODE_LITERAL_INT:    return medo_val_int(node->int_val);
        case MEDO_NODE_LITERAL_FLOAT:  return medo_val_float(node->float_val);
        case MEDO_NODE_LITERAL_STRING: return medo_val_string(arena, node->str_val, node->str_val ? strlen(node->str_val) : 0);
        case MEDO_NODE_LITERAL_BOOL:   return medo_val_bool(node->bool_val);
        case MEDO_NODE_LITERAL_NULL:   return medo_val_null();
        case MEDO_NODE_IDENT: {
            medo_value_t *v = env_get(*env, node->name);
            return v ? *v : medo_val_null();
        }
        case MEDO_NODE_MEMBER: {
            medo_value_t obj = eval_node(node->a, env, arena);
            if (obj.type == MEDO_OBJECT) {
                medo_value_t *field = medo_object_get(obj.as.obj, node->name);
                if (field) return *field;
            }
            return medo_val_null();
        }
        case MEDO_NODE_CALL: {
            medo_value_t callee = eval_node(node->a, env, arena);
            if (callee.type == MEDO_FUNCTION) {
                if (callee.as.fn->builtin_func) {
                    medo_value_t args[16];
                    int argc = 0;
                    medo_node_list_t *arg_list = node->list;
                    while (arg_list && argc < 16) {
                        args[argc++] = eval_node(arg_list->node, env, arena);
                        arg_list = arg_list->next;
                    }
                    return callee.as.fn->builtin_func(args, argc, arena);
                }
                medo_env_t *call_env = NULL;
                medo_node_list_t *arg_list = node->list;
                for (int i = 0; i < callee.as.fn->param_count; i++) {
                    medo_value_t arg = eval_node(arg_list ? arg_list->node : NULL, env, arena);
                    env_set(&call_env, callee.as.fn->params[i], arg, arena);
                    if (arg_list) arg_list = arg_list->next;
                }
                if (!call_env) {
                    call_env = (medo_env_t *)medo_arena_alloc(arena, sizeof(medo_env_t));
                    if (!call_env) return medo_val_null();
                    call_env->name = NULL;
                    call_env->next = NULL;
                }
                call_env->parent = *env;
                medo_value_t ret = eval_node(callee.as.fn->body, &call_env, arena);
                s_signal = MEDO_SIG_NONE;
                return ret;
            }
            return medo_val_null();
        }
        case MEDO_NODE_BINOP: {
            medo_value_t left = eval_node(node->a, env, arena);
            if (node->op == MEDO_OP_AND) {
                return medo_val_truthy(left) ? medo_val_bool(medo_val_truthy(eval_node(node->b, env, arena))) : medo_val_bool(false);
            }
            if (node->op == MEDO_OP_OR) {
                return medo_val_truthy(left) ? medo_val_bool(true) : medo_val_bool(medo_val_truthy(eval_node(node->b, env, arena)));
            }
            medo_value_t right = eval_node(node->b, env, arena);
            if (node->op == MEDO_OP_ADD && (left.type == MEDO_STRING || right.type == MEDO_STRING)) {
                char sb[512], sr[256];
                medo_val_to_string(left, sb, sizeof(sb));
                medo_val_to_string(right, sr, sizeof(sr));
                size_t l1 = strlen(sb), l2 = strlen(sr);
                if (l1 + l2 >= sizeof(sb)) l2 = sizeof(sb) - l1 - 1;
                memcpy(sb + l1, sr, l2);
                sb[l1 + l2] = '\0';
                return medo_val_string(arena, sb, l1 + l2);
            }
            if (left.type == MEDO_INT && right.type == MEDO_INT) {
                int32_t a = left.as.i, b = right.as.i;
                switch (node->op) {
                    case MEDO_OP_ADD: return medo_val_int(a + b);
                    case MEDO_OP_SUB: return medo_val_int(a - b);
                    case MEDO_OP_MUL: return medo_val_int(a * b);
                    case MEDO_OP_DIV: return medo_val_int(b == 0 ? 0 : a / b);
                    case MEDO_OP_POW: { int32_t r = 1; while (b-- > 0) r *= a; return medo_val_int(r); }
                    case MEDO_OP_EQ:  return medo_val_bool(a == b);
                    case MEDO_OP_NEQ: return medo_val_bool(a != b);
                    case MEDO_OP_LT:  return medo_val_bool(a < b);
                    case MEDO_OP_GT:  return medo_val_bool(a > b);
                    case MEDO_OP_LE:  return medo_val_bool(a <= b);
                    case MEDO_OP_GE:  return medo_val_bool(a >= b);
                    default: break;
                }
            }
            float fa = medo_val_as_number(left), fb = medo_val_as_number(right);
            switch (node->op) {
                case MEDO_OP_ADD: return medo_val_float(fa + fb);
                case MEDO_OP_SUB: return medo_val_float(fa - fb);
                case MEDO_OP_MUL: return medo_val_float(fa * fb);
                case MEDO_OP_DIV: return medo_val_float(fb == 0.0f ? 0.0f : fa / fb);
                case MEDO_OP_EQ:  return medo_val_bool(medo_val_equal(left, right));
                case MEDO_OP_NEQ: return medo_val_bool(!medo_val_equal(left, right));
                case MEDO_OP_LT:  return medo_val_bool(fa < fb);
                case MEDO_OP_GT:  return medo_val_bool(fa > fb);
                case MEDO_OP_LE:  return medo_val_bool(fa <= fb);
                case MEDO_OP_GE:  return medo_val_bool(fa >= fb);
                default: return medo_val_null();
            }
        }
        case MEDO_NODE_UNOP: {
            medo_value_t v = eval_node(node->a, env, arena);
            if (node->op == MEDO_OP_NEG) {
                if (v.type == MEDO_INT) return medo_val_int(-v.as.i);
                if (v.type == MEDO_FLOAT) return medo_val_float(-v.as.f);
            }
            return v;
        }
        default:
            return medo_val_null();
    }
}

static medo_value_t eval_block(medo_node_t *node, medo_env_t **env, medo_arena_t *arena) {
    medo_node_list_t *list = node->list;
    medo_value_t last = medo_val_null();
    while (list && !medos_ring2_should_stop()) {
        last = eval_node(list->node, env, arena);
        if (s_signal != MEDO_SIG_NONE) return last;
        list = list->next;
    }
    return last;
}

medo_value_t medo_eval(medo_node_t *node, medo_env_t **env, medo_arena_t *arena) {
    s_signal = MEDO_SIG_NONE;
    env_cache_clear();
    return eval_node(node, env, arena);
}
