#pragma once
#include "medo_types.h"

/**
 * Medo DSL — Lexer
 * ==================
 * Notes on ambiguous parts of the spec, resolved here:
 *   - `/x` starts a line comment (runs to the next newline).
 *   - `/0` is the null literal.
 *   - `=` and `==` are both accepted as the equality operator — per the
 *     spec, "=" is only ever used inside math/boolean expressions, never
 *     as assignment (assignment is always the `is` keyword).
 *   - `wa` / `ow` are logical and / or, only recognized as whole words
 *     (so a variable named e.g. `waist` still lexes as one identifier).
 */

typedef enum {
    TOK_EOF = 0,
    TOK_IDENT, TOK_INT, TOK_FLOAT, TOK_STRING,
    TOK_TRUE, TOK_FALSE, TOK_NULL,

    /* keywords */
    TOK_USE, TOK_IS, TOK_TOOL, TOK_INPUT, TOK_OUT,
    TOK_IF, TOK_THEN, TOK_ELIF, TOK_ELSE,
    TOK_FOR, TOK_BREAK, TOK_RETURN,
    TOK_MAKE, TOK_ENUM, TOK_DO,
    TOK_WA, TOK_OW, TOK_LA, TOK_A7A,
    TOK_TAL3, TOK_WAIT, TOK_SYSCALL,   // <-- FIXED: added these tokens

    /* punctuation */
    TOK_LBRACE, TOK_RBRACE, TOK_LPAREN, TOK_RPAREN,
    TOK_LBRACKET, TOK_RBRACKET,
    TOK_COMMA, TOK_SEMI, TOK_COLON, TOK_DOT,

    /* operators */
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH, TOK_CARET,
    TOK_EQ, TOK_NEQ, TOK_LT, TOK_GT, TOK_LE, TOK_GE,

    TOK_ERROR,
} medo_tok_type_t;

typedef struct {
    medo_tok_type_t type;
    const char *text;   /* points into arena-copied source, not NUL-terminated to len */
    int   len;
    int64_t int_val;
    double  float_val;
    int   line;
} medo_token_t;

typedef struct {
    medo_token_t *tokens;
    int count;
} medo_token_stream_t;

/**
 * Tokenize `src` into a stream. All token storage (including copied
 * string literal contents) comes out of `arena`.
 * Returns false and fills err_buf on a lexical error.
 */
bool medo_lex(medo_arena_t *arena, const char *src, medo_token_stream_t *out,
              char *err_buf, size_t err_buf_len);