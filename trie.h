#ifndef TRIE_H
#define TRIE_H

#define TRIE_ALPHABET_SIZE 26

typedef struct TrieNode {
    struct TrieNode *children[TRIE_ALPHABET_SIZE];
    int has_value;
    double value;
} TrieNode;

TrieNode *trie_create(void);
void trie_free(TrieNode *root);
int trie_insert(TrieNode *root, const char *name, double value);
int trie_find(const TrieNode *root, const char *name, double *res);

#endif
