#include <stdio.h>

#define ARRAY_IMPLEMENTATION
#include "array.h"

int main()
{
    // Ignore errno return values for now.

    array_t array;
    array_create(0, sizeof(int), NULL, &array);

    for (int i = 0; i < 10; ++i) {
        array_push(&array, &i);
    }
    for (int i = 11; i < 20; ++i) {
        array_insert(&array, (i - 11) * 2 + 1, &i);
    }
    for (int i = 0; i < array_size(&array); ++i) {
        printf("%d ", *(int *)array_atc(&array, i));
    }
    printf("\n");

    bool keep_all_tens_above = 1;
    int i = 0;
    while (i + !keep_all_tens_above < array_size(&array)) {
        array_erase(&array, i + !keep_all_tens_above);
        ++i;
    }
    for (int i = 0; i < array_size(&array); ++i) {
        printf("%d ", *(int *)array_atc(&array, i));
    }
    array_destroy(&array);
    printf("\n");
    return 0;
}