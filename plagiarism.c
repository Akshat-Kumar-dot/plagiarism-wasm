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

/* ================= DATA STRUCTURES ================= */

typedef struct ShingleNode {
    unsigned long hash;
    char text[MAX_SHINGLE];
    struct ShingleNode *next;
} ShingleNode;

typedef struct Document {
    ShingleNode *table[TABLE_SIZE];
    int shingle_count;
} Document;

/* ================= UTILITY ================= */

void clean_word(char *word) {
    char tmp[MAX_WORD];
    int j = 0;
    // Keep only alphabetic characters and lowercase them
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

/* ================= SHINGLE STORAGE ================= */

void add_shingle(Document *doc, unsigned long hash, const char *text) {
    // Safety check for maximum shingles to prevent infinite memory growth
    if (doc->shingle_count >= MAX_TOTAL_SHINGLES)
        return;

    unsigned idx = hash % TABLE_SIZE;
    ShingleNode *p = doc->table[idx];

    // Check for duplicates in this bucket
    while (p) {
        if (p->hash == hash && strcmp(p->text, text) == 0)
            return;
        p = p->next;
    }

    // Allocate node on heap
    ShingleNode *n = (ShingleNode *)malloc(sizeof(ShingleNode));
    if (!n) return; // Allocation failed (Out of Memory)

    n->hash = hash;
    strncpy(n->text, text, MAX_SHINGLE - 1);
    n->text[MAX_SHINGLE - 1] = '\0';

    n->next = doc->table[idx];
    doc->table[idx] = n;
    doc->shingle_count++;
}

/* ================= TEXT PROCESSING (STREAM BASED) ================= */

void process_text(const char *input, Document *doc) {
    char window[K][MAX_WORD];
    int w_count = 0; 
    
    char current_word[MAX_WORD];
    int cw_len = 0;

    const char *p = input;

    // Iterate through the input string character by character
    // This avoids "Line too long" errors completely.
    while (1) {
        char c = *p;
        // Split on whitespace or null terminator
        int is_split = isspace((unsigned char)c) || c == '\0';
        
        if (!is_split) {
            // Accumulate characters if buffer allows
            if (cw_len < MAX_WORD - 1) {
                current_word[cw_len++] = c;
            }
            // If word is longer than MAX_WORD, we just ignore extra chars
        } else {
            // End of a word found
            if (cw_len > 0) {
                current_word[cw_len] = '\0';
                clean_word(current_word);

                // Only process if word is not empty after cleaning
                if (current_word[0] != '\0') {
                    // Sliding Window Logic
                    if (w_count < K) {
                        strcpy(window[w_count++], current_word);
                    } else {
                        // Shift window left
                        for(int i=1; i<K; i++) strcpy(window[i-1], window[i]);
                        strcpy(window[K-1], current_word);
                    }

                    // If we have K words, create a shingle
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
                cw_len = 0; // Reset for next word
            }
        }
        
        if (c == '\0') break;
        p++;
    }
}

/* ================= JACCARD ================= */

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

        // Count intersection
        if (a && b)
            intersection += count_bucket_intersection(a, b);
    }

    int uni = countA + countB - intersection;
    return uni ? (double)intersection / uni : 0.0;
}

/* ================= CLEANUP ================= */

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
    free(doc); // Free the struct itself
}

/* ================= WASM ENTRY ================= */

EMSCRIPTEN_KEEPALIVE
double plagiarism_score(const char *textA, const char *textB) {
    // Allocate Documents on the HEAP, not the STACK.
    // This prevents "Stack Overflow" / "Out of Bounds" on the main stack.
    Document *A = (Document *)calloc(1, sizeof(Document));
    Document *B = (Document *)calloc(1, sizeof(Document));

    if (!A || !B) {
        // Emergency cleanup if allocation fails
        if(A) free(A);
        if(B) free(B);
        return -1.0; // Indicate error
    }

    process_text(textA, A);
    process_text(textB, B);

    double score = jaccard_similarity(A, B);

    free_document(A);
    free_document(B);

    return score * 100.0;
}