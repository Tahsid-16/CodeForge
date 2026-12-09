#include <stdio.h>

int main() {
    int a;
    float b;
    printf("Enter an int and a float: ");
    scanf("%d %f", &a, &b);
    printf("%.1f\n", a + b);
    return 0;
}
