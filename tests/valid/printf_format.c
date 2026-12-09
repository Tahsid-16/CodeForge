#include <stdio.h>
#include <stdbool.h>

int main() {
    for (int i = 0; i < 3; i = i + 1) {
        printf("%d\n", i);
    }

    int age = 20;
    float height = 1.756;
    bool ok = true;
    printf("Age %d, height %.2f m (%f), ok=%d, %s, 100%%\n", age, height, height, ok, "done");
    printf("[%5d] [%-5d] [%05d] [%8.3f]\n", age, age, age, height);
    printf("Sum: %d", 2 + 3);
    printf(" (same line)\n");
    printf(age);
    printf("no newline at the end");
    return 0;
}
