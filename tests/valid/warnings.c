#include <stdio.h>

int main() {
    int never_set;
    int unused;
    int set_only = 5;
    printf(never_set + 1);
    if (never_set > 0) {
        return 1;
    } else {
        return 2;
    }
    printf("unreachable\n");
    return 0;
}
