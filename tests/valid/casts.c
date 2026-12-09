#include <stdio.h>
#include <stdbool.h>

int main() {
    float price = 7.9;
    int whole = (int) price;
    int implicit = price;
    float half = (float) whole / 2;
    bool nonZero = (bool) 3;
    int one = (int) true;
    printf(whole);
    printf(implicit);
    printf(half);
    printf(nonZero);
    printf(one);
    printf((int) -2.5);
    return 0;
}
