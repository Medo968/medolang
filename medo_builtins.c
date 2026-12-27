#include "medo_builtins.h"
#include "medo_interop.h"
#include "medo_bridge.h"
#include "medo_os.h"
#include "medo_stdlib.h"
#include "medo_lexer.h"
#include "medo_parser.h"
#include "medo_eval.h"
#include "kernel.h"
#include "driver/gpio.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static medo_value_t builtin_tal3(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc >= 1) {
        char buf[160];
        medo_val_to_string(args[0], buf, sizeof(buf));
        syscall_args_t sc = { .id = SYSCALL_LOG, .data_in = buf };
        medos_syscall(&sc);
    }
    return medo_val_null();
}

static medo_value_t builtin_pin_mode(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_null();
    int pin = medo_val_as_int(args[0]);
    char mode_str[8];
    medo_val_to_string(args[1], mode_str, sizeof(mode_str));
    gpio_mode_t mode = (strcmp(mode_str, "out") == 0) ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT;
    syscall_args_t sc = { .id = SYSCALL_PIN_MODE, .arg0 = (uint32_t)pin, .arg1 = (uint32_t)mode };
    return medo_val_int(medos_syscall(&sc));
}

static medo_value_t builtin_pin_write(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_null();
    syscall_args_t sc = { .id = SYSCALL_PIN_WRITE, .arg0 = (uint32_t)medo_val_as_int(args[0]), .arg1 = (uint32_t)medo_val_as_int(args[1]) };
    return medo_val_int(medos_syscall(&sc));
}

static medo_value_t builtin_pin_read(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_null();
    syscall_args_t sc = { .id = SYSCALL_PIN_READ, .arg0 = (uint32_t)medo_val_as_int(args[0]) };
    return medo_val_int(medos_syscall(&sc));
}

static medo_value_t builtin_pwm(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_null();
    syscall_args_t sc = {
        .id = SYSCALL_PWM_SET,
        .arg0 = (uint32_t)medo_val_as_int(args[0]),
        .arg1 = (uint32_t)medo_val_as_int(args[1]),
        .arg2 = (argc > 2) ? (uint32_t)medo_val_as_int(args[2]) : 0u,
    };
    return medo_val_int(medos_syscall(&sc));
}

static medo_value_t builtin_wait(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_null();
    syscall_args_t sc = { .id = SYSCALL_DELAY_MS, .arg0 = (uint32_t)medo_val_as_int(args[0]) };
    medos_syscall(&sc);
    return medo_val_null();
}

static medo_value_t builtin_millis(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc; (void)arena;
    syscall_args_t sc = { .id = SYSCALL_MILLIS };
    return medo_val_int(medos_syscall(&sc));
}

static medo_value_t builtin_mem(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc;
    uint32_t info[2] = {0, 0};
    syscall_args_t sc = { .id = SYSCALL_MEM_INFO, .data_out = info, .data_len = sizeof(info) };
    medos_syscall(&sc);
    medo_value_t objval = medo_val_object(arena, "specs");
    if (objval.type != MEDO_OBJECT) return medo_val_null();
    medo_object_set(arena, objval.as.obj, "used", medo_val_int((int32_t)info[0]));
    medo_object_set(arena, objval.as.obj, "free", medo_val_int((int32_t)info[1]));
    return objval;
}

static medo_value_t builtin_uart_read(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    int port = medo_val_as_int(args[0]);
    int timeout_ms = (argc > 1) ? medo_val_as_int(args[1]) : 100;
    char buf[128];
    syscall_args_t sc = {
        .id = SYSCALL_UART_READ,
        .arg0 = (uint32_t)port,
        .arg1 = (uint32_t)timeout_ms,
        .data_out = buf,
        .data_len = sizeof(buf) - 1,
    };
    int n = medos_syscall(&sc);
    if (n <= 0) return medo_val_null();
    buf[n] = '\0';
    return medo_val_string(arena, buf, (size_t)n);
}

static medo_value_t builtin_uart_write(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_int(-1);
    char str[160];
    medo_val_to_string(args[1], str, sizeof(str));
    syscall_args_t sc = {
        .id = SYSCALL_UART_WRITE,
        .arg0 = (uint32_t)medo_val_as_int(args[0]),
        .data_in = str,
        .data_len = strlen(str),
    };
    return medo_val_int(medos_syscall(&sc));
}

/* ── Systems & Math builtins for complex Medo programs ── */
static medo_value_t builtin_abs(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_int(0);
    int32_t v = medo_val_as_int(args[0]);
    return medo_val_int(v < 0 ? -v : v);
}

static medo_value_t builtin_min(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_int(0);
    int32_t a = medo_val_as_int(args[0]), b = medo_val_as_int(args[1]);
    return medo_val_int(a < b ? a : b);
}

static medo_value_t builtin_max(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_int(0);
    int32_t a = medo_val_as_int(args[0]), b = medo_val_as_int(args[1]);
    return medo_val_int(a > b ? a : b);
}

static medo_value_t builtin_clamp(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 3) return medo_val_int(0);
    int32_t v = medo_val_as_int(args[0]), lo = medo_val_as_int(args[1]), hi = medo_val_as_int(args[2]);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return medo_val_int(v);
}

static medo_value_t builtin_map_range(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 5) return medo_val_int(0);
    int32_t x = medo_val_as_int(args[0]);
    int32_t in_min = medo_val_as_int(args[1]), in_max = medo_val_as_int(args[2]);
    int32_t out_min = medo_val_as_int(args[3]), out_max = medo_val_as_int(args[4]);
    int32_t denom = in_max - in_min;
    if (denom == 0) return medo_val_int(out_min);
    return medo_val_int((x - in_min) * (out_max - out_min) / denom + out_min);
}

static medo_value_t builtin_list_new(medo_value_t *args, int argc, medo_arena_t *arena) {
    uint16_t cap = (argc > 0) ? (uint16_t)medo_val_as_int(args[0]) : 8;
    return medo_val_list(arena, cap);
}

static medo_value_t builtin_list_push(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 2 || args[0].type != MEDO_LIST) return medo_val_bool(false);
    return medo_val_bool(medo_list_push(arena, args[0].as.list, args[1]));
}

static medo_value_t builtin_list_get(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2 || args[0].type != MEDO_LIST) return medo_val_null();
    return medo_list_get(args[0].as.list, medo_val_as_int(args[1]));
}

static medo_value_t builtin_list_set(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 3 || args[0].type != MEDO_LIST) return medo_val_bool(false);
    return medo_val_bool(medo_list_set(args[0].as.list, medo_val_as_int(args[1]), args[2]));
}

static medo_value_t builtin_list_len(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_int(0);
    if (args[0].type == MEDO_LIST && args[0].as.list) return medo_val_int((int32_t)args[0].as.list->len);
    if (args[0].type == MEDO_STRING && args[0].as.s) return medo_val_int((int32_t)strlen(args[0].as.s));
    return medo_val_int(0);
}

static medo_value_t builtin_fs_read(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], path, sizeof(path));
    char buf[256];
    syscall_args_t sc = { .id = SYSCALL_FS_READ, .data_in = path, .data_out = buf, .data_len = sizeof(buf) };
    int32_t n = medos_syscall(&sc);
    if (n < 0) return medo_val_null();
    return medo_val_string(arena, buf, (size_t)n);
}

static medo_value_t builtin_fs_write(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_int(-1);
    char path[MEDOS_MAX_PATH];
    char data[256];
    medo_val_to_string(args[0], path, sizeof(path));
    medo_val_to_string(args[1], data, sizeof(data));
    syscall_args_t sc = { .id = SYSCALL_FS_WRITE, .data_in = path, .data_out = data, .data_len = strlen(data) };
    return medo_val_int(medos_syscall(&sc));
}

/* ── Ring 0 Super-Builtins (native C hot loops for DSP, math & control) ── */
static medo_value_t builtin_list_sum(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1 || args[0].type != MEDO_LIST || !args[0].as.list) return medo_val_int(0);
    int32_t sum = 0;
    for (uint16_t i = 0; i < args[0].as.list->len; i++) {
        sum += medo_val_as_int(args[0].as.list->items[i]);
    }
    return medo_val_int(sum);
}

static medo_value_t builtin_list_avg(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1 || args[0].type != MEDO_LIST || !args[0].as.list || args[0].as.list->len == 0) {
        return medo_val_int(0);
    }
    int32_t sum = 0;
    for (uint16_t i = 0; i < args[0].as.list->len; i++) {
        sum += medo_val_as_int(args[0].as.list->items[i]);
    }
    return medo_val_int(sum / (int32_t)args[0].as.list->len);
}

static medo_value_t builtin_list_dot(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2 || args[0].type != MEDO_LIST || args[1].type != MEDO_LIST ||
        !args[0].as.list || !args[1].as.list) return medo_val_int(0);
    uint16_t n = args[0].as.list->len < args[1].as.list->len ? args[0].as.list->len : args[1].as.list->len;
    int32_t dot = 0;
    for (uint16_t i = 0; i < n; i++) {
        dot += medo_val_as_int(args[0].as.list->items[i]) * medo_val_as_int(args[1].as.list->items[i]);
    }
    return medo_val_int(dot);
}

static medo_value_t builtin_iir_filter(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 3) return medo_val_int(0);
    int32_t prev = medo_val_as_int(args[0]);
    int32_t sample = medo_val_as_int(args[1]);
    int32_t alpha_pct = medo_val_as_int(args[2]); /* 0..100 */
    if (alpha_pct < 0) alpha_pct = 0;
    if (alpha_pct > 100) alpha_pct = 100;
    return medo_val_int(prev + (alpha_pct * (sample - prev)) / 100);
}

static medo_value_t builtin_pwm_ramp(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 4) return medo_val_int(-1);
    int32_t ch = medo_val_as_int(args[0]);
    int32_t start_d = medo_val_as_int(args[1]);
    int32_t end_d = medo_val_as_int(args[2]);
    int32_t dur_ms = medo_val_as_int(args[3]);
    int32_t pin = (argc > 4) ? medo_val_as_int(args[4]) : 0;
    int32_t steps = dur_ms / 10;
    if (steps < 1) steps = 1;
    for (int32_t i = 0; i <= steps && !medos_ring2_should_stop(); i++) {
        int32_t duty = start_d + (end_d - start_d) * i / steps;
        syscall_args_t sc = { .id = SYSCALL_PWM_SET, .arg0 = (uint32_t)ch, .arg1 = (uint32_t)duty, .arg2 = (uint32_t)pin };
        medos_syscall(&sc);
        if (i < steps) {
            syscall_args_t dsc = { .id = SYSCALL_DELAY_MS, .arg0 = 10 };
            medos_syscall(&dsc);
        }
    }
    return medo_val_int(end_d);
}

/* pid_step(setpoint, measured, kp, ki, kd, state_list[integral, prev_err]) */
static medo_value_t builtin_pid_step(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 5) return medo_val_int(0);
    int32_t err = medo_val_as_int(args[0]) - medo_val_as_int(args[1]);
    int32_t kp = medo_val_as_int(args[2]);
    int32_t ki = medo_val_as_int(args[3]);
    int32_t kd = medo_val_as_int(args[4]);
    int32_t integral = 0, prev_err = 0;
    medo_list_t *st = (argc > 5 && args[5].type == MEDO_LIST) ? args[5].as.list : NULL;
    if (st && st->len >= 2) {
        integral = medo_val_as_int(st->items[0]);
        prev_err = medo_val_as_int(st->items[1]);
    }
    integral += err;
    int32_t deriv = err - prev_err;
    if (st && st->len >= 2) {
        medo_list_set(st, 0, medo_val_int(integral));
        medo_list_set(st, 1, medo_val_int(err));
    }
    /* Scaled by 100 so integer scripts get 0.01 gain precision */
    return medo_val_int((kp * err + ki * integral + kd * deriv) / 100);
}

/* ── Multi-Language Interop (Python, C++) & Smart Import ── */
static medo_value_t builtin_py_eval(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char code[1024], out[2048];
    medo_val_to_string(args[0], code, sizeof(code));
    if (medo_interop_py_eval(code, out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_py_run(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char path[MEDOS_MAX_PATH], extra[256] = {0}, out[2048];
    medo_val_to_string(args[0], path, sizeof(path));
    if (argc > 1) medo_val_to_string(args[1], extra, sizeof(extra));
    if (medo_interop_py_run(path, extra, out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_cpp_eval(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char body[1024], out[2048];
    medo_val_to_string(args[0], body, sizeof(body));
    if (medo_interop_cpp_eval(body, out, sizeof(out)) < 0) return medo_val_string(arena, out, strlen(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_cpp_run(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char path[MEDOS_MAX_PATH], extra[256] = {0}, out[2048];
    medo_val_to_string(args[0], path, sizeof(path));
    if (argc > 1) medo_val_to_string(args[1], extra, sizeof(extra));
    if (medo_interop_cpp_run(path, extra, out, sizeof(out)) < 0) return medo_val_string(arena, out, strlen(out));
    return medo_val_string(arena, out, strlen(out));
}

static bool has_ext_ci(const char *path, const char *ext) {
    size_t pl = strlen(path), el = strlen(ext);
    return pl >= el && strcmp(path + pl - el, ext) == 0;
}

static medo_value_t builtin_import(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char path[MEDOS_MAX_PATH], extra[256] = {0}, out[2048];
    medo_val_to_string(args[0], path, sizeof(path));
    if (argc > 1) medo_val_to_string(args[1], extra, sizeof(extra));

    if (has_ext_ci(path, ".py")) {
        if (medo_interop_py_run(path, extra, out, sizeof(out)) < 0) return medo_val_null();
        return medo_val_string(arena, out, strlen(out));
    }
    if (has_ext_ci(path, ".cpp") || has_ext_ci(path, ".cc") || has_ext_ci(path, ".c")) {
        if (medo_interop_cpp_run(path, extra, out, sizeof(out)) < 0) return medo_val_string(arena, out, strlen(out));
        return medo_val_string(arena, out, strlen(out));
    }
    /* Default: import and execute a .medo module */
    FILE *f = fopen(path, "rb");
    if (!f) return medo_val_null();
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 256 * 1024) { fclose(f); return medo_val_null(); }
    char *src = (char *)malloc((size_t)sz + 1);
    if (!src) { fclose(f); return medo_val_null(); }
    size_t n = fread(src, 1, (size_t)sz, f);
    fclose(f);
    src[n] = '\0';

    size_t asz = 128u * 1024u;
    uint8_t *am = (uint8_t *)malloc(asz);
    if (!am) { free(src); return medo_val_null(); }
    medo_arena_t sub;
    medo_arena_init(&sub, am, asz);
    medo_token_stream_t tok;
    char err[128] = {0};
    medo_value_t res = medo_val_null();
    if (medo_lex(&sub, src, &tok, err, sizeof(err))) {
        medo_node_t *ast = medo_parse(&sub, &tok, err, sizeof(err));
        if (ast) {
            medo_env_t *sub_env = NULL;
            medo_builtins_init(&sub_env, &sub);
            medo_value_t r = medo_eval(ast, &sub_env, &sub);
            char rs[256];
            medo_val_to_string(r, rs, sizeof(rs));
            res = medo_val_string(arena, rs, strlen(rs));
        }
    }
    free(am);
    free(src);
    return res;
}

static medo_value_t builtin_bridge_set(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_int(-1);
    char k[64], v[512];
    medo_val_to_string(args[0], k, sizeof(k));
    medo_val_to_string(args[1], v, sizeof(v));
    return medo_val_int(medo_bridge_set_var(k, v));
}

static medo_value_t builtin_bridge_get(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char k[64], out[512];
    medo_val_to_string(args[0], k, sizeof(k));
    if (medo_bridge_get_var(k, out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_bridge_export(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 3) return medo_val_int(-1);
    char name[64], lang[16], path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], name, sizeof(name));
    medo_val_to_string(args[1], lang, sizeof(lang));
    medo_val_to_string(args[2], path, sizeof(path));
    return medo_val_int(medo_bridge_export_func(name, lang, path));
}

static medo_value_t builtin_bridge_call(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char name[64], csv[512] = {0}, out[2048];
    medo_val_to_string(args[0], name, sizeof(name));
    if (argc > 1) {
        size_t pos = 0;
        for (int i = 1; i < argc && pos + 2 < sizeof(csv); i++) {
            char tmp[128];
            medo_val_to_string(args[i], tmp, sizeof(tmp));
            if (i > 1) csv[pos++] = ',';
            size_t n = strlen(tmp);
            if (pos + n >= sizeof(csv)) n = sizeof(csv) - pos - 1;
            memcpy(csv + pos, tmp, n);
            pos += n;
            csv[pos] = '\0';
        }
    }
    medo_bridge_call_func(name, csv, out, sizeof(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_bridge_clear(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc; (void)arena;
    return medo_val_int(medo_bridge_clear());
}

/* ── OS / System & Python venv/pip/lib builtins ── */
static medo_value_t builtin_os_exec(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char cmd[1024], out[2048];
    medo_val_to_string(args[0], cmd, sizeof(cmd));
    medo_os_exec(cmd, out, sizeof(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_os_env(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char name[128], out[1024];
    medo_val_to_string(args[0], name, sizeof(name));
    if (medo_os_env(name, out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_os_cwd(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc;
    char out[512];
    if (medo_os_cwd(out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_os_chdir(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_int(-1);
    char path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], path, sizeof(path));
    return medo_val_int(medo_os_chdir(path));
}

static medo_value_t builtin_os_exists(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_bool(false);
    char path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], path, sizeof(path));
    return medo_val_bool(medo_os_exists(path) != 0);
}

static medo_value_t builtin_os_mkdir(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_int(-1);
    char path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], path, sizeof(path));
    return medo_val_int(medo_os_mkdir(path));
}

static medo_value_t builtin_os_remove(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 1) return medo_val_int(-1);
    char path[MEDOS_MAX_PATH];
    medo_val_to_string(args[0], path, sizeof(path));
    return medo_val_int(medo_os_remove(path));
}

static medo_value_t builtin_os_platform(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc;
    const char *p = medo_os_platform();
    return medo_val_string(arena, p, strlen(p));
}

static medo_value_t builtin_py_use_venv(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char path[MEDOS_MAX_PATH], out[512];
    medo_val_to_string(args[0], path, sizeof(path));
    medo_interop_set_venv(path, out, sizeof(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_py_which(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)args; (void)argc;
    char out[512];
    medo_interop_get_python(out, sizeof(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_py_pip_install(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char pkg[256], out[2048];
    medo_val_to_string(args[0], pkg, sizeof(pkg));
    medo_interop_pip_install(pkg, out, sizeof(out));
    return medo_val_string(arena, out, strlen(out));
}

static medo_value_t builtin_py_call(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 2) return medo_val_null();
    char mod[128], fn[128], csv[512] = {0}, out[2048];
    medo_val_to_string(args[0], mod, sizeof(mod));
    medo_val_to_string(args[1], fn, sizeof(fn));
    if (argc > 2) {
        size_t pos = 0;
        for (int i = 2; i < argc && pos + 2 < sizeof(csv); i++) {
            char tmp[128];
            medo_val_to_string(args[i], tmp, sizeof(tmp));
            if (i > 2) csv[pos++] = ',';
            size_t n = strlen(tmp);
            if (pos + n >= sizeof(csv)) n = sizeof(csv) - pos - 1;
            memcpy(csv + pos, tmp, n);
            pos += n;
            csv[pos] = '\0';
        }
    }
    if (medo_interop_py_call_lib(mod, fn, csv, out, sizeof(out)) < 0) return medo_val_null();
    return medo_val_string(arena, out, strlen(out));
}

/* ── String builtins ── */
static medo_value_t builtin_str_trim(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char s[512];
    medo_val_to_string(args[0], s, sizeof(s));
    char *start = s;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
    size_t len = strlen(start);
    while (len > 0 && (start[len - 1] == ' ' || start[len - 1] == '\t' ||
                       start[len - 1] == '\r' || start[len - 1] == '\n')) len--;
    return medo_val_string(arena, start, len);
}

static medo_value_t builtin_str_upper(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char s[512];
    medo_val_to_string(args[0], s, sizeof(s));
    for (char *p = s; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
    }
    return medo_val_string(arena, s, strlen(s));
}

static medo_value_t builtin_str_lower(medo_value_t *args, int argc, medo_arena_t *arena) {
    if (argc < 1) return medo_val_null();
    char s[512];
    medo_val_to_string(args[0], s, sizeof(s));
    for (char *p = s; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    }
    return medo_val_string(arena, s, strlen(s));
}

static medo_value_t builtin_str_contains(medo_value_t *args, int argc, medo_arena_t *arena) {
    (void)arena;
    if (argc < 2) return medo_val_bool(false);
    char hay[512], needle[128];
    medo_val_to_string(args[0], hay, sizeof(hay));
    medo_val_to_string(args[1], needle, sizeof(needle));
    return medo_val_bool(strstr(hay, needle) != NULL);
}

/* ── Stdlib: Dicts, Classes/Objects, Lists(handle), JSON, HTTP, Try/Catch ── */
static medo_value_t builtin_dict_new(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)a; (void)n; char h[32];
    if (medo_dict_new(h, sizeof(h)) != 0) return medo_val_null();
    return medo_val_string(ar, h, strlen(h));
}
static medo_value_t builtin_dict_set(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 3) return medo_val_int(-1);
    char h[32], k[64], v[512];
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[1], k, sizeof(k));
    medo_val_to_string(a[2], v, sizeof(v));
    return medo_val_int(medo_dict_set(h, k, v) == 0 ? 1 : 0);
}
static medo_value_t builtin_dict_get(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 2) return medo_val_string(ar, "", 0);
    char h[32], k[64], v[512] = "";
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[1], k, sizeof(k));
    medo_dict_get(h, k, v, sizeof(v));
    return medo_val_string(ar, v, strlen(v));
}
static medo_value_t builtin_dict_has(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 2) return medo_val_bool(false);
    char h[32], k[64];
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[1], k, sizeof(k));
    return medo_val_bool(medo_dict_has(h, k) != 0);
}
static medo_value_t builtin_dict_del(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 2) return medo_val_int(0);
    char h[32], k[64];
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[1], k, sizeof(k));
    return medo_val_int(medo_dict_del(h, k));
}
static medo_value_t builtin_dict_keys(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_null();
    char h[32], lh[32];
    medo_val_to_string(a[0], h, sizeof(h));
    if (medo_dict_keys(h, lh, sizeof(lh)) != 0) return medo_val_null();
    return medo_val_string(ar, lh, strlen(lh));
}
static medo_value_t builtin_dict_len(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 1) return medo_val_int(0);
    char h[32]; medo_val_to_string(a[0], h, sizeof(h));
    return medo_val_int(medo_dict_len(h));
}
static medo_value_t builtin_slist_new(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)a; (void)n; char h[32];
    if (medo_slist_new(h, sizeof(h)) != 0) return medo_val_null();
    return medo_val_string(ar, h, strlen(h));
}
static medo_value_t builtin_slist_push(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 2) return medo_val_int(-1);
    char h[32], v[512];
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[1], v, sizeof(v));
    return medo_val_int(medo_slist_push(h, v));
}
static medo_value_t builtin_slist_get(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 2) return medo_val_string(ar, "", 0);
    char h[32], v[512] = "";
    medo_val_to_string(a[0], h, sizeof(h));
    medo_slist_get(h, medo_val_as_int(a[1]), v, sizeof(v));
    return medo_val_string(ar, v, strlen(v));
}
static medo_value_t builtin_slist_set(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 3) return medo_val_int(0);
    char h[32], v[512];
    medo_val_to_string(a[0], h, sizeof(h));
    medo_val_to_string(a[2], v, sizeof(v));
    return medo_val_int(medo_slist_set(h, medo_val_as_int(a[1]), v) == 0 ? 1 : 0);
}
static medo_value_t builtin_slist_pop(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "", 0);
    char h[32], v[512] = "";
    medo_val_to_string(a[0], h, sizeof(h));
    medo_slist_pop(h, v, sizeof(v));
    return medo_val_string(ar, v, strlen(v));
}
static medo_value_t builtin_slist_len(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 1) return medo_val_int(0);
    char h[32]; medo_val_to_string(a[0], h, sizeof(h));
    return medo_val_int(medo_slist_len(h));
}
static medo_value_t builtin_slist_join(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "", 0);
    char h[32], sep[32] = ",", out[1024] = "";
    medo_val_to_string(a[0], h, sizeof(h));
    if (n >= 2) medo_val_to_string(a[1], sep, sizeof(sep));
    medo_slist_join(h, sep, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_slist_clear(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar; if (n < 1) return medo_val_int(0);
    char h[32]; medo_val_to_string(a[0], h, sizeof(h));
    return medo_val_int(medo_slist_clear(h) == 0 ? 1 : 0);
}
static medo_value_t builtin_class_new(medo_value_t *a, int n, medo_arena_t *ar) {
    char nm[64] = "Object", h[32];
    if (n >= 1) medo_val_to_string(a[0], nm, sizeof(nm));
    if (medo_class_new(nm, h, sizeof(h)) != 0) return medo_val_null();
    return medo_val_string(ar, h, strlen(h));
}
static medo_value_t builtin_obj_new(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_null();
    char ch[32], oh[32];
    medo_val_to_string(a[0], ch, sizeof(ch));
    if (medo_obj_new(ch, oh, sizeof(oh)) != 0) return medo_val_null();
    return medo_val_string(ar, oh, strlen(oh));
}
static medo_value_t builtin_obj_set(medo_value_t *a, int n, medo_arena_t *ar) {
    return builtin_dict_set(a, n, ar);
}
static medo_value_t builtin_obj_get(medo_value_t *a, int n, medo_arena_t *ar) {
    return builtin_dict_get(a, n, ar);
}
static medo_value_t builtin_obj_has(medo_value_t *a, int n, medo_arena_t *ar) {
    return builtin_dict_has(a, n, ar);
}
static medo_value_t builtin_obj_class(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "", 0);
    char h[32], nm[64] = "";
    medo_val_to_string(a[0], h, sizeof(h));
    medo_obj_class(h, nm, sizeof(nm));
    return medo_val_string(ar, nm, strlen(nm));
}
static medo_value_t builtin_json_encode(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "null", 4);
    char in[512], out[2048] = "";
    medo_val_to_string(a[0], in, sizeof(in));
    medo_json_encode(in, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_json_decode(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_null();
    char in[2048], out[512] = "";
    medo_val_to_string(a[0], in, sizeof(in));
    if (medo_json_decode(in, out, sizeof(out)) != 0) return medo_val_null();
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_json_get(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 2) return medo_val_string(ar, "", 0);
    char js[2048], path[256], out[512] = "";
    medo_val_to_string(a[0], js, sizeof(js));
    medo_val_to_string(a[1], path, sizeof(path));
    medo_json_get(js, path, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_url_encode(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "", 0);
    char in[512], out[1536] = "";
    medo_val_to_string(a[0], in, sizeof(in));
    medo_url_encode(in, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_http_get(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_string(ar, "", 0);
    char url[512], out[4096] = "";
    medo_val_to_string(a[0], url, sizeof(url));
    medo_http_get(url, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_http_post(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 2) return medo_val_string(ar, "", 0);
    char url[512], body[2048], ct[128] = "application/json", out[4096] = "";
    medo_val_to_string(a[0], url, sizeof(url));
    medo_val_to_string(a[1], body, sizeof(body));
    if (n >= 3) medo_val_to_string(a[2], ct, sizeof(ct));
    medo_http_post(url, body, ct, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_http_request(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 2) return medo_val_string(ar, "", 0);
    char m[16], url[512], body[2048] = "", ct[128] = "application/json", out[4096] = "";
    medo_val_to_string(a[0], m, sizeof(m));
    medo_val_to_string(a[1], url, sizeof(url));
    if (n >= 3) medo_val_to_string(a[2], body, sizeof(body));
    if (n >= 4) medo_val_to_string(a[3], ct, sizeof(ct));
    medo_http_request(m, url, body[0] ? body : NULL, ct, out, sizeof(out));
    return medo_val_string(ar, out, strlen(out));
}
static medo_value_t builtin_last_error(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)a; (void)n;
    const char *e = medo_err_get();
    return medo_val_string(ar, e, strlen(e));
}
static medo_value_t builtin_clear_error(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)a; (void)n; (void)ar;
    medo_err_clear();
    return medo_val_null();
}
static medo_value_t builtin_throw_err(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)ar;
    char msg[256] = "error";
    if (n >= 1) medo_val_to_string(a[0], msg, sizeof(msg));
    medo_err_set(msg);
    return medo_val_null();
}
static medo_value_t builtin_is_error(medo_value_t *a, int n, medo_arena_t *ar) {
    (void)a; (void)n; (void)ar;
    return medo_val_bool(medo_err_has() != 0);
}
static medo_value_t builtin_try_eval(medo_value_t *a, int n, medo_arena_t *ar) {
    if (n < 1) return medo_val_null();
    char code[1024];
    medo_val_to_string(a[0], code, sizeof(code));
    medo_err_clear();
    uint8_t *tmp_mem = (uint8_t *)malloc(64u * 1024u);
    if (!tmp_mem) { medo_err_set("out of memory in try_eval"); return medo_val_null(); }
    medo_arena_t sub_ar;
    medo_arena_init(&sub_ar, tmp_mem, 64u * 1024u);
    medo_token_stream_t tok;
    char err[160] = {0};
    if (!medo_lex(&sub_ar, code, &tok, err, sizeof(err))) {
        medo_err_set(err);
        free(tmp_mem);
        return medo_val_null();
    }
    medo_node_t *ast = medo_parse(&sub_ar, &tok, err, sizeof(err));
    if (!ast) {
        medo_err_set(err);
        free(tmp_mem);
        return medo_val_null();
    }
    medo_env_t *sub_env = NULL;
    medo_builtins_init(&sub_env, &sub_ar);
    medo_value_t res = medo_eval(ast, &sub_env, &sub_ar);
    char tmp_str[512];
    medo_value_t ret = res;
    if (res.type == MEDO_STRING) {
        medo_val_to_string(res, tmp_str, sizeof(tmp_str));
        ret = medo_val_string(ar, tmp_str, strlen(tmp_str));
    }
    free(tmp_mem);
    return ret;
}

typedef struct {
    const char *name;
    medo_value_t (*func)(medo_value_t*, int, medo_arena_t*);
} builtin_entry;

static const builtin_entry builtins[] = {
    {"tal3",           builtin_tal3},
    {"pin_mode",       builtin_pin_mode},
    {"pin_write",      builtin_pin_write},
    {"pin_read",       builtin_pin_read},
    {"pwm",            builtin_pwm},
    {"wait",           builtin_wait},
    {"millis",         builtin_millis},
    {"mem",            builtin_mem},
    {"uart_read",      builtin_uart_read},
    {"uart_write",     builtin_uart_write},
    {"abs",            builtin_abs},
    {"min",            builtin_min},
    {"max",            builtin_max},
    {"clamp",          builtin_clamp},
    {"map_range",      builtin_map_range},
    {"list_new",       builtin_list_new},
    {"list_push",      builtin_list_push},
    {"list_get",       builtin_list_get},
    {"list_set",       builtin_list_set},
    {"list_len",       builtin_list_len},
    {"list_sum",       builtin_list_sum},
    {"list_avg",       builtin_list_avg},
    {"list_dot",       builtin_list_dot},
    {"iir_filter",     builtin_iir_filter},
    {"pwm_ramp",       builtin_pwm_ramp},
    {"pid_step",       builtin_pid_step},
    {"fs_read",        builtin_fs_read},
    {"fs_write",       builtin_fs_write},
    {"py_eval",        builtin_py_eval},
    {"py_run",         builtin_py_run},
    {"py_use_venv",    builtin_py_use_venv},
    {"py_which",       builtin_py_which},
    {"py_pip_install", builtin_py_pip_install},
    {"py_call",        builtin_py_call},
    {"cpp_eval",       builtin_cpp_eval},
    {"cpp_run",        builtin_cpp_run},
    {"import",         builtin_import},
    {"import_file",    builtin_import},
    {"bridge_set",     builtin_bridge_set},
    {"bridge_get",     builtin_bridge_get},
    {"bridge_export",  builtin_bridge_export},
    {"bridge_call",    builtin_bridge_call},
    {"bridge_clear",   builtin_bridge_clear},
    {"os_exec",        builtin_os_exec},
    {"os_env",         builtin_os_env},
    {"os_cwd",         builtin_os_cwd},
    {"os_chdir",       builtin_os_chdir},
    {"os_exists",      builtin_os_exists},
    {"os_mkdir",       builtin_os_mkdir},
    {"os_remove",      builtin_os_remove},
    {"os_platform",    builtin_os_platform},
    {"str_trim",       builtin_str_trim},
    {"str_upper",      builtin_str_upper},
    {"str_lower",      builtin_str_lower},
    {"str_contains",   builtin_str_contains},
    {"dict_new",       builtin_dict_new},
    {"dict_set",       builtin_dict_set},
    {"dict_get",       builtin_dict_get},
    {"dict_has",       builtin_dict_has},
    {"dict_del",       builtin_dict_del},
    {"dict_keys",      builtin_dict_keys},
    {"dict_len",       builtin_dict_len},
    {"slist_new",      builtin_slist_new},
    {"slist_push",     builtin_slist_push},
    {"slist_get",      builtin_slist_get},
    {"slist_set",      builtin_slist_set},
    {"slist_pop",      builtin_slist_pop},
    {"slist_len",      builtin_slist_len},
    {"slist_join",     builtin_slist_join},
    {"slist_clear",    builtin_slist_clear},
    {"class_new",      builtin_class_new},
    {"obj_new",        builtin_obj_new},
    {"obj_set",        builtin_obj_set},
    {"obj_get",        builtin_obj_get},
    {"obj_has",        builtin_obj_has},
    {"obj_class",      builtin_obj_class},
    {"json_encode",    builtin_json_encode},
    {"json_decode",    builtin_json_decode},
    {"json_get",       builtin_json_get},
    {"url_encode",     builtin_url_encode},
    {"http_get",       builtin_http_get},
    {"http_post",      builtin_http_post},
    {"http_request",   builtin_http_request},
    {"try_eval",       builtin_try_eval},
    {"last_error",     builtin_last_error},
    {"clear_error",    builtin_clear_error},
    {"throw_err",      builtin_throw_err},
    {"is_error",       builtin_is_error},
    {NULL, NULL}
};

static medo_value_t make_builtin_func(medo_arena_t *a, const char *name, medo_value_t (*func)(medo_value_t*,int,medo_arena_t*)) {
    medo_func_t *fn = (medo_func_t *)medo_arena_alloc(a, sizeof(medo_func_t));
    if (!fn) return medo_val_null();
    fn->name = medo_arena_strdup(a, name, 0);
    fn->params = NULL;
    fn->param_count = 0;
    fn->body = NULL;
    fn->builtin_func = func;
    return medo_val_function(fn);
}

void medo_builtins_init(medo_env_t **env, medo_arena_t *arena) {
    for (int i = 0; builtins[i].name; i++) {
        medo_value_t v = make_builtin_func(arena, builtins[i].name, builtins[i].func);
        medo_env_t *new_e = (medo_env_t *)medo_arena_alloc(arena, sizeof(medo_env_t));
        if (!new_e) return;
        new_e->name = medo_arena_strdup(arena, builtins[i].name, 0);
        new_e->value = v;
        new_e->next = *env;
        new_e->parent = NULL;
        *env = new_e;
    }
}
