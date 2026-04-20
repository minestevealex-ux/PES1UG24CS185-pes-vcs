#include "pes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <openssl/sha.h>

#define OBJECT_DIR ".pes/objects"

// convert ObjectID → hex
void hash_to_hex(const ObjectID *id, char *hex_out) {
    for (int i = 0; i < HASH_SIZE; i++) {
        sprintf(hex_out + (i * 2), "%02x", id->hash[i]);
    }
    hex_out[HASH_HEX_SIZE] = '\0';
}

// hex → ObjectID
int hex_to_hash(const char *hex, ObjectID *id_out) {
    for (int i = 0; i < HASH_SIZE; i++) {
        sscanf(hex + (i * 2), "%2hhx", &id_out->hash[i]);
    }
    return 0;
}

// build path
void object_path(const ObjectID *id, char *path_out, size_t path_size) {
    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(id, hex);
    snprintf(path_out, path_size, "%s/%.2s/%s", OBJECT_DIR, hex, hex + 2);
}

// compute SHA256
void compute_hash(const unsigned char *data, size_t len, ObjectID *out) {
    SHA256(data, len, out->hash);
}

// check existence
int object_exists(const ObjectID *id) {
    char path[512];
    object_path(id, path, sizeof(path));
    return access(path, F_OK) == 0;
}

// write object
int object_write(ObjectType type, const void *data, size_t len, ObjectID *id_out) {
    const char *type_str =
        (type == OBJ_BLOB) ? "blob" :
        (type == OBJ_TREE) ? "tree" : "commit";

    char header[64];
    int header_len = snprintf(header, sizeof(header), "%s %zu", type_str, len);

    size_t total = header_len + 1 + len;
    unsigned char *buf = malloc(total);

    memcpy(buf, header, header_len);
    buf[header_len] = '\0';
    memcpy(buf + header_len + 1, data, len);

    compute_hash(buf, total, id_out);

    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(id_out, hex);

    mkdir(".pes", 0755);
    mkdir(OBJECT_DIR, 0755);

    char dir[256];
    snprintf(dir, sizeof(dir), "%s/%.2s", OBJECT_DIR, hex);
    mkdir(dir, 0755);

    char path[512];
    snprintf(path, sizeof(path), "%s/%.2s/%s", OBJECT_DIR, hex, hex + 2);

    if (object_exists(id_out)) {
        free(buf);
        return 0;
    }

    FILE *f = fopen(path, "wb");
    if (!f) {
        free(buf);
        return -1;
    }

    fwrite(buf, 1, total, f);
    fclose(f);
    free(buf);
    return 0;
}

// read object + integrity check
int object_read(const ObjectID *id, ObjectType *type_out, void **data_out, size_t *len_out) {
    char path[512];
    object_path(id, path, sizeof(path));

    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);

    unsigned char *buf = malloc(size);
    fread(buf, 1, size, f);
    fclose(f);

    // verify hash
    ObjectID check;
    compute_hash(buf, size, &check);
    if (memcmp(&check, id, sizeof(ObjectID)) != 0) {
        free(buf);
        return -1;
    }

    char type_str[16];
    sscanf((char*)buf, "%s %zu", type_str, len_out);

    if (strcmp(type_str, "blob") == 0) *type_out = OBJ_BLOB;
    else if (strcmp(type_str, "tree") == 0) *type_out = OBJ_TREE;
    else *type_out = OBJ_COMMIT;

    char *null = memchr(buf, '\0', size);
    size_t header_len = (null - (char*)buf) + 1;

    *data_out = malloc(*len_out);
    memcpy(*data_out, buf + header_len, *len_out);

    free(buf);
    return 0;
}
//comm