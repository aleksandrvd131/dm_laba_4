#ifndef TRIE_H
#define TRIE_H

#define TRIE_ALPHABET_SIZE 26

// узел префиксного дерева под 26 строчных латинских букв
typedef struct TrieNode {
    struct TrieNode *children[TRIE_ALPHABET_SIZE];
    int has_value; // 1 если здесь заканчивается переменная
    double value;
} TrieNode;

// создание пустого узла
TrieNode *trie_create(void);
// освобождение памяти всего дерева
void trie_free(TrieNode *root);
// вставка переменной (0 при успехе, -1 при ошибке)
int trie_insert(TrieNode *root, const char *var_name, double value);
// поиск переменной (1 если найдена, 0 если нет)
int trie_find(const TrieNode *root, const char *var_name, double *out_value);

#endif
