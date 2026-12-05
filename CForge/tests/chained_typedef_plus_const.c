typedef int i32;
typedef i32 Index;
typedef const Index CIndex;

int main() {
    Index i = 5;
    CIndex limit = 10;
    const Index post_const = 2;

    return i + limit + post_const; //17
}