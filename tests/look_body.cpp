#include "../source/src/look_body.hpp"
#include <cstdio>
using look_body::other;
int main()
{
    int bad = 0;
    const auto is = [&](bool ok, const char* what) { if (!ok) ++bad, std::printf("NO: %s\n", what); };
    is(other({0, 5, 0}, 2), "her hair, top and shorts with nobody chosen do not go on a man");
    is(other({0, 0, 4}, 1), "nor his on a woman");
    is(!other({0, 5, 0}, 1) && !other({0, 0, 4}, 2), "each goes on their own body");
    is(!other({0, 1, 0}, 2), "one piece of the other sex is a choice");
    is(!other({0, 0, 0}, 2), "a text with no such pieces is anybody's");
    is(other({1, 0, 6}, 2), "a woman of the world is not put on a man, whatever she wears");
    is(!other({2, 6, 0}, 2), "a man chosen stays a man in any clothes");
    is(!other({1, 5, 0}, 0), "not known who is played: not decided here");
    std::puts(bad ? "NO" : "ok");
    return bad != 0;
}
