struct Outer {
    short b;
    int c;
    struct Inner {
        int d;
        int e;
    };
    struct Inner data;
};

int main(void) {
    struct Outer a = { 1, 2,{ 3, 4 } };
    return (a.b == 1 && a.c == 2 && a.data.d == 3 && a.data.e == 4) ? 100 : 1;
}