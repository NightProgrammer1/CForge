// A. Missing semicolon before a statement inside a block
int test_missing_semi_before_stmt(int a) {
    int b = 1
        int c = 2;
    return b + c;
}

// B. Missing semicolon right before a closing brace '}'
int test_missing_semi_before_brace(int a) {
    if (a > 0) {
        int b = 5
    }
    return a;
}

// C. Unexpected semicolon inside an expression
int test_unexpected_semi(void) {
    int x = ;
    int y = 9;
    return y;
}

// D. Malformed condition in braceless if, followed by valid statement
int test_bad_if_cond(int x) {
    if (x + )
        x = 1;
    return x;
}

// E. Multiple syntax errors in one file (verifies multi-error reporting)
int bad_fn_one(void) {
    int a = 1
        return a;
}

int bad_fn_two(int z) {
    if (z > )
        z = 2;
    return z;
}