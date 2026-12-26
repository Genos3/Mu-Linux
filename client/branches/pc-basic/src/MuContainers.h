#pragma once
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#ifdef __cplusplus
// Plain C dynamic array: a POD struct plus inline functions, no STL, no
// constructors, no templates, no exceptions. Allocation failure aborts as in
// the original game's operator new.
#define MU_VEC(T) struct { \
    T* ptr; \
    size_t len; \
    size_t cap; \
    T* data() { return ptr; } \
    const T* data() const { return ptr; } \
    size_t size() const { return len; } \
    bool empty() const { return len == 0; } \
    void clear() { len = 0; } \
    void reserve(size_t n) { \
        if (n <= cap) return; \
        size_t next = cap ? cap * 2 : 16; \
        while (next < n) next *= 2; \
        T* p = (T*)realloc(ptr, next * sizeof(T)); \
        if (!p) abort(); \
        ptr = p; cap = next; \
    } \
    void resize(size_t n) { \
        if (n > len) { reserve(n); memset(ptr + len, 0, (n - len) * sizeof(T)); } \
        len = n; \
    } \
    void push_back(const T& v) { if (len == cap) reserve(len + 1); ptr[len++] = v; } \
    void emplace_back() { if (len == cap) reserve(len + 1); memset(&ptr[len], 0, sizeof(T)); ++len; } \
    void pop_back() { --len; } \
    T& back() { return ptr[len - 1]; } \
    const T& back() const { return ptr[len - 1]; } \
    T& front() { return ptr[0]; } \
    const T& front() const { return ptr[0]; } \
    T& operator[](size_t i) { return ptr[i]; } \
    const T& operator[](size_t i) const { return ptr[i]; } \
    void append(const T* first, size_t n) { \
        if (!n) return; \
        reserve(len + n); \
        memcpy(ptr + len, first, n * sizeof(T)); \
        len += n; \
    } \
    void assign(const T* first, const T* last) { clear(); append(first, (size_t)(last - first)); } \
    void assign(size_t n, const T& v) { clear(); resize(n); for (size_t i = 0; i < n; ++i) ptr[i] = v; } \
    void insert(T* pos, const T* first, const T* last) { \
        size_t n = (size_t)(last - first), at = (size_t)(pos - ptr); \
        reserve(len + n); \
        memmove(ptr + at + n, ptr + at, (len - at) * sizeof(T)); \
        memcpy(ptr + at, first, n * sizeof(T)); \
        len += n; \
    } \
    T* begin() { return ptr; } \
    const T* begin() const { return ptr; } \
    T* end() { return ptr + len; } \
    const T* end() const { return ptr + len; } \
    void erase_at(size_t i) { \
        memmove(ptr + i, ptr + i + 1, (len - i - 1) * sizeof(T)); \
        --len; \
    } \
    void erase(T* pos) { erase_at((size_t)(pos - ptr)); } \
}

#define MU_VEC_TYPE(T, Name) typedef MU_VEC(T) Name

// Zero-initialized POD dynamic array for declarations that need it.
#define MU_VEC_ZERO(T) { nullptr, 0, 0 }

// Plain C linear map for the small pointer/texture-keyed tables in the renderer.
#define MU_MAP(K, V) struct { \
    struct Entry { K key; V value; }; \
    Entry* ptr; \
    size_t len; \
    size_t cap; \
    Entry* begin() { return ptr; } \
    const Entry* begin() const { return ptr; } \
    Entry* end() { return ptr + len; } \
    const Entry* end() const { return ptr + len; } \
    size_t size() const { return len; } \
    bool empty() const { return len == 0; } \
    void clear() { len = 0; } \
    V* find(K k) { \
        for (size_t i = 0; i < len; ++i) if (ptr[i].key == k) return &ptr[i].value; \
        return nullptr; \
    } \
    const V* find(K k) const { \
        for (size_t i = 0; i < len; ++i) if (ptr[i].key == k) return &ptr[i].value; \
        return nullptr; \
    } \
    V& operator[](K k) { \
        V* found = find(k); \
        if (found) return *found; \
        if (len == cap) { cap = cap ? cap * 2 : 16; Entry* p = (Entry*)realloc(ptr, cap * sizeof(Entry)); if (!p) abort(); ptr = p; } \
        memset(&ptr[len], 0, sizeof(Entry)); \
        ptr[len].key = k; \
        return ptr[len++].value; \
    } \
    Entry* emplace(K k, const V& v) { V& slot = (*this)[k]; slot = v; return &ptr[len - 1]; } \
    bool erase(K k) { \
        for (size_t i = 0; i < len; ++i) if (ptr[i].key == k) { \
            ptr[i] = ptr[--len]; return true; \
        } \
        return false; \
    } \
}

#define MU_MAP_TYPE(K, V, Name) typedef MU_MAP(K, V) Name
#define MU_MAP_ZERO(K, V) { nullptr, 0, 0 }
#endif
