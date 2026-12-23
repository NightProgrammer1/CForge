typedef struct Node Node;

typedef struct {
    int x;
    int y;
} Vec2;

struct Node {
    int id;
    Vec2 pos;
    Vec2 trail[2];
    Node* next;
} pool_head, * pool_tail;

int main(void) {
    struct Node a;
    struct Node b;

    a.id = 1;
    a.pos.x = 10;
    a.pos.y = 20;
    a.trail[0].x = 1;
    a.trail[0].y = 2;
    a.trail[1].x = 5;
    a.trail[1].y = 6;
    a.next = &b;

    b.id = 2;
    b.pos.x = 30;
    b.pos.y = 40;
    b.trail[0].x = 0;
    b.trail[0].y = 0;
    b.trail[1].x = 0;
    b.trail[1].y = 0;
    b.next = 0;

    pool_head.id = 0;
    pool_tail = &a;

    // Field-by-field updates instead of aggregate `b = a;` 
    int sum = a.trail[1].x + a.next->pos.y + pool_tail->pos.x;
    return sum; // 5 + 40 + 10 = 55 
}