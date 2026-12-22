#include "api.h"

int prime_count(int a, int b) {
    int count = 0;
    for (long long x = a < 2 ? 2 : a; x <= b; ++x) {
        int d = 2;
        while (d < x && x % d != 0)
            ++d;
        if (d == x)
            ++count;
    }
    return count;
}

int *sort(int *array, size_t n) {
    while (n > 1) {
        int changed = 0;
        for (size_t i = 1; i < n; ++i) {
            if (array[i - 1] > array[i]) {
                int t = array[i - 1];
                array[i - 1] = array[i];
                array[i] = t;
                changed = 1;
            }
        }
        if (!changed)
            break;
        --n;
    }
    return array;
}
