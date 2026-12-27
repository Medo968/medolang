#pragma once
#include "esp_err.h"

esp_err_t medo_interpreter_exec_compiled(const uint8_t *blob, size_t blob_len,
                                         char *out_buf, size_t out_len);
esp_err_t medo_interpreter_init(void);
esp_err_t medo_interpreter_exec(const char *code, char *out_buf, size_t out_len);
void medo_interpreter_deinit(void);
