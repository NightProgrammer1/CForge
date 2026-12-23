struct Vec2 {
    int x;
    int y;
};

struct Poly {
    int count;
    struct Vec2 pts[2];
};

int main(void) {
    struct Poly poly = {
        2,
        { { 1, 2 },{ 3, 4 } }
    };
    return poly.pts[0].x + poly.pts[1].y; // expects 5
}