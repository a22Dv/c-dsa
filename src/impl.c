#define HASHMAP_IMPLEMENTATION
#define ARRAY_IMPLEMENTATION

#include "array.h"
#include "hashmap.h"

int main()
{
    hashmap_t hmap;
    hmap_create(sizeof(int), sizeof(int), NULL, NULL, NULL, NULL, NULL, NULL, 100, &hmap);

    printf("Enter number of elements: ");

    int n;
    scanf("%d", &n);

    array_t array;
    array_create(0, sizeof(int), NULL, &array);

    for (int i = 0; i < n; ++i) {
        printf("Element [%d]: ", i);
        int k;
        scanf("%d", &k);
        void *v = hmap_find(&hmap, &k);
        if (!v) {
            hmap_insert(&hmap, &k, &(int){1});
            array_push(&array, &k);
        } else {
            ++*(int *)v;
        }
    }
    printf("Duplicated:\n");
    for (int i = 0; i < array_size(&array); ++i) {
        const int val = *(int *)array_at(&array, i);
        const int *v = hmap_find(&hmap, &val);
        if (*v > 1) {
            printf("%d was duplicated %d times.\n", val, *v);
        }
    }
    array_destroy(&array);
    hmap_destroy(&hmap);
    return 0;
}