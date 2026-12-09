#ifndef EXPR_H
#define EXPR_H

#include "trie.h"
#include <stdio.h>

#define CONST_PI 3.14159265358979323846
#define CONST_E 2.71828182845904523536
#define EXPR_EPS 1e-12
#define EXPR_VAR_MAX_LEN 64

// типы узлов дерева выражения
typedef enum {
    NODE_NUM,
    NODE_VAR,
    NODE_ADD,
    NODE_SUB,
    NODE_MUL,
    NODE_DIV,
    NODE_POW,
    NODE_SIN,
    NODE_COS,
    NODE_TG,
    NODE_CTG,
    NODE_LN,
    NODE_LOG
} ExprNodeType;

// коды ошибок
typedef enum {
    EXPR_OK = 0,
    EXPR_ERR_SYNTAX,
    EXPR_ERR_MEMORY,
    EXPR_ERR_NULL_ARG,
    EXPR_ERR_VAR_NOT_FOUND,
    EXPR_ERR_DIV_BY_ZERO,
    EXPR_ERR_DOMAIN,
    EXPR_ERR_OVERFLOW
} ExprError;

// узел бинарного дерева выражения
typedef struct ExprNode {
    ExprNodeType type;
    double number;
    char var_name[EXPR_VAR_MAX_LEN]; // shortcut имена до 63 символов, если че замена на malloc
    struct ExprNode *left;
    struct ExprNode *right;
} ExprNode;

// разбор строки и упрощение дерева
ExprError expr_build_tree(const char *input, ExprNode **out_root);
// упрощение (редукция) дерева
ExprNode *expr_simplify_tree(ExprNode *node);
// символьная производная по переменной var_name
ExprNode *expr_diff_tree(const ExprNode *root, const char *var_name);
// вычисление значения выражения по переменным из trie
ExprError expr_eval_tree(const ExprNode *root, const TrieNode *vars, double *out_result);

// глубокое копирование дерева
ExprNode *expr_copy_tree(const ExprNode *root);
// освобождение памяти дерева
void expr_free_tree(ExprNode *root);
// проверка структурного равенства двух деревьев (с учетом перестановки для + и *)
int expr_nodes_equal(const ExprNode *first, const ExprNode *second);
// печать дерева в консоль
void expr_print_tree(const ExprNode *root);
// текст ошибки по коду
const char *expr_error_message(ExprError error);

#endif
