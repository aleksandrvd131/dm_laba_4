#include "trie.h"
#include <stdlib.h>

TrieNode *trie_create(void) {
    return calloc(1, sizeof(TrieNode));
}

void trie_free(TrieNode *root) {
    if (!root) return;
    for (int i = 0; i < TRIE_ALPHABET_SIZE; i++) {
        trie_free(root->children[i]);
    }
    free(root);
}

// добавляем или обновляем переменную в дереве
int trie_insert(TrieNode *root, const char *name, double value) {
    if (!root || !name || !name[0]) return -1;

    TrieNode *cur = root;
    for (int i = 0; name[i]; i++) {
        // по условию в имени только строчные латинские буквы
        if (name[i] < 'a' || name[i] > 'z') return -1;
        int idx = name[i] - 'a';
        if (!cur->children[idx]) {
            cur->children[idx] = trie_create();
            if (!cur->children[idx]) return -1;
        }
        cur = cur->children[idx];
    }

    cur->has_value = 1;
    cur->value = value;
    return 0;
}

// ищем переменную по буквам, вернет 1 если нашли
int trie_find(const TrieNode *root, const char *name, double *res) {
    if (!root || !name || !name[0]) return 0;

    const TrieNode *cur = root;
    for (int i = 0; name[i]; i++) {
        if (name[i] < 'a' || name[i] > 'z') return 0;
        cur = cur->children[name[i] - 'a'];
        if (!cur) return 0;
    }

    // узел может быть просто частью другого имени
    if (!cur->has_value) return 0;
    if (res) *res = cur->value;
    return 1;
}
