
typedef const struct Data
{
	int x;
	int y;
}Type;


typedef struct Data2
{
	Type a, b;
}OtherType;

int main() {
	OtherType data = { { 1,2 },{ 3,4 } };

	return data.a.x + data.a.y + data.b.x + data.b.y;
}