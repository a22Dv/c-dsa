/**
 * array.h
 *
 * A minimalist and generic
 * resizable array implementation.
 *
 * NOTE:
 * Is not cross-platform due to _ARR_SMUL implementation
 * requiring GCC/Clang-only statement expressions. If
 * that is ever a concern, replace _ARR_SMUL macro with an explicit
 * function-based alternative.
 */

#ifndef ARRAY_DECLARATION
#define ARRAY_DECLARATION

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void (*array_edestructor_t)(void *);

typedef struct {
    size_t size;
    size_t capacity;
    size_t esize;
    uint8_t *data;
    array_edestructor_t edt;
} array_t;

typedef enum { ARR_SUCCESS, ARR_ERR, ARR_EALLOC, ARR_EOVERFLOW } array_errno;

array_errno array_create(size_t asz, size_t esz, array_edestructor_t edt, array_t *out);
void array_destroy(array_t *arr);
array_errno array_resize(array_t *arr, size_t n);
array_errno array_reserve(array_t *arr, size_t n);
array_errno array_shrink_to_fit(array_t *arr);
array_errno array_push(array_t *arr, const void *e);
array_errno array_insert(array_t *arr, size_t i, const void *e);
array_errno array_pop(array_t *arr);
array_errno array_erase(array_t *arr, size_t i);

const void *array_atc(const array_t *arr, size_t i);
void *array_at(array_t *arr, size_t i);

bool array_empty(const array_t *arr);
size_t array_size(const array_t *arr);
size_t array_esize(const array_t *arr);
size_t array_capacity(const array_t *arr);
const uint8_t *array_data(const array_t *arr);
array_edestructor_t array_edt(const array_t *arr);

#endif

#ifdef ARRAY_IMPLEMENTATION

#define _ARR_IS_SUCCESS(rt) ((rt) == ARR_SUCCESS)
#define _ARR_IS_FAILED(rt) ((rt) != ARR_SUCCESS)
#define _ARR_REQUIRED(condition, action) \
    do {                                 \
        if (!(condition)) {              \
            action;                      \
        }                                \
    } while (0)

#define _ARR_AS_BYTES(array, n) ((array)->esize * (n))
#define _ARR_AS_BYTES_S(array, n, on_ovf) (_ARR_MULL_S((array)->esize, n, on_ovf))
#define _ARR_CAPACITY(array) ((array)->capacity)
#define _ARR_SIZE(array) ((array)->size)
#define _ARR_ESIZE(array) ((array)->esize)
#define _ARR_EDT(array) ((array)->edt)
#define _ARR_GET(array, n) ((array)->data + _ARR_AS_BYTES(array, n))
#define _ARR_GET_S(array, n, on_ovf) ((array)->data + _ARR_AS_BYTES_S(array, n, on_ovf))
#define _ARR_DATA(array) ((array)->data)
#define _ARR_MAX(a, b) ((a) > (b) ? (a) : (b))

#if defined(__clang__) || defined(__GNUC__)
#define _ARR_MULL_S(a, b, on_overflow)                  \
    ({                                                  \
        size_t _r;                                      \
        bool ovf = __builtin_umull_overflow(a, b, &_r); \
        if (ovf) {                                      \
            on_overflow;                                \
        }                                               \
        _r;                                             \
    })
#else
#error REQUIRES GCC OR CLANG COMPILER FOR STATEMENT EXPRESSION SUPPORT.
#endif

array_errno array_create(size_t asz, size_t esz, array_edestructor_t edt, array_t *out)
{
    assert(out);
    assert(esz > 0);

    array_errno er = ARR_SUCCESS;
    array_t arr = {.size = 0, .capacity = 0, .esize = esz, .data = NULL, .edt = edt};
    if (asz > 0) {
        er = array_resize(&arr, asz);
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);
    }
exit:
    *out = arr;
    return er;
}

void array_destroy(array_t *arr)
{
    if (!arr) {
        return;
    }
    if (_ARR_EDT(arr)) {
        for (size_t i = 0; i < _ARR_SIZE(arr); ++i) {
            _ARR_EDT(arr)(_ARR_GET(arr, i));
        }
    }
    free(_ARR_DATA(arr));
    memset(arr, 0, sizeof(array_t));
}

array_errno array_resize(array_t *arr, size_t n)
{
    assert(arr);

    array_errno er = ARR_SUCCESS;
    if (_ARR_SIZE(arr) == n) {
        goto exit;
    }
    if (_ARR_SIZE(arr) > n) {
        if (!_ARR_EDT(arr)) {
            _ARR_SIZE(arr) = n;
            goto exit;
        }
        for (size_t i = n; i < _ARR_SIZE(arr); ++i) {
            _ARR_EDT(arr)(_ARR_GET(arr, i));
        }
        _ARR_SIZE(arr) = n;
        goto exit;
    }

    // _ARR_SIZE(arr) < n
    if (n > _ARR_CAPACITY(arr)) {
        er = array_reserve(arr, n);
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);
    }
    const size_t nbytes = _ARR_AS_BYTES_S(arr, n - _ARR_SIZE(arr), er = ARR_EOVERFLOW; goto exit);
    memset(_ARR_GET(arr, _ARR_SIZE(arr)), 0, nbytes);
    _ARR_SIZE(arr) = n;
exit:
    return er;
}

array_errno array_reserve(array_t *arr, size_t n)
{
    assert(arr);

    array_errno er = ARR_SUCCESS;
    if (_ARR_CAPACITY(arr) >= n) {
        goto exit;
    }
    const size_t nbytes = _ARR_AS_BYTES_S(arr, n, er = ARR_EOVERFLOW; goto exit);
    void *ndata = realloc(_ARR_DATA(arr), nbytes);
    _ARR_REQUIRED(ndata, er = ARR_EALLOC; goto exit);
    _ARR_DATA(arr) = ndata;
    _ARR_CAPACITY(arr) = n;
exit:
    return er;
}

array_errno array_shrink_to_fit(array_t *arr) 
{
    assert(arr);
    array_errno er = ARR_SUCCESS;
    if (_ARR_CAPACITY(arr) == _ARR_SIZE(arr)) {
        goto exit;
    }
    void* ndata = realloc(_ARR_DATA(arr), _ARR_AS_BYTES(arr, _ARR_SIZE(arr)));
    _ARR_REQUIRED(ndata, er = ARR_EALLOC; goto exit);
    _ARR_DATA(arr) = ndata;
exit:
    return er;
}

array_errno array_push(array_t *arr, const void *e)
{
    assert(arr);
    assert(e);

    array_errno er = ARR_SUCCESS;
    if (_ARR_SIZE(arr) == _ARR_CAPACITY(arr)) {
        // + !CAPACITY handles zero-case.
        er = array_reserve(arr, (_ARR_CAPACITY(arr) + !_ARR_CAPACITY(arr)) * 2);
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);
    }
    memcpy(_ARR_GET(arr, _ARR_SIZE(arr)), e, _ARR_ESIZE(arr));
    ++_ARR_SIZE(arr);

exit:
    return er;
}

array_errno array_insert(array_t *arr, size_t i, const void *e)
{
    assert(arr);
    assert(e);

    array_errno er = ARR_SUCCESS;
    if (i >= _ARR_SIZE(arr)) {
        // + !CAPACITY handles zero-case.
        er = array_reserve(arr, _ARR_MAX(i + 1, (_ARR_CAPACITY(arr) + !_ARR_CAPACITY(arr)) * 2));
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);

        er = array_resize(arr, i + 1);  // Zero-out skipped memory if any.
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);
        memcpy(_ARR_GET(arr, i), e, _ARR_ESIZE(arr));
        goto exit;
    }

    // i < _ARR_SIZE(arr);
    if (_ARR_SIZE(arr) == _ARR_CAPACITY(arr)) {
        // + !CAPACITY handles zero-case.
        er = array_reserve(arr, (_ARR_CAPACITY(arr) + !_ARR_CAPACITY(arr)) * 2);
        _ARR_REQUIRED(_ARR_IS_SUCCESS(er), goto exit);
    }
    memmove(_ARR_GET(arr, i + 1), _ARR_GET(arr, i), _ARR_AS_BYTES(arr, _ARR_SIZE(arr) - i));
    memcpy(_ARR_GET(arr, i), e, _ARR_ESIZE(arr));
    ++_ARR_SIZE(arr);
exit:
    return er;
}

array_errno array_pop(array_t *arr)
{
    assert(arr);

    array_errno er = ARR_SUCCESS;
    if (_ARR_SIZE(arr) == 0) {
        goto exit;
    }
    if (_ARR_EDT(arr)) {
        _ARR_EDT(arr)(_ARR_GET(arr, _ARR_SIZE(arr) - 1));
    }
    --_ARR_SIZE(arr);
exit:
    return er;
}

array_errno array_erase(array_t *arr, size_t i)
{
    assert(arr);
    assert(i < _ARR_SIZE(arr));
    assert(_ARR_SIZE(arr) != 0);

    array_errno er = ARR_SUCCESS;
    if (_ARR_EDT(arr)) {
        _ARR_EDT(arr)(_ARR_GET(arr, i));
    }
    if (i < _ARR_SIZE(arr) - 1) {
        memmove(_ARR_GET(arr, i), _ARR_GET(arr, i + 1),
                _ARR_AS_BYTES(arr, _ARR_SIZE(arr) - (i + 1)));
    }
    --_ARR_SIZE(arr);
exit:
    return er;
}

const void *array_atc(const array_t *arr, size_t i)
{
    assert(arr);
    assert(i < _ARR_SIZE(arr));
    return _ARR_GET(arr, i);
}

void *array_at(array_t *arr, size_t i)
{
    assert(arr);
    assert(i < _ARR_SIZE(arr));
    return _ARR_GET(arr, i);
}

bool array_empty(const array_t *arr)
{
    assert(arr);
    return !_ARR_SIZE(arr);
}

size_t array_size(const array_t *arr)
{
    assert(arr);
    return _ARR_SIZE(arr);
}

size_t array_esize(const array_t *arr)
{
    assert(arr);
    return _ARR_ESIZE(arr);
}

size_t array_capacity(const array_t *arr)
{
    assert(arr);
    return _ARR_CAPACITY(arr);
}

const uint8_t *array_data(const array_t *arr)
{
    assert(arr);
    return _ARR_DATA(arr);
}

array_edestructor_t array_edt(const array_t *arr)
{
    assert(arr);
    return _ARR_EDT(arr);
}
#undef _ARR_MULL_S
#undef _ARR_MAX
#undef _ARR_DATA
#undef _ARR_GET
#undef _ARR_EDT
#undef _ARR_ESIZE
#undef _ARR_SIZE
#undef _ARR_CAPACITY
#undef _ARR_AS_BYTES
#undef _ARR_REQUIRED
#undef _ARR_IS_FAILED
#undef _ARR_IS_SUCCESS
#endif