int main() {
    int i = 0;
    int sum = 0;

    while (i < 5) {
        i = i + 1;
        switch (i) {
        case 2:
            continue; // Skips `sum = sum + i` and goes to `while (i < 5)`
        case 4:
            break;    // Exits switch only; `sum = sum + i` STILL runs
        default:
            sum = sum + 10;
            break;
        }
        sum = sum + i;
    }

    // Trace:
    // i=1: default (+10), after (+1)  -> sum = 11
    // i=2: continue                   -> sum = 11
    // i=3: default (+10), after (+3)  -> sum = 24
    // i=4: break switch, after (+4)   -> sum = 28
    // i=5: default (+10), after (+5)  -> sum = 43
    return sum;
}