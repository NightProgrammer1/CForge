struct AlignMix {
    char a;      // offset 0
    int b;       // offset 4 (3 bytes padding)
    short c;     // offset 8
    long d;      // offset 16 (6 bytes padding)
};               // total size: 24

int main(void) {
    struct AlignMix s = { 1, 2, 3, 4 };
    if (s.a != 1) return 1;
    if (s.b != 2) return 2;
    if (s.c != 3) return 3;
    if (s.d != 4) return 4;
    return 0;
}