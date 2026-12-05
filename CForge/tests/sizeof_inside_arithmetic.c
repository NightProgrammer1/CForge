int total_pair_bytes() {
    return sizeof(int) + sizeof(long); // 4 + 8 = 12
}

int main() {
    int bytes = sizeof(short) * 3; // 2 * 3 = 6
    if (bytes != 6) { return 1; }
    if (total_pair_bytes() != 12) { return 2; }
    return bytes;
}