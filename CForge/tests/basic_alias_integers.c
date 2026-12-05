typedef short integer;
typedef int MyInt;

MyInt add_scaled(integer a, integer b) {
    MyInt sum = a + b;
    return sum * 2;
}

int main() {
    integer x = 3;
    integer y = 4;
    MyInt result = add_scaled(x, y);
    // (3 + 4) * 2 = 14
    return result;
}