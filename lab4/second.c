#include "api.h"
#include <sys/mman.h>

int prime_count(int a, int b) {
    if (b < 2 || a > b)
        return 0;
    size_t size = (size_t)b + 1;
    unsigned char *marked = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (marked == MAP_FAILED)
        return -1;
    for (size_t i = 2; i * i < size; ++i) {
        if (!marked[i])
            for (size_t j = i * i; j < size; j += i)
                marked[j] = 1;
    }
    int count = 0;
    for (size_t i = a < 2 ? 2 : a; i < size; ++i)
        count += !marked[i];
    munmap(marked, size);
    return count;
}

static void quicksort(int *array, ptrdiff_t left, ptrdiff_t right) {
    while (left < right) {
        int pivot = array[left + (right - left) / 2];
        ptrdiff_t i = left, j = right;
        while (i <= j) {
            while (array[i] < pivot)
                ++i;
            while (array[j] > pivot)
                --j;
            if (i <= j) {
                int t = array[i];
                array[i++] = array[j];
                array[j--] = t;
            }
        }
        if (j - left < right - i) {
            quicksort(array, left, j);
            left = i;
        } else {
            quicksort(array, i, right);
            right = j;
        }
    }
}

int *sort(int *array, size_t n) {
    quicksort(array, 0, (ptrdiff_t)n - 1);
    return array;
}
