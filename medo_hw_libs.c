#include "medo_hw_libs.h"
#include "kernel.h"
#include <string.h>

static medo_value_t eval_field_value(medo_node_t *field_node, medo_env_t **env, medo_arena_t *arena) {
    if (field_node->kind != MEDO_NODE_VAR_DECL) return medo_val_null();
    return medo_eval(field_node->a, env, arena);
}

medo_value_t medo_hw_use(const char *libname, medo_node_list_t *fields,
                         medo_env_t **env, medo_arena_t *arena) {
    medo_value_t objval = medo_val_object(arena, libname);
    medo_object_t *obj = objval.as.obj;

    if (strcmp(libname, "arduino_nano") == 0) {
        medo_object_set(arena, obj, "rx", medo_val_int(16));
        medo_object_set(arena, obj, "tx", medo_val_int(17));
        medo_object_set(arena, obj, "d4", medo_val_int(4));
        medo_object_set(arena, obj, "d5", medo_val_int(5));
        medo_object_set(arena, obj, "d6", medo_val_int(6));
        medo_object_set(arena, obj, "d3", medo_val_int(3));
        medo_node_list_t *cur = fields;
        while (cur) {
            medo_node_t *field = cur->node;
            if (field->kind == MEDO_NODE_VAR_DECL) {
                medo_value_t val = eval_field_value(field, env, arena);
                medo_object_set(arena, obj, field->name, val);
            }
            cur = cur->next;
        }
    }
    else if (strcmp(libname, "l298n") == 0) {
        medo_object_set(arena, obj, "in1", medo_val_int(27));
        medo_object_set(arena, obj, "in2", medo_val_int(26));
        medo_object_set(arena, obj, "in3", medo_val_int(25));
        medo_object_set(arena, obj, "in4", medo_val_int(33));
        medo_object_set(arena, obj, "ena", medo_val_int(14));
        medo_object_set(arena, obj, "enb", medo_val_int(12));
        medo_node_list_t *cur = fields;
        while (cur) {
            medo_node_t *field = cur->node;
            if (field->kind == MEDO_NODE_VAR_DECL) {
                medo_value_t val = eval_field_value(field, env, arena);
                medo_object_set(arena, obj, field->name, val);
            }
            cur = cur->next;
        }
    }
    else if (strcmp(libname, "servo") == 0) {
        medo_object_set(arena, obj, "vertical", medo_val_int(18));
        medo_object_set(arena, obj, "horizontal", medo_val_int(19));
        medo_node_list_t *cur = fields;
        while (cur) {
            medo_node_t *field = cur->node;
            if (field->kind == MEDO_NODE_VAR_DECL) {
                medo_value_t val = eval_field_value(field, env, arena);
                medo_object_set(arena, obj, field->name, val);
            }
            cur = cur->next;
        }
    }
    else if (strcmp(libname, "specs") == 0) {
        uint32_t cpu_info[2] = {0,0};
        syscall_args_t sc = { .id = SYSCALL_CPU_INFO, .data_out = cpu_info, .data_len = sizeof(cpu_info) };
        medos_syscall(&sc);
        medo_object_set(arena, obj, "cpu_mhz", medo_val_int(cpu_info[0]));
        medo_object_set(arena, obj, "cores", medo_val_int(cpu_info[1]));
        uint32_t mem_info[2] = {0,0};
        syscall_args_t sc2 = { .id = SYSCALL_MEM_INFO, .data_out = mem_info, .data_len = sizeof(mem_info) };
        medos_syscall(&sc2);
        medo_object_set(arena, obj, "ram_used", medo_val_int(mem_info[0]));
        medo_object_set(arena, obj, "ram_free", medo_val_int(mem_info[1]));
    }

    env_set(env, libname, objval, arena);
    return objval;
}