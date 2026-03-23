/**
 * hashmap.h
 *
 * A minimal hashmap implementation in C.
 * Implemented as an unordered open-address hashmap.
 *
 * NOTE:
 * Hash functions accept a pointer to a specified context.
 * This is due to the default hash function requiring a
 * size argument for the key.
 */

#ifndef HASHMAP_DECLARATION
#define HASHMAP_DECLARATION

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef size_t (*hash_func_t)(const void *, const void *);
typedef void (*hash_vdestructor_t)(void *);
typedef void (*hash_kdestructor_t)(void *);
typedef int (*hash_kcomp_t)(const void *, const void *, size_t);
typedef void (*hash_kcpy_t)(const void *, const void *, size_t);
typedef void (*hash_vcpy_t)(const void *, const void *, size_t);

/**
 * Type-generic hashmap.
 *
 * Passing NULL to hashf, vdt, kdt, kcmp, kcpy, vcpy results in the following functions
 * being used by default, respectively:
 *
 * hmap_hash_default, NULL, NULL, memcmp, memcpy, memcpy.
 *
 * Note that this setup only works for fundamental types. It will
 * not work for strings or structs for the most part. If any data
 * passed to the map requires a destructor, you must pass your own
 * destructor function or stdlib's free function. Passing NULL is interpreted
 * as the data not requiring special handling.
 */
typedef struct {
    size_t size;
    size_t tombstoned;
    size_t capacity;
    size_t key_size;
    size_t val_size;
    size_t node_size;
    hash_func_t hashf;
    hash_vdestructor_t vdt;
    hash_kdestructor_t kdt;
    hash_kcomp_t kcmp;
    hash_kcpy_t kcpy;
    hash_vcpy_t vcpy;
    uint8_t *data;
    bool key_first;
} hashmap_t;

typedef enum { HM_SUCCESS, HM_ERR, HM_EOVERFLOW, HM_EALLOC, HM_SZ_TOO_SMALL } hashmap_errno;

size_t hmap_hash_strdefault(const void *ctx, const char *str);
size_t hmap_hash_default(const void *ctx, const void *data);

hashmap_errno hmap_create(size_t ksz, size_t vsz, hash_func_t hashf, hash_kdestructor_t kdt,
                          hash_vdestructor_t vdt, hash_kcomp_t kcmp, hash_kcpy_t kcpy,
                          hash_vcpy_t vcpy, size_t capacity, hashmap_t *out);

void hmap_destroy(hashmap_t *hmap);
void *hmap_find(hashmap_t *hmap, const void *key);
hashmap_errno hmap_insert(hashmap_t *hmap, const void *key, const void *val);
void hmap_erase(hashmap_t *hmap, const void *key);

hashmap_errno hmap_reserve(hashmap_t *hmap, size_t n);
size_t hmap_size(hashmap_t *hmap);
size_t hmap_capacity(hashmap_t *hmap);
size_t hmap_ksize(hashmap_t *hmap);
size_t hmap_vsize(hashmap_t *hmap);
hash_func_t hmap_hashf(hashmap_t *hmap);
hash_kcomp_t hmap_kcmp(hashmap_t *hmap);
hash_kdestructor_t hmap_kdt(hashmap_t *hmap);
hash_vdestructor_t hmap_vdt(hashmap_t *hmap);
hash_kcpy_t hmap_kcpy(hashmap_t *hmap);
hash_vcpy_t hmap_vcpy(hashmap_t *hmap);

#endif

#ifdef HASHMAP_IMPLEMENTATION

#define _HM_REQUIRE(condition, action) \
    do {                               \
        if (!(condition)) {            \
            action;                    \
        }                              \
    } while (0)
#define _HM_SUCCEEDED(value) ((value) == HM_SUCCESS)

#define _HM_GET_VAL(hmap, i) \
    ((hmap)->data + (((hmap)->node_size * i) + ((hmap)->key_first ? (hmap)->key_size : 0)))

#define _HM_GET_KEY(hmap, i) \
    ((hmap)->data + (((hmap)->node_size * i) + ((hmap)->key_first ? 0 : (hmap)->val_size)))
#define _HM_GET_STATE(hmap, i) \
    ((hmap)->data + ((hmap)->node_size * i + (hmap)->key_size + (hmap)->val_size))

#define _HM_MAX(a, b) ((a) > (b) ? (a) : (b))
#define _HM_MIN(a, b) ((a) < (b) ? (a) : (b))

#define _HM_EMPTY 0
#define _HM_OCCUPIED 1
#define _HM_TOMBSTONED 2

size_t hmap_hash_strdefault(const void *ctx, const char *str)
{
    // FNV-1a offset basis for 64-bits.
    size_t hash = 0xCBF29CE484222325;
    while (*str++) {
        hash ^= *str;
        hash *= 0x00000100000001B3;  // FNV-1a prime.
    }
    return hash;
}

size_t hmap_hash_default(const void *ctx, const void *data)
{
    size_t hash = 0xCBF29CE484222325;
    const size_t nbytes = *(size_t *)ctx;
    const uint8_t *bytedata = data;

    if (nbytes <= 8) {
        hash = 0;
        memcpy(&hash, data, nbytes);
        hash ^= hash >> 33;
        hash *= 0xFF51AFD7ED558CCD;
        hash ^= hash >> 33;
        hash *= 0xC4CEB9FE1A85EC53;
        hash ^= hash >> 33;
        return hash;
    }
    for (size_t i = 0; i < nbytes; ++i) {
        hash ^= bytedata[i];
        hash *= 0x00000100000001B3;
    }
    return hash;
}

hashmap_errno hmap_create(size_t ksz, size_t vsz, hash_func_t hashf, hash_kdestructor_t kdt,
                          hash_vdestructor_t vdt, hash_kcomp_t kcmp, hash_kcpy_t kcpy,
                          hash_vcpy_t vcpy, size_t capacity, hashmap_t *out)
{
    assert(out);
    assert(ksz > 0);
    assert(vsz > 0);

    // Assumes the alignment requirement is tied to size
    // (sometimes false, but treated as overhead). 8 bytes mahash alignment.
    const size_t algn_rq = _HM_MIN(_HM_MAX(ksz, vsz), 8);
    const size_t nsize = (ksz + vsz + sizeof(uint8_t));
    const size_t nsize_padded = nsize + (algn_rq - (nsize % algn_rq)) % algn_rq;

    hashmap_errno er = HM_SUCCESS;
    hashmap_t hmap = {.hashf = hashf,
                      .size = 0,
                      .capacity = 0,
                      .tombstoned = 0,
                      .data = NULL,
                      .kdt = kdt,
                      .vdt = vdt,
                      .key_size = ksz,
                      .val_size = vsz,
                      .node_size = nsize_padded,
                      .key_first = ksz > vsz,
                      .kcmp = kcmp,
                      .kcpy = kcpy,
                      .vcpy = vcpy};
    if (!hashf) {
        hmap.hashf = hmap_hash_default;
    }
    if (!kcmp) {
        hmap.kcmp = (hash_kcomp_t)memcmp;
    }
    if (!kcpy) {
        hmap.kcpy = (hash_kcpy_t)memcpy;
    }
    if (!vcpy) {
        hmap.vcpy = (hash_vcpy_t)memcpy;
    }
    if (capacity > 0) {
        er = hmap_reserve(&hmap, capacity);
        _HM_REQUIRE(_HM_SUCCEEDED(er), goto exit);
    }
    *out = hmap;
exit:
    return er;
}

void hmap_destroy(hashmap_t *hmap)
{
    if (!hmap) {
        return;
    }
    for (size_t i = 0; i < hmap->capacity; ++i) {
        void *key = _HM_GET_KEY(hmap, i);
        void *val = _HM_GET_VAL(hmap, i);
        uint8_t state = *_HM_GET_STATE(hmap, i);
        if (state != _HM_OCCUPIED) {
            continue;
        }
        if (hmap->kdt) {
            hmap->kdt(key);
        }
        if (hmap->vdt) {
            hmap->vdt(val);
        }
    }
    free(hmap->data);
    memset(hmap, 0, sizeof(hashmap_t));
}

void *hmap_find(hashmap_t *hmap, const void *key)
{
    assert(hmap);
    assert(key);

    const size_t idx = hmap->hashf(&hmap->key_size, key) & (hmap->capacity - 1);

    size_t i = idx;
    while (true) {
        void *ik = _HM_GET_KEY(hmap, i);
        void *iv = _HM_GET_VAL(hmap, i);
        uint8_t *is = _HM_GET_STATE(hmap, i);
        const size_t next_i = (i + 1) & (hmap->capacity - 1);

        if (*is == _HM_TOMBSTONED) {
            goto next;
        } else if (*is == _HM_EMPTY) {
            return NULL;
        }
        if (hmap->kcmp(key, ik, hmap->key_size) == 0) {
            return iv;
        }

    next:
        if (next_i == idx) {
            break;
        }
        i = next_i;
    }
    return NULL;
}

hashmap_errno hmap_insert(hashmap_t *hmap, const void *key, const void *val)
{
    assert(hmap);
    assert(key);
    assert(val);

    hashmap_errno er = HM_SUCCESS;

    // (size / capacity > 0.75)
    if (hmap->size + 1 >= hmap->capacity - (hmap->capacity >> 2)) {
        // Handle zero-case insertion.
        er = hmap_reserve(hmap, (!hmap->capacity + hmap->capacity) * 2);
        _HM_REQUIRE(_HM_SUCCEEDED(er), return er);
    }

    const size_t idx = hmap->hashf(&hmap->key_size, key) & (hmap->capacity - 1);

    size_t i = idx;
    while (true) {
        void *ik = _HM_GET_KEY(hmap, i);
        void *iv = _HM_GET_VAL(hmap, i);
        uint8_t *is = _HM_GET_STATE(hmap, i);

        if (*is != _HM_OCCUPIED) {
            // Deep-copy required for insertion.
            hmap->kcpy(ik, key, hmap->key_size);
            hmap->vcpy(iv, val, hmap->val_size);
            *is = _HM_OCCUPIED;
            ++hmap->size;
            return HM_SUCCESS;
        } else if (hmap->kcmp(ik, key, hmap->key_size) == 0) {
            hmap->vcpy(iv, val, hmap->val_size);
            return HM_SUCCESS;
        }
        const size_t next_i = (i + 1) & (hmap->capacity - 1);
        if (next_i == idx) {
            break;
        }
        i = next_i;
    }
    __builtin_unreachable();  // Resize operation ensures a slot is always available.
    return HM_ERR;
}

void hmap_erase(hashmap_t *hmap, const void *key)
{
    assert(hmap);
    assert(key);

    const size_t idx = hmap->hashf(&hmap->key_size, key) & (hmap->capacity - 1);
    size_t i = idx;

    while (true) {
        void *ik = _HM_GET_KEY(hmap, i);
        void *iv = _HM_GET_VAL(hmap, i);
        uint8_t *is = _HM_GET_STATE(hmap, i);
        const size_t next_i = (i + 1) & (hmap->capacity - 1);

        if (*is == _HM_TOMBSTONED) {
            goto next;
        } else if (*is == _HM_EMPTY) {
            return;  // It does not exist at all.
        }

        // *is == _HM_OCCUPIED
        if (hmap->kcmp(ik, key, hmap->key_size) == 0) {
            if (hmap->kdt) {
                hmap->kdt(ik);
            }
            if (hmap->vdt) {
                hmap->vdt(iv);
            }
            *is = _HM_TOMBSTONED;
            ++hmap->tombstoned;
            --hmap->size;
            return;
        }
    next:
        if (next_i == idx) {
            break;
        }
        i = next_i;
    }
}

hashmap_errno hmap_reserve(hashmap_t *hmap, size_t n)
{
    assert(hmap);
    assert(n != 0);

    hashmap_errno er = HM_SUCCESS;
    if (hmap->size > n) {
        // Requires the deletion of elements at random to fit.
        er = HM_SZ_TOO_SMALL;
        goto exit;
    }

    // Rounds n to the next power of 2.
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
#if UINT64_MAhash == SIZE_MAX
    n |= n >> 32;
#endif
    ++n;

    // Relies on _HM_EMPTY being 0. Sets all flags initially to 0.
    uint8_t *ndata = calloc(n, hmap->node_size);
    _HM_REQUIRE(ndata, er = HM_EALLOC; goto exit);

    for (size_t i = 0; i < hmap->capacity; ++i) {
        const void *key = _HM_GET_KEY(hmap, i);
        const void *val = _HM_GET_VAL(hmap, i);
        const uint8_t state = *_HM_GET_STATE(hmap, i);

        if (state != _HM_OCCUPIED) {
            continue;
        }

        // Rehash entry.
        const size_t id = hmap->hashf(&hmap->key_size, key) & (n - 1);
        size_t j = id;
        while (true) {
            const size_t nj = (j + 1) & (n - 1);
            void *jk = ndata + hmap->node_size * j + (hmap->key_first ? 0 : hmap->val_size);
            void *jv = ndata + hmap->node_size * j + (hmap->key_first ? hmap->key_size : 0);
            uint8_t *js = ndata + hmap->node_size * j + (hmap->key_size + hmap->val_size);

            if (*js != _HM_OCCUPIED) {
                // Reservation only requires shallow-copy.
                memcpy(jk, key, hmap->key_size);
                memcpy(jv, val, hmap->val_size);
                *js = _HM_OCCUPIED;
                break;
            }
            if (nj == id) {
                break;
            }
            j = nj;
        }
    }
    hmap->capacity = n;
    hmap->tombstoned = 0;

    free(hmap->data);
    hmap->data = ndata;

exit:
    return er;
}

size_t hmap_size(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->size;
}

size_t hmap_capacity(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->capacity;
}

size_t hmap_ksize(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->key_size;
}

size_t hmap_vsize(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->val_size;
}

hash_func_t hmap_hashf(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->hashf;
}

hash_kcomp_t hmap_kcmp(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->kcmp;
}

hash_kdestructor_t hmap_kdt(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->kdt;
}

hash_vdestructor_t hmap_vdt(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->vdt;
}

hash_kcpy_t hmap_kcpy(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->kcpy;
}

hash_vcpy_t hmap_vcpy(hashmap_t *hmap)
{
    assert(hmap);
    return hmap->vcpy;
}

#undef _HM_OCCUPIED
#undef _HM_EMPTY
#undef _HM_TOMBSTONED
#undef _HM_REQUIRE
#undef _HM_SUCCEEDED
#undef _HM_GET_VAL
#undef _HM_GET_KEY
#undef _HM_GET_STATE
#undef _HM_MAX
#undef _HM_MIN

#endif