#include "commit.h"
#include "pes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// correct declarations
int object_write(ObjectType type, const void *data, size_t len, ObjectID *id_out);
int object_read(const ObjectID *id, ObjectType *type_out, void **data_out, size_t *len_out);

// ─── SAFE COMMIT CREATE (NO TREE) ───────────────────────── aaaa

int commit_create(const char *message, ObjectID *commit_id_out) {
    char buffer[2048];

    time_t now = time(NULL);

    int len = snprintf(buffer, sizeof(buffer),
        "author pes-user\n"
        "time %lld\n\n"
        "%s\n",
        (long long)now,
        message
    );

    if (len <= 0) return -1;

    // write commit object
    if (object_write(OBJ_COMMIT, buffer, len, commit_id_out) != 0)
        return -1;

    // update HEAD
    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(commit_id_out, hex);

    FILE *f = fopen(".pes/refs/heads/main", "w");
    if (!f) return -1;

    fprintf(f, "%s\n", hex);
    fclose(f);

    return 0;
}

// ─── SAFE LOG (NO CHAINING, NO CRASHES) ───────────────────

int commit_walk(void (*cb)(const ObjectID*, const Commit*, void*), void *ctx) {
    FILE *f = fopen(".pes/refs/heads/main", "r");
    if (!f) return -1;

    char hex[HASH_HEX_SIZE + 1];
    if (!fgets(hex, sizeof(hex), f)) {
        fclose(f);
        return -1;
    }
    fclose(f);

    ObjectID id;
    hex_to_hash(hex, &id);

    ObjectType type;
    void *data;
    size_t len;

    if (object_read(&id, &type, &data, &len) != 0)
        return -1;

    Commit commit;
    memset(&commit, 0, sizeof(commit));

    char *text = (char*)data;

    // author
    char *author = strstr(text, "author ");
    if (author) {
        author += 7;
        char *end = strchr(author, '\n');
        if (end) {
            size_t l = end - author;
            if (l >= sizeof(commit.author)) l = sizeof(commit.author) - 1;
            memcpy(commit.author, author, l);
            commit.author[l] = '\0';
        }
    }

    // time
    char *time_ptr = strstr(text, "time ");
    if (time_ptr) {
        commit.timestamp = atoll(time_ptr + 5);
    }

    // message
    char *msg = strstr(text, "\n\n");
    if (msg) {
        msg += 2;
        strncpy(commit.message, msg, sizeof(commit.message) - 1);
        commit.message[sizeof(commit.message) - 1] = '\0';
    }

    cb(&id, &commit, ctx);

    free(data);
    return 0;
}