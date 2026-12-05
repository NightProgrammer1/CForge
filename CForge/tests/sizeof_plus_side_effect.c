int side_effect_calls = 0;

int bump() {
    side_effect_calls = side_effect_calls + 1;
    return 42;
}

int main() {
    int x = 10;

    if (sizeof(x++) != 4) { return 1; }
    if (x != 10){ return 2;}

    if (sizeof(bump()) != 4) { return 3; }

    return x;
}