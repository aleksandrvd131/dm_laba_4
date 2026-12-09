#include "trie.h"
#include <stdlib.h>

// выделение памяти под узел и обнуление полей
TrieNode *trie_create(void) {
    return (TrieNode *)calloc(1, sizeof(TrieNode));
}

// рекурсивная очистка всех веток, затем самого узла
void trie_free(TrieNode *root) {
    if (!root) return;
    for (int i = 0; i < TRIE_ALPHABET_SIZE; i++) {
        trie_free(root->children[i]);
    }
    free(root);
}

// спуск по буквам a-z и запись значения в конечный узел
int trie_insert(TrieNode *root, const char *var_name, double value) {
    if (!root || !var_name || !var_name[0]) return -1;

    TrieNode *current = root;
    for (int i = 0; var_name[i]; i++) {
        // разрешены только строчные латинские буквы a-z
        if (var_name[i] < 'a' || var_name[i] > 'z') return -1;
        int index = var_name[i] - 'a';
        // создание недостающей ветки при первом обращении
        if (!current->children[index]) {
            current->children[index] = trie_create();
            if (!current->children[index]) return -1;
        }
        current = current->children[index];
    }

    // установка или перезапись значения в конечном узле
    current->has_value = 1;
    current->value = value;
    return 0;
}

// поиск переменной по буквам имени
int trie_find(const TrieNode *root, const char *var_name, double *out_value) {
    if (!root || !var_name || !var_name[0]) return 0;

    const TrieNode *current = root;
    for (int i = 0; var_name[i]; i++) {
        if (var_name[i] < 'a' || var_name[i] > 'z') return 0;
        current = current->children[var_name[i] - 'a'];
        if (!current) return 0;
    }

    // если has_value == 0, узел является лишь префиксом другой переменной
    if (!current->has_value) return 0;
    if (out_value) *out_value = current->value;
    return 1;
}
