#include <stdio.h>
int main() {
    int x = 10;
    float y = x;
    float z = y + 5;
    if (x < 20) {
        int x = 99;
        printf(x);
    }
    printf(z);
    return 0;
}
