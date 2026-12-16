#include <cstdio>
#include <cstring>
#include <string>
#include "s2x_crashlog.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static s2cl::Mod g_m[3];

static void setup()
{
    g_m[0].name = "exe"; g_m[0].base = 0x7ff74e010000ull; g_m[0].lo = 0x7ff74e011000ull; g_m[0].hi = 0x7ff757000000ull;
    g_m[1].name = "main"; g_m[1].base = 0x7ffa03660000ull; g_m[1].lo = 0x7ffa03661000ull; g_m[1].hi = 0x7ffa03e00000ull;
    g_m[2].name = "UE4SS"; g_m[2].base = 0x7ffa042a0000ull; g_m[2].lo = 0x7ffa042a1000ull; g_m[2].hi = 0x7ffa05000000ull;
}

static void t_where()
{
    char b[64];
    s2cl::where(b, sizeof b, 0x7ff74e5b1050ull, g_m, 3);
    CHECK(std::string(b) == "exe+0x5a1050", "game fault named as exe rva (#105 dump), got %s", b);
    s2cl::where(b, sizeof b, 0x7ffa03700010ull, g_m, 3);
    CHECK(std::string(b) == "main+0xa0010", "NolaNative address named main, got %s", b);
    s2cl::where(b, sizeof b, 0x154ull, g_m, 3);
    CHECK(std::string(b) == "0x154", "address outside every module stays raw, got %s", b);
    CHECK(s2cl::mod_of(0x7ff74e010500ull, g_m, 3) < 0, "PE header (before .text) is not code");
    CHECK(s2cl::mod_of(0x7ffa042a1000ull, g_m, 3) == 2, "UE4SS code found");
}

static void t_hits()
{
    const uint64_t words[] = {0x20a1664e3f8ull, 0x7ff74e6a7f30ull, 0x3c108ull, 0x7ff754d2ef9aull, 0x7ffa03700010ull, 0x7ffa04300000ull, 0ull};
    uint64_t out[8];
    int n = s2cl::hits(words, 7, g_m, 3, out, 8);
    CHECK(n == 4, "4 code addresses among the stack words, got %d", n);
    CHECK(n == 4 && out[0] == 0x7ff74e6a7f30ull && out[1] == 0x7ff754d2ef9aull && out[2] == 0x7ffa03700010ull && out[3] == 0x7ffa04300000ull, "stack order kept");
    n = s2cl::hits(words, 7, g_m, 3, out, 2);
    CHECK(n == 2, "capped at the output size, got %d", n);
}

static void t_line()
{
    const uint64_t hs[] = {0x7ff754d2ef9aull, 0x7ffa04300000ull};
    char b[400];
    int n = s2cl::line(b, sizeof b, 0, 0x90, 0x7ff74e5b1050ull, 21940, true, hs, 2, g_m, 3);
    std::string s(b, (size_t)n);
    CHECK(s.find("access violation (read 0x90) at exe+0x5a1050") != std::string::npos, "fault place and read address: %s", b);
    CHECK(s.find("(game thread)") != std::string::npos, "game thread marked");
    const std::string tail = ": exe+0x6d1ef9a UE4SS+0x60000";
    CHECK(s.size() > tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0, "return addresses listed in order: %s", b);
    n = s2cl::line(b, sizeof b, 1, 0, 0x154ull, 7, false, hs, 0, g_m, 3);
    s.assign(b, (size_t)n);
    CHECK(s.find("(write 0x0) at 0x154") != std::string::npos && s.find(" none") != std::string::npos && s.find("game thread") == std::string::npos, "write, no module, no stack: %s", b);
    char small[40];
    n = s2cl::line(small, sizeof small, 0, 0x90, 0x7ff74e5b1050ull, 1, false, hs, 2, g_m, 3);
    CHECK(n == (int)std::strlen(small) && n < (int)sizeof small, "never writes past the buffer (%d)", n);
}

static void t_take()
{
    s2cl::Seen s;
    CHECK(s2cl::take(s, 1), "first site logged");
    CHECK(!s2cl::take(s, 1), "same site not logged twice");
    for (uint64_t i = 2; i <= (uint64_t)s2cl::kMaxLines; ++i) CHECK(s2cl::take(s, i), "site %llu logged", (unsigned long long)i);
    CHECK(!s2cl::take(s, 1000), "at most %d lines per session", s2cl::kMaxLines);
}

int main()
{
    setup();
    t_where();
    t_hits();
    t_line();
    t_take();
    std::printf("crashlog: %d ok, %d fail\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
