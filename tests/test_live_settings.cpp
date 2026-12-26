// Checks what typed lines change: the names with and without dashes, both at once, and no change after a mistake.
#include <cstdio>

#include "live_settings.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main() {
    auto after = [](const std::string& line) {
        ClickSettings c{50, 3};
        changeClicks(line, c);
        return c.percent * 1000 + c.longPercent;
    };
    CHECK(after("click-delay 20") == 20003);
    CHECK(after("  --click-delay 20 --long-pause 0\r") == 20000);
    CHECK(after("Click-Delay=20%") == 20003);
    CHECK(after("long-pause 100") == 50100);
    CHECK(after("click-delay 0") == 3);
    for (const char* wrong : {"", "  ", "help", "--", "20", "click-delay", "click-delay -5", "click-delay 101", "click-delay 9999999999", "click-delay 2.5",
                              "click-delay ten", "click-delay 20 long-pause", "click-delay 20 pause 0", "click-delay %"})
        CHECK(after(wrong) == 50003);
    ClickSettings c{50, 3};
    CHECK(changeClicks("  ", c).empty());
    CHECK(changeClicks("help", c).find("click-delay 50, long-pause 3") != std::string::npos);     // shows what is set now
    CHECK(changeClicks("click-delay 5", c).find("click-delay 5, long-pause 3") != std::string::npos);
    std::printf(failures ? "%d checks failed\n" : "all live settings checks passed\n", failures);
    return failures != 0;
}
