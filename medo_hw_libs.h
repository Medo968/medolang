#pragma once
#include "medo_types.h"
#include "medo_parser.h"
#include "medo_eval.h"

medo_value_t medo_hw_use(const char *libname, medo_node_list_t *fields,
                         medo_env_t **env, medo_arena_t *arena);