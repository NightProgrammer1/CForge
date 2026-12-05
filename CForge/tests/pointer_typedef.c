typedef int* IntPtr;
typedef int Base;

int main() {
    Base x = 42;
    IntPtr p = &x;
    Base* q = &x;

    *p = 99;


    return x; //99
}