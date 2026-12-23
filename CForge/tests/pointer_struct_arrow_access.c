struct Node {
    int val;
    int next_val;
};

int main(void) {
    struct Node n = { 5, 6 };
    struct Node* p = &n;


    p->val = 42;
    int* fieldPtr = &n.next_val;
    *fieldPtr = 84;


    return (n.val == 42 && n.next_val == 84) ? 0 : 1;
}