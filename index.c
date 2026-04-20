#include "index.h"
#include "pes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

// needed because no object.h exists aaaa
int object_write(ObjectType type, const void *data, size_t len, ObjectID *id_out);

// ─── PROVIDED ─────────────────────────────────────────

// Find entry
IndexEntry* index_find(Index *index, const char *path) {
    for (int i = 0; i < index->count; i++) {
        if (strcmp(index->entries[i].path, path) == 0)
            return &index->entries[i];
    }
    return NULL;
}

// Remove entry
int index_remove(Index *index, const char *path) {
    for (int i = 0; i < index->count; i++) {
        if (strcmp(index->entries[i].path, path) == 0) {
            int rem = index->count - i - 1;
            if (rem > 0)
                memmove(&index->entries[i], &index->entries[i+1],
                        rem * sizeof(IndexEntry));
            index->count--;
            return index_save(index);
        }
    }
    fprintf(stderr, "error: '%s' not in index\n", path);
    return -1;
}

// Status (unchanged)
int index_status(const Index *index) {
    printf("Staged changes:\n");
    int staged = 0;

    for (int i = 0; i < index->count; i++) {
        printf("  staged:     %s\n", index->entries[i].path);
        staged++;
    }
    if (!staged) printf("  (nothing to show)\n\n");

    printf("Unstaged changes:\n");
    int unstaged = 0;

    for (int i = 0; i < index->count; i++) {
        struct stat st;
        if (stat(index->entries[i].path, &st) != 0) {
            printf("  deleted:    %s\n", index->entries[i].path);
            unstaged++;
        } else {
            if (st.st_mtime != (time_t)index->entries[i].mtime_sec ||
                st.st_size != (off_t)index->entries[i].size) {
                printf("  modified:   %s\n", index->entries[i].path);
                unstaged++;
            }
        }
    }
    if (!unstaged) printf("  (nothing to show)\n\n");

    printf("Untracked files:\n");
    int untracked = 0;

    DIR *dir = opendir(".");
    if (dir) {
        struct dirent *ent;
        while ((ent = readdir(dir))) {
            if (!strcmp(ent->d_name, ".") ||
                !strcmp(ent->d_name, "..") ||
                !strcmp(ent->d_name, ".pes") ||
                !strcmp(ent->d_name, "pes") ||
                strstr(ent->d_name, ".o"))
                continue;

            int tracked = 0;
            for (int i = 0; i < index->count; i++) {
                if (!strcmp(index->entries[i].path, ent->d_name)) {
                    tracked = 1;
                    break;
                }
            }

            if (!tracked) {
                struct stat st;
                if (stat(ent->d_name, &st) == 0 && S_ISREG(st.st_mode)) {
                    printf("  untracked:  %s\n", ent->d_name);
                    untracked++;
                }
            }
        }
        closedir(dir);
    }

    if (!untracked) printf("  (nothing to show)\n\n");

    return 0;
}

// ─── YOUR IMPLEMENTATION ─────────────────────────

// load index
int index_load(Index *index) {
    memset(index, 0, sizeof(Index));

    FILE *f = fopen(INDEX_FILE, "r");
    if (!f) return 0;

    while (!feof(f)) {
        if (index->count >= MAX_INDEX_ENTRIES) break;

        IndexEntry e;
        char hex[HASH_HEX_SIZE + 1];

        if (fscanf(f, "%o %64s %llu %u %s\n",
                   &e.mode, hex, &e.mtime_sec, &e.size, e.path) != 5)
            break;

        hex_to_hash(hex, &e.hash);
        index->entries[index->count++] = e;
    }

    fclose(f);
    return 0;
}

// save index
int index_save(const Index *index) {
    FILE *f = fopen(INDEX_FILE, "w");
    if (!f) return -1;

    for (int i = 0; i < index->count; i++) {
        char hex[HASH_HEX_SIZE + 1];
        hash_to_hex(&index->entries[i].hash, hex);

        fprintf(f, "%o %s %llu %u %s\n",
                index->entries[i].mode,
                hex,
                index->entries[i].mtime_sec,
                index->entries[i].size,
                index->entries[i].path);
    }

    fclose(f);
    return 0;
}

// add file
int index_add(Index *index, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);

    void *data = malloc(size ? size : 1);
    if (!data) return -1;

    if (fread(data, 1, size, f) != size) {
        fclose(f);
        free(data);
        return -1;
    }
    fclose(f);

    ObjectID id;
    object_write(OBJ_BLOB, data, size, &id);

    struct stat st;
    if (stat(path, &st) != 0) {
        free(data);
        return -1;
    }

    IndexEntry *e = index_find(index, path);

    if (!e) {
        if (index->count >= MAX_INDEX_ENTRIES) {
            free(data);
            return -1;
        }
        e = &index->entries[index->count++];
    }

    e->mode = st.st_mode;
    e->mtime_sec = st.st_mtime;
    e->size = st.st_size;
    e->hash = id;

    strncpy(e->path, path, sizeof(e->path) - 1);
    e->path[sizeof(e->path) - 1] = '\0';

    free(data);

    return index_save(index);
}