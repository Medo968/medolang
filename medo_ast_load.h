#pragma once
#include "medo_types.h"
#include "medo_parser.h"

/**
 * Estimate the minimum arena bytes needed to load and run a compiled AST blob.
 * Returns 0 if the blob header is invalid.
 */
size_t medo_ast_estimate_arena(const uint8_t *blob, size_t blob_len);

/**
 * Deserialize a compiled binary AST blob (MAS2 compact or MAS1 legacy)
 * straight into a medo_node_t tree (zero-copy strings).
 */
medo_node_t *medo_ast_load(medo_arena_t *arena, const uint8_t *blob, size_t blob_len,
                            char *err_buf, size_t err_buf_len);
