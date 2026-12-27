#pragma once
#include "medo_types.h"
#include "medo_parser.h"

typedef struct medo_env {
    struct medo_env *parent;
    char *name;
    medo_value_t value;
    struct medo_env *next;
} medo_env_t;

medo_value_t medo_eval(medo_node_t *node, medo_env_t **env, medo_arena_t *arena);
void env_set(medo_env_t **env, const char *name, medo_value_t val, medo_arena_t *arena);