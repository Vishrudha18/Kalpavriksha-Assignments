#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TABLE_SIZE 2003

typedef struct Node {
    int key;
    char *data;
    struct Node *prev, *next;
} Node;

typedef struct Entry {
    int key;
    Node *node;
    struct Entry *next;
} Entry;

typedef struct {
    int capacity, size;
    Entry *table[TABLE_SIZE];
    Node *head, *tail;
} LRUCache;

static unsigned int hashKey(int key) {
    return (unsigned int)key % TABLE_SIZE;
}

static char *copyString(const char *s) {
    size_t len = strlen(s);
    char *p = malloc(len + 1);
    if (p) memcpy(p, s, len + 1);
    return p;
}

static Node *mapFind(LRUCache *c, int key) {
    Entry *e = c->table[hashKey(key)];
    while (e) {
        if (e->key == key) return e->node;
        e = e->next;
    }
    return NULL;
}

static int mapInsert(LRUCache *c, int key, Node *node) {
    unsigned int i = hashKey(key);
    Entry *e = malloc(sizeof(Entry));
    if (!e) return 0;
    e->key = key;
    e->node = node;
    e->next = c->table[i];
    c->table[i] = e;
    return 1;
}

static void mapErase(LRUCache *c, int key) {
    Entry **p = &c->table[hashKey(key)];
    while (*p) {
        if ((*p)->key == key) {
            Entry *temp = *p;
            *p = temp->next;
            free(temp);
            return;
        }
        p = &(*p)->next;
    }
}

static void removeNode(Node *n) {
    n->prev->next = n->next;
    n->next->prev = n->prev;
}

static void addFront(LRUCache *c, Node *n) {
    n->next = c->head->next;
    n->prev = c->head;
    c->head->next->prev = n;
    c->head->next = n;
}

static void moveFront(LRUCache *c, Node *n) {
    if (c->head->next != n) {
        removeNode(n);
        addFront(c, n);
    }
}

LRUCache *createCache(int capacity) {
    if (capacity < 1 || capacity > 1000) return NULL;

    LRUCache *c = calloc(1, sizeof(LRUCache));
    if (!c) return NULL;

    c->head = calloc(1, sizeof(Node));
    c->tail = calloc(1, sizeof(Node));

    if (!c->head || !c->tail) {
        free(c->head);
        free(c->tail);
        free(c);
        return NULL;
    }

    c->capacity = capacity;
    c->head->next = c->tail;
    c->tail->prev = c->head;
    return c;
}

const char *get(LRUCache *c, int key) {
    Node *n = mapFind(c, key);
    if (!n) return NULL;
    moveFront(c, n);
    return n->data;
}

void put(LRUCache *c, int key, const char *value) {
    Node *n = mapFind(c, key);
    char *data = copyString(value);
    if (!data) return;

    if (n) {
        free(n->data);
        n->data = data;
        moveFront(c, n);
        return;
    }

    n = malloc(sizeof(Node));
    if (!n) {
        free(data);
        return;
    }

    n->key = key;
    n->data = data;
    n->prev = n->next = NULL;

    if (!mapInsert(c, key, n)) {
        free(data);
        free(n);
        return;
    }

    addFront(c, n);
    c->size++;

    if (c->size > c->capacity) {
        Node *lru = c->tail->prev;
        removeNode(lru);
        mapErase(c, lru->key);
        free(lru->data);
        free(lru);
        c->size--;
    }
}

void destroyCache(LRUCache *c) {
    if (!c) return;

    Node *n = c->head;
    while (n) {
        Node *temp = n;
        n = n->next;
        free(temp->data);
        free(temp);
    }

    for (int i = 0; i < TABLE_SIZE; i++) {
        Entry *e = c->table[i];
        while (e) {
            Entry *temp = e;
            e = e->next;
            free(temp);
        }
    }
    free(c);
}

static int readToken(char **s) {
    size_t len = 0, cap = 32;
    int ch;
    char *p;

    *s = NULL;
    do {
        ch = getchar();
    } while (ch == ' ' || ch == '\n' || ch == '\t' ||
             ch == '\r' || ch == '\v' || ch == '\f');

    if (ch == EOF) return 0;

    p = malloc(cap);
    if (!p) return -1;

    while (ch != EOF && ch != ' ' && ch != '\n' &&
           ch != '\t' && ch != '\r' && ch != '\v' && ch != '\f') {
        if (len == cap - 1) {
            if (cap > (size_t)-1 / 2) {
                free(p);
                return -1;
            }
            cap *= 2;
            char *temp = realloc(p, cap);
            if (!temp) {
                free(p);
                return -1;
            }
            p = temp;
        }
        p[len++] = (char)ch;
        ch = getchar();
    }

    p[len] = '\0';
    *s = p;
    return 1;
}

int main(void) {
    LRUCache *cache = NULL;
    char *cmd = NULL;

    while (readToken(&cmd) == 1) {
        if (strcmp(cmd, "exit") == 0) {
            free(cmd);
            break;
        }

        if (strcmp(cmd, "createCache") == 0) {
            int cap;
            if (scanf("%d", &cap) != 1) {
                free(cmd);
                break;
            }
            LRUCache *temp = createCache(cap);
            if (temp) {
                destroyCache(cache);
                cache = temp;
            }
        }
        else if (strcmp(cmd, "put") == 0) {
            int key;
            char *value = NULL;

            if (scanf("%d", &key) != 1 ||
                readToken(&value) != 1) {
                free(value);
                free(cmd);
                break;
            }

            if (cache) put(cache, key, value);
            free(value);
        }
        else if (strcmp(cmd, "get") == 0) {
            int key;
            if (scanf("%d", &key) != 1) {
                free(cmd);
                break;
            }

            if (cache) {
                const char *res = get(cache, key);
                printf("%s\n", res ? res : "NULL");
            }
        }

        free(cmd);
        cmd = NULL;
    }

    free(cmd);
    destroyCache(cache);
    return 0;
}
