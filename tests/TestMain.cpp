#include "TestFramework.h"

#include <cstdio>
#include <cstring>

int main (int argc, char** argv)
{
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;

    for (const auto& c : test::registry())
    {
        if (filter != nullptr && std::strstr (c.name.c_str(), filter) == nullptr)
            continue;

        const int before = test::failures();
        c.body();
        ++run;
        std::printf ("%s %s\n", test::failures() == before ? "[ ok ]" : "[FAIL]", c.name.c_str());
    }

    std::printf ("\n%d test(s), %d failed expectation(s)\n", run, test::failures());
    return test::failures() == 0 ? 0 : 1;
}
