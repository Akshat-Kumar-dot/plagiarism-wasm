#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <emscripten/emscripten.h>

#define K 3
#define MAX_WORD 128
#define MAX_SHINGLE 512
#define TABLE_SIZE 10007
#define MAX_TOTAL_SHINGLES 100000 


typedef struct ShingleNode {
    unsigned long hash;
    char text[MAX_SHINGLE];
    struct ShingleNode *next;
} ShingleNode;

typedef struct Document {
    ShingleNode *table[TABLE_SIZE];
    int shingle_count;
} Document;


void clean_word(char *word) {
    char tmp[MAX_WORD];
    int j = 0;

    for (int i = 0; word[i] && j < MAX_WORD - 1; i++) {
        if (isalpha((unsigned char)word[i]))
            tmp[j++] = tolower(word[i]);
    }
    tmp[j] = '\0';
    strcpy(word, tmp);
}

unsigned long hash_string(const char *s) {
    unsigned long h = 0;
    while (*s)
        h = h * 31 + (unsigned char)(*s++);
    return h;
}


void add_shingle(Document *doc, unsigned long hash, const char *text) {
    if (doc->shingle_count >= MAX_TOTAL_SHINGLES)
        return;

    unsigned idx = hash % TABLE_SIZE;
    ShingleNode *p = doc->table[idx];

    while (p) {
        if (p->hash == hash && strcmp(p->text, text) == 0)
            return;
        p = p->next;
    }
    ShingleNode *n = (ShingleNode *)malloc(sizeof(ShingleNode));
    if (!n) return; 

    n->hash = hash;
    strncpy(n->text, text, MAX_SHINGLE - 1);
    n->text[MAX_SHINGLE - 1] = '\0';

    n->next = doc->table[idx];
    doc->table[idx] = n;
    doc->shingle_count++;
}


void process_text(const char *input, Document *doc) {
    char window[K][MAX_WORD];
    int w_count = 0; 
    
    char current_word[MAX_WORD];
    int cw_len = 0;

    const char *p = input;

    
    while (1) {
        char c = *p;
        int is_split = isspace((unsigned char)c) || c == '\0';
        
        if (!is_split) {
            if (cw_len < MAX_WORD - 1) {
                current_word[cw_len++] = c;
            }
 
        } else {
            if (cw_len > 0) {
                current_word[cw_len] = '\0';
                clean_word(current_word);

                if (current_word[0] != '\0') {
                    if (w_count < K) {
                        strcpy(window[w_count++], current_word);
                    } else {
                        for(int i=1; i<K; i++) strcpy(window[i-1], window[i]);
                        strcpy(window[K-1], current_word);
                    }

                    if (w_count == K) {
                        char shingle[MAX_SHINGLE] = "";
                        for(int i=0; i<K; i++) {
                            strncat(shingle, window[i], MAX_SHINGLE - strlen(shingle) - 1);
                            if (i < K-1) {
                                strncat(shingle, " ", MAX_SHINGLE - strlen(shingle) - 1);
                            }
                        }
                        unsigned long h = hash_string(shingle);
                        add_shingle(doc, h, shingle);
                    }
                }
                cw_len = 0; 
            }
        }
        
        if (c == '\0') break;
        p++;
    }
}

int count_bucket_intersection(ShingleNode *a, ShingleNode *b) {
    int count = 0;
    for (ShingleNode *p = a; p; p = p->next) {
        for (ShingleNode *q = b; q; q = q->next) {
            if (strcmp(p->text, q->text) == 0) {
                count++;
                break;
            }
        }
    }
    return count;
}

double jaccard_similarity(Document *A, Document *B) {
    int intersection = 0;
    int countA = 0, countB = 0;

    for (int i = 0; i < TABLE_SIZE; i++) {
        ShingleNode *a = A->table[i];
        ShingleNode *b = B->table[i];

        // Count total unique shingles
        for (ShingleNode *p = a; p; p = p->next) countA++;
        for (ShingleNode *q = b; q; q = q->next) countB++;

        if (a && b)
            intersection += count_bucket_intersection(a, b);
    }

    int uni = countA + countB - intersection;
    return uni ? (double)intersection / uni : 0.0;
}

void free_document(Document *doc) {
    if (!doc) return;
    for (int i = 0; i < TABLE_SIZE; i++) {
        ShingleNode *p = doc->table[i];
        while (p) {
            ShingleNode *tmp = p;
            p = p->next;
            free(tmp);
        }
    }
    free(doc); 
}



EMSCRIPTEN_KEEPALIVE
double plagiarism_score(const char *textA, const char *textB) {
    Document *A = (Document *)calloc(1, sizeof(Document));
    Document *B = (Document *)calloc(1, sizeof(Document));

    if (!A || !B) {
        if(A) free(A);
        if(B) free(B);
        return -1.0;
    }

    process_text(textA, A);
    process_text(textB, B);

    double score = jaccard_similarity(A, B);

    free_document(A);
    free_document(B);

    return score * 100.0;
}
