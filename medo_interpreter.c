/**
 * MedOS v6 Ring 2 — Medo DSL Runtime (Compiled AST Only)
 * =======================================================
 * Browser compiles .medo -> MAS2/MAS1 binary AST; ESP32 loads & evaluates
 * with zero on-chip lex/parse overhead and a right-sized arena.
 */

#include "medo_interpreter.h"
#include "kernel.h"
#include "medo_parser.h"
#include "medo_eval.h"
#include "medo_types.h"
#include "medo_builtins.h"
#include "medo_ast_load.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "MedOS/Medo";

static void write_out(char *out_buf, size_t out_len, const char *s) {
    if (!out_buf || out_len == 0 || !s) return;
    size_t cur = strlen(out_buf);
    if (cur >= out_len - 1) return;
    size_t rem = out_len - cur - 1;
    size_t len = strlen(s);
    if (len > rem) len = rem;
    memcpy(out_buf + cur, s, len);
    out_buf[cur + len] = '\0';
}

esp_err_t medo_interpreter_init(void) {
    ESP_LOGI(TAG, "Medo DSL compiled runtime ready");
    return ESP_OK;
}

esp_err_t medo_interpreter_exec(const char *code, char *out_buf, size_t out_len) {
    (void)code;
    if (out_buf && out_len > 0) out_buf[0] = '\0';
    write_out(out_buf, out_len,
              "Error: raw .medo source parser removed in MedOS v6 to save flash/RAM. Compile in the Web IDE.\n");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t medo_interpreter_exec_compiled(const uint8_t *blob, size_t blob_len,
                                         char *out_buf, size_t out_len) {
    if (out_buf && out_len > 0) out_buf[0] = '\0';

    size_t arena_size = medo_ast_estimate_arena(blob, blob_len);
    if (arena_size == 0) {
        write_out(out_buf, out_len, "Load error: invalid AST header\n");
        return ESP_FAIL;
    }

    uint8_t *arena_mem = (uint8_t *)medos_malloc(arena_size, "medo_arena");
    if (!arena_mem) {
        write_out(out_buf, out_len, "OOM allocating Medo arena\n");
        return ESP_ERR_NO_MEM;
    }

    medo_arena_t arena;
    medo_arena_init(&arena, arena_mem, arena_size);

    char err[96];
    medo_node_t *ast = medo_ast_load(&arena, blob, blob_len, err, sizeof(err));
    if (!ast) {
        write_out(out_buf, out_len, err);
        write_out(out_buf, out_len, "\n");
        medos_free(arena_mem);
        return ESP_FAIL;
    }

    medo_env_t *env = NULL;
    medo_builtins_init(&env, &arena);

    medos_ring2_clear_stop();
    medo_value_t result = medo_eval(ast, &env, &arena);

    if (result.type != MEDO_NULL && out_buf && out_len > 0) {
        char res_str[96];
        medo_val_to_string(result, res_str, sizeof(res_str));
        write_out(out_buf, out_len, res_str);
        write_out(out_buf, out_len, "\n");
    }

    medos_free(arena_mem);
    return ESP_OK;
}

void medo_interpreter_deinit(void) {
    ESP_LOGI(TAG, "Medo DSL runtime deinitialized");
}
