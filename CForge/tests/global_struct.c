struct GlobalCfg {
    short port;
    int flags;
};

struct GlobalCfg g = { 80, 1 };

int main(void) {
    g.flags += 2;
    return (g.port == 80 && g.flags == 3) ? 0 : 1;
}