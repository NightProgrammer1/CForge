int test_default_first(int x) {
    int res = 0;
    switch (x) {
    default:
        res = 100;
        // Falls through into case 1!
    case 1:
        res = res + 1;
        break;
    case 2:
        res = 2;
        break;
    }
    return res;
}

int main() {
    // x == 5 -> hits default (100), falls into case 1 (+1) -> 101

    return test_default_first(5);
}