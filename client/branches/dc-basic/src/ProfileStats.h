#pragma once
#include <cmath>
#include <cstddef>
#include <cstdlib>

namespace RenderProfile {
struct Distribution {
    double average=0,p95=0,maximum=0;
    size_t count=0;
};
inline int CompareDouble(const void* a, const void* b) {
    double x = *(const double*)a, y = *(const double*)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}
inline Distribution Summarize(const double* values, size_t count) {
    Distribution result;
    result.count = count;
    if (!count || !values) return result;
    double* sorted = (double*)malloc(count * sizeof(double));
    if (!sorted) return result;
    memcpy(sorted, values, count * sizeof(double));
    for (size_t i = 0; i < count; ++i) result.average += sorted[i];
    result.average /= count;
    qsort(sorted, count, sizeof(double), CompareDouble);
    size_t idx = (size_t)ceil(count * 0.95);
    if (idx < 1) idx = 1;
    if (idx > count) idx = count;
    result.p95 = sorted[idx - 1];
    result.maximum = sorted[count - 1];
    free(sorted);
    return result;
}
}
