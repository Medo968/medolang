#pragma once
/**
 * Medo DSL — Compiled AST wire format (v2 compact + v1 legacy support)
 * =====================================================================
 * MAS2 (v2, 36-byte node record, i32/f32) — 38% smaller than MAS1.
 * MAS1 (v1, 58-byte node record, i64/f64) — kept for backward compatibility.
 *
 * Header (27 bytes, identical for MAS1 & MAS2):
 *   0..3   magic ("MAS2" or "MAS1")
 *   4      version (2 or 1)
 *   5..6   node_count   (u16)
 *   7..10  list_count   (u32)
 *   11..14 branch_count (u32)
 *   15..18 param_count  (u32)
 *   19..22 string_bytes (u32)
 *   23..26 root_index   (i32)
 *
 * MAS2 Node record (36 bytes):
 *   0      kind         (u8)
 *   1      op           (u8)
 *   2      bool_val     (u8)
 *   3      param_count  (u8)
 *   4..5   line         (u16)
 *   6..7   list_count   (u16)
 *   8..11  int_val/float_val (4 bytes — i32 or f32)
 *   12..15 str_val_off  (i32, -1 = none)
 *   16..19 name_off     (i32, -1 = none)
 *   20..21 a            (i16, -1 = none)
 *   22..23 b            (i16, -1 = none)
 *   24..25 c            (i16, -1 = none)
 *   26..27 branch_count (u16)
 *   28..31 list_off     (i32, -1 = empty)
 *   32..33 branch_off   (i16, -1 = empty)
 *   34..35 param_off    (i16, -1 = empty)
 */

#define MEDO_WIRE_MAGIC_V1      "MAS1"
#define MEDO_WIRE_VERSION_V1    1
#define MEDO_WIRE_NODE_SIZE_V1  58

#define MEDO_WIRE_MAGIC_V2      "MAS2"
#define MEDO_WIRE_VERSION_V2    2
#define MEDO_WIRE_NODE_SIZE_V2  36

#define MEDO_WIRE_HEADER_SIZE   27
