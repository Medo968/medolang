#include "medo_parser.h"
#include <string.h>
#include <stdio.h>

/* ── Token stream cursor helpers ──────────────────────────── */

static medo_token_t *cur(medo_parser_t *p)  { return &p->stream->tokens[p->pos]; }
static medo_token_t *peekn(medo_parser_t *p, int n) {
    int idx = p->pos + n;
    if (idx >= p->stream->count) idx = p->stream->count - 1;
    return &p->stream->tokens[idx];
}
static bool check(medo_parser_t *p, medo_tok_type_t t) { return cur(p)->type == t; }
static medo_token_t *advance_tok(medo_parser_t *p) {
    medo_token_t *t = cur(p);
    if (p->stream->tokens[p->pos].type != TOK_EOF) p->pos++;
    return t;
}
static void err(medo_parser_t *p, const char *msg) {
    if (p->has_error) return;
    snprintf(p->err, sizeof(p->err), "line %d: %s", cur(p)->line, msg);
    p->has_error = true;
}
static bool expect(medo_parser_t *p, medo_tok_type_t t, const char *what) {
    if (check(p, t)) { advance_tok(p); return true; }
    err(p, what);
    return false;
}
static medo_node_t *new_node(medo_parser_t *p, medo_node_kind_t kind) {
    medo_node_t *n = (medo_node_t *)medo_arena_alloc(p->arena, sizeof(medo_node_t));
    if (!n) { err(p, "out of memory building AST"); return NULL; }
    n->kind = kind;
    n->line = cur(p)->line;
    return n;
}
static char *dup_tok_text(medo_parser_t *p, medo_token_t *t) {
    return medo_arena_strdup(p->arena, t->text, t->len);
}

/* forward decls */
static medo_node_t *parse_statement(medo_parser_t *p);
static medo_node_t *parse_block(medo_parser_t *p);
static medo_node_t *parse_expr(medo_parser_t *p);

/* ═══════════════════════════════════════════════════════════
   EXPRESSIONS (precedence climbing)
   ═══════════════════════════════════════════════════════════ */

static medo_node_t *parse_call_args(medo_parser_t *p, medo_node_t *callee) {
    medo_node_t *n = new_node(p, MEDO_NODE_CALL);
    n->a = callee;
    n->list = NULL;
    advance_tok(p); /* ( */
    medo_node_list_t *tail = NULL;
    if (!check(p, TOK_RPAREN)) {
        for (;;) {
            medo_node_t *arg = parse_expr(p);
            medo_node_list_t *node = (medo_node_list_t *)medo_arena_alloc(p->arena, sizeof(medo_node_list_t));
            node->node = arg; node->next = NULL;
            if (!n->list) n->list = node; else tail->next = node;
            tail = node;
            if (check(p, TOK_COMMA)) { advance_tok(p); continue; }
            break;
        }
    }
    expect(p, TOK_RPAREN, "expected ')' after call arguments");
    return n;
}

static medo_node_t *parse_primary(medo_parser_t *p) {
    medo_token_t *t = cur(p);
    switch (t->type) {
        case TOK_INT: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_INT);
            n->int_val = t->int_val; advance_tok(p); return n;
        }
        case TOK_FLOAT: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_FLOAT);
            n->float_val = t->float_val; advance_tok(p); return n;
        }
        case TOK_STRING: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_STRING);
            n->str_val = dup_tok_text(p, t); advance_tok(p); return n;
        }
        case TOK_TRUE: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_BOOL);
            n->bool_val = true; advance_tok(p); return n;
        }
        case TOK_FALSE: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_BOOL);
            n->bool_val = false; advance_tok(p); return n;
        }
        case TOK_NULL: {
            medo_node_t *n = new_node(p, MEDO_NODE_LITERAL_NULL);
            advance_tok(p); return n;
        }
        case TOK_IDENT: {
            medo_node_t *n = new_node(p, MEDO_NODE_IDENT);
            n->name = dup_tok_text(p, t); advance_tok(p); return n;
        }
        case TOK_LPAREN: {
            advance_tok(p);
            medo_node_t *inner = parse_expr(p);
            expect(p, TOK_RPAREN, "expected ')'");
            return inner;
        }
        default:
            err(p, "expected an expression");
            advance_tok(p);
            return new_node(p, MEDO_NODE_LITERAL_NULL);
    }
}

static medo_node_t *parse_postfix(medo_parser_t *p) {
    medo_node_t *n = parse_primary(p);
    for (;;) {
        if (check(p, TOK_DOT)) {
            advance_tok(p);
            if (!check(p, TOK_IDENT)) { err(p, "expected field name after '.'"); break; }
            medo_node_t *m = new_node(p, MEDO_NODE_MEMBER);
            m->a = n;
            m->name = dup_tok_text(p, cur(p));
            advance_tok(p);
            n = m;
        } else if (check(p, TOK_LPAREN)) {
            n = parse_call_args(p, n);
        } else {
            break;
        }
    }
    return n;
}

static medo_node_t *parse_unary(medo_parser_t *p) {
    if (check(p, TOK_MINUS)) {
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_UNOP);
        n->op = MEDO_OP_NEG;
        n->a = parse_unary(p);
        return n;
    }
    return parse_postfix(p);
}

static medo_node_t *parse_power(medo_parser_t *p) {
    medo_node_t *base = parse_unary(p);
    if (check(p, TOK_CARET)) {
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = MEDO_OP_POW;
        n->a = base;
        n->b = parse_power(p);
        return n;
    }
    return base;
}

static medo_node_t *parse_term(medo_parser_t *p) {
    medo_node_t *left = parse_power(p);
    while (check(p, TOK_STAR) || check(p, TOK_SLASH)) {
        medo_op_t op = check(p, TOK_STAR) ? MEDO_OP_MUL : MEDO_OP_DIV;
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = op; n->a = left; n->b = parse_power(p);
        left = n;
    }
    return left;
}

static medo_node_t *parse_additive(medo_parser_t *p) {
    medo_node_t *left = parse_term(p);
    while (check(p, TOK_PLUS) || check(p, TOK_MINUS)) {
        medo_op_t op = check(p, TOK_PLUS) ? MEDO_OP_ADD : MEDO_OP_SUB;
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = op; n->a = left; n->b = parse_term(p);
        left = n;
    }
    return left;
}

static medo_op_t cmp_op(medo_tok_type_t t) {
    switch (t) {
        case TOK_LT: return MEDO_OP_LT;
        case TOK_GT: return MEDO_OP_GT;
        case TOK_LE: return MEDO_OP_LE;
        case TOK_GE: return MEDO_OP_GE;
        default: return MEDO_OP_LT;
    }
}

static medo_node_t *parse_comparison(medo_parser_t *p) {
    medo_node_t *left = parse_additive(p);
    while (check(p, TOK_LT) || check(p, TOK_GT) || check(p, TOK_LE) || check(p, TOK_GE)) {
        medo_op_t op = cmp_op(cur(p)->type);
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = op; n->a = left; n->b = parse_additive(p);
        left = n;
    }
    return left;
}

static medo_node_t *parse_equality(medo_parser_t *p) {
    medo_node_t *left = parse_comparison(p);
    while (check(p, TOK_EQ) || check(p, TOK_NEQ)) {
        medo_op_t op = check(p, TOK_EQ) ? MEDO_OP_EQ : MEDO_OP_NEQ;
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = op; n->a = left; n->b = parse_comparison(p);
        left = n;
    }
    return left;
}

static medo_node_t *parse_and(medo_parser_t *p) {
    medo_node_t *left = parse_equality(p);
    while (check(p, TOK_WA)) {
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = MEDO_OP_AND; n->a = left; n->b = parse_equality(p);
        left = n;
    }
    return left;
}

static medo_node_t *parse_or(medo_parser_t *p) {
    medo_node_t *left = parse_and(p);
    while (check(p, TOK_OW)) {
        advance_tok(p);
        medo_node_t *n = new_node(p, MEDO_NODE_BINOP);
        n->op = MEDO_OP_OR; n->a = left; n->b = parse_and(p);
        left = n;
    }
    return left;
}

static medo_node_t *parse_expr(medo_parser_t *p) {
    return parse_or(p);
}

/* ═══════════════════════════════════════════════════════════
   STATEMENTS
   ═══════════════════════════════════════════════════════════ */

static medo_node_t *parse_block(medo_parser_t *p) {
    medo_node_t *n = new_node(p, MEDO_NODE_BLOCK);
    if (!expect(p, TOK_LBRACE, "expected '{'")) return n;
    medo_node_list_t *tail = NULL;
    while (!check(p, TOK_RBRACE) && !check(p, TOK_EOF) && !p->has_error) {
        medo_node_t *stmt = parse_statement(p);
        medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(p->arena, sizeof(medo_node_list_t));
        item->node = stmt; item->next = NULL;
        if (!n->list) n->list = item; else tail->next = item;
        tail = item;
    }
    expect(p, TOK_RBRACE, "expected '}'");
    return n;
}

static medo_node_t *parse_func_decl(medo_parser_t *p) {
    advance_tok(p);
    medo_node_t *n = new_node(p, MEDO_NODE_FUNC_DECL);
    if (!check(p, TOK_IDENT)) { err(p, "expected function name"); return n; }
    n->name = dup_tok_text(p, cur(p));
    advance_tok(p);
    expect(p, TOK_INPUT, "expected 'input'");
    expect(p, TOK_IS, "expected 'is' after 'input'");
    expect(p, TOK_LBRACKET, "expected '[' for parameters");

    char *params[16]; int pc = 0;
    if (!check(p, TOK_RBRACKET)) {
        for (;;) {
            if (!check(p, TOK_IDENT)) { err(p, "expected parameter name"); break; }
            if (pc < 16) params[pc++] = dup_tok_text(p, cur(p));
            advance_tok(p);
            if (check(p, TOK_COMMA)) { advance_tok(p); continue; }
            break;
        }
    }
    expect(p, TOK_RBRACKET, "expected ']' after parameters");
    n->param_count = pc;
    n->params = (char **)medo_arena_alloc(p->arena, sizeof(char *) * (pc > 0 ? pc : 1));
    for (int i = 0; i < pc; i++) n->params[i] = params[i];
    n->a = parse_block(p);
    return n;
}

static medo_node_t *parse_use_block(medo_parser_t *p) {
    advance_tok(p);
    medo_node_t *n = new_node(p, MEDO_NODE_USE_BLOCK);
    if (!check(p, TOK_IDENT)) { err(p, "expected library name after 'use'"); return n; }
    n->name = dup_tok_text(p, cur(p));
    advance_tok(p);

    if (check(p, TOK_LBRACE)) {
        advance_tok(p);
        medo_node_list_t *tail = NULL;
        while (!check(p, TOK_RBRACE) && !check(p, TOK_EOF) && !p->has_error) {
            medo_node_t *field = new_node(p, MEDO_NODE_VAR_DECL);
            if (!check(p, TOK_IDENT)) { err(p, "expected field name"); break; }
            field->name = dup_tok_text(p, cur(p));
            advance_tok(p);
            expect(p, TOK_IS, "expected 'is'");
            field->a = parse_expr(p);
            expect(p, TOK_SEMI, "expected ';'");
            medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(p->arena, sizeof(medo_node_list_t));
            item->node = field; item->next = NULL;
            if (!n->list) n->list = item; else tail->next = item;
            tail = item;
        }
        expect(p, TOK_RBRACE, "expected '}'");
    } else {
        if (check(p, TOK_SEMI)) advance_tok(p);
    }
    return n;
}

static medo_node_t *parse_enum_decl(medo_parser_t *p) {
    advance_tok(p);
    expect(p, TOK_ENUM, "expected 'Enum' after 'make'");
    medo_node_t *n = new_node(p, MEDO_NODE_ENUM_DECL);
    if (!check(p, TOK_IDENT)) { err(p, "expected enum name"); return n; }
    n->name = dup_tok_text(p, cur(p));
    advance_tok(p);
    expect(p, TOK_LBRACE, "expected '{'");
    medo_node_list_t *tail = NULL;
    while (!check(p, TOK_RBRACE) && !check(p, TOK_EOF) && !p->has_error) {
        medo_node_t *variant = new_node(p, MEDO_NODE_IDENT);
        if (check(p, TOK_IDENT) || check(p, TOK_INT)) {
            variant->name = dup_tok_text(p, cur(p));
            advance_tok(p);
        } else {
            err(p, "expected variant name");
            break;
        }
        medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(p->arena, sizeof(medo_node_list_t));
        item->node = variant; item->next = NULL;
        if (!n->list) n->list = item; else tail->next = item;
        tail = item;
        if (check(p, TOK_COMMA)) { advance_tok(p); continue; }
        break;
    }
    expect(p, TOK_RBRACE, "expected '}'");
    return n;
}

static medo_node_t *parse_if(medo_parser_t *p) {
    medo_node_t *n = new_node(p, MEDO_NODE_IF);
    medo_if_branch_t *tail = NULL;
    advance_tok(p);
    medo_if_branch_t *br = (medo_if_branch_t *)medo_arena_alloc(p->arena, sizeof(medo_if_branch_t));
    br->cond = parse_expr(p);
    expect(p, TOK_THEN, "expected 'then'");
    br->block = parse_block(p);
    br->next = NULL;
    n->branches = br; tail = br;

    while (check(p, TOK_ELIF)) {
        advance_tok(p);
        medo_if_branch_t *eb = (medo_if_branch_t *)medo_arena_alloc(p->arena, sizeof(medo_if_branch_t));
        eb->cond = parse_expr(p);
        expect(p, TOK_THEN, "expected 'then' after elif");
        eb->block = parse_block(p);
        eb->next = NULL;
        tail->next = eb; tail = eb;
    }

    if (check(p, TOK_ELSE)) {
        advance_tok(p);
        medo_if_branch_t *eb = (medo_if_branch_t *)medo_arena_alloc(p->arena, sizeof(medo_if_branch_t));
        eb->cond = NULL;
        eb->block = parse_block(p);
        eb->next = NULL;
        tail->next = eb;
    }
    return n;
}

static medo_node_t *parse_for(medo_parser_t *p) {
    advance_tok(p);
    medo_node_t *n = new_node(p, MEDO_NODE_FOR);
    n->a = parse_expr(p);
    n->b = parse_block(p);
    return n;
}

static medo_node_t *parse_do_chain(medo_parser_t *p) {
    medo_node_t *n = new_node(p, MEDO_NODE_DO_CHAIN);
    medo_node_list_t *tail = NULL;
    for (;;) {
        expect(p, TOK_DO, "expected 'do'");
        medo_node_t *e = parse_expr(p);
        medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(p->arena, sizeof(medo_node_list_t));
        item->node = e; item->next = NULL;
        if (!n->list) n->list = item; else tail->next = item;
        tail = item;
        if (check(p, TOK_COLON) && peekn(p, 1)->type == TOK_DO) {
            advance_tok(p);
            continue;
        }
        break;
    }
    if (check(p, TOK_COLON) && peekn(p, 1)->type == TOK_ELSE) {
        advance_tok(p); advance_tok(p);
        n->c = parse_block(p);
    }
    if (check(p, TOK_SEMI)) advance_tok(p);
    return n;
}

static medo_node_t *parse_statement(medo_parser_t *p) {
    if (p->has_error) return new_node(p, MEDO_NODE_BREAK);

    switch (cur(p)->type) {
        case TOK_TOOL: return parse_func_decl(p);
        case TOK_USE:        return parse_use_block(p);
        case TOK_MAKE:       return parse_enum_decl(p);
        case TOK_IF:         return parse_if(p);
        case TOK_FOR:        return parse_for(p);
        case TOK_DO:         return parse_do_chain(p);
        case TOK_OUT:
            advance_tok(p);
            return parse_block(p);
        case TOK_BREAK: {
            medo_node_t *n = new_node(p, MEDO_NODE_BREAK);
            advance_tok(p);
            if (check(p, TOK_SEMI)) advance_tok(p);
            return n;
        }
        case TOK_RETURN: {
            medo_node_t *n = new_node(p, MEDO_NODE_RETURN);
            advance_tok(p);
            if (!check(p, TOK_SEMI) && !check(p, TOK_RBRACE) && !check(p, TOK_EOF)) n->a = parse_expr(p);
            if (check(p, TOK_SEMI)) advance_tok(p);
            return n;
        }
        case TOK_LBRACE:
            return parse_block(p);
        default:
            break;
    }

    medo_node_t *expr = parse_expr(p);
    if (check(p, TOK_IS)) {
        advance_tok(p);
        medo_node_t *value = parse_expr(p);
        if (check(p, TOK_SEMI)) advance_tok(p);

        if (expr->kind == MEDO_NODE_IDENT) {
            medo_node_t *n = new_node(p, MEDO_NODE_VAR_DECL);
            n->name = expr->name;
            n->a = value;
            return n;
        } else if (expr->kind == MEDO_NODE_MEMBER) {
            medo_node_t *n = new_node(p, MEDO_NODE_MEMBER_ASSIGN);
            n->a = expr->a;
            n->name = expr->name;
            n->b = value;
            return n;
        }
        err(p, "left-hand side of 'is' must be a name or object.field");
        return expr;
    }

    if (check(p, TOK_SEMI)) advance_tok(p);
    medo_node_t *n = new_node(p, MEDO_NODE_EXPR_STMT);
    n->a = expr;
    return n;
}

medo_node_t *medo_parse(medo_arena_t *arena, medo_token_stream_t *stream,
                         char *err_buf, size_t err_buf_len) {
    medo_parser_t p = {0};
    p.stream = stream;
    p.pos = 0;
    p.arena = arena;

    medo_node_t *prog = new_node(&p, MEDO_NODE_PROGRAM);
    medo_node_list_t *tail = NULL;
    while (!check(&p, TOK_EOF) && !p.has_error) {
        medo_node_t *stmt = parse_statement(&p);
        medo_node_list_t *item = (medo_node_list_t *)medo_arena_alloc(arena, sizeof(medo_node_list_t));
        item->node = stmt; item->next = NULL;
        if (!prog->list) prog->list = item; else tail->next = item;
        tail = item;
    }

    if (p.has_error) {
        snprintf(err_buf, err_buf_len, "%s", p.err);
        return NULL;
    }
    return prog;
}