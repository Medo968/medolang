#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "medo_types.h"
#include "medo_lexer.h"

typedef enum {
    MEDO_NODE_PROGRAM,
    MEDO_NODE_BLOCK,
    MEDO_NODE_VAR_DECL,
    MEDO_NODE_MEMBER_ASSIGN,
    MEDO_NODE_FUNC_DECL,
    MEDO_NODE_USE_BLOCK,
    MEDO_NODE_ENUM_DECL,
    MEDO_NODE_IF,
    MEDO_NODE_FOR,
    MEDO_NODE_BREAK,
    MEDO_NODE_RETURN,
    MEDO_NODE_DO_CHAIN,
    MEDO_NODE_EXPR_STMT,
    MEDO_NODE_LITERAL_INT,
    MEDO_NODE_LITERAL_FLOAT,
    MEDO_NODE_LITERAL_STRING,
    MEDO_NODE_LITERAL_BOOL,
    MEDO_NODE_LITERAL_NULL,
    MEDO_NODE_IDENT,
    MEDO_NODE_MEMBER,
    MEDO_NODE_CALL,
    MEDO_NODE_BINOP,
    MEDO_NODE_UNOP,
} medo_node_kind_t;

typedef enum {
    MEDO_OP_ADD, MEDO_OP_SUB, MEDO_OP_MUL, MEDO_OP_DIV, MEDO_OP_POW,
    MEDO_OP_EQ, MEDO_OP_NEQ, MEDO_OP_LT, MEDO_OP_GT, MEDO_OP_LE, MEDO_OP_GE,
    MEDO_OP_AND, MEDO_OP_OR,
    MEDO_OP_NEG,
} medo_op_t;

typedef struct medo_node_list {
    struct medo_node *node;
    struct medo_node_list *next;
} medo_node_list_t;

typedef struct medo_if_branch {
    struct medo_node *cond;
    struct medo_node *block;
    struct medo_if_branch *next;
} medo_if_branch_t;

/* Compact node struct: 32-bit int/float, 16-bit line */
typedef struct medo_node {
    uint8_t           kind;
    uint8_t           op;
    bool              bool_val;
    uint8_t           param_count;
    uint16_t          line;
    int32_t           int_val;
    float             float_val;
    char             *str_val;
    char             *name;
    struct medo_node *a, *b, *c;
    medo_node_list_t *list;
    medo_if_branch_t *branches;
    char            **params;
} medo_node_t;

typedef struct {
    medo_token_stream_t *stream;
    int pos;
    medo_arena_t *arena;
    char err[128];
    bool has_error;
} medo_parser_t;

medo_node_t *medo_parse(medo_arena_t *arena, medo_token_stream_t *stream,
                        char *err_buf, size_t err_buf_len);
