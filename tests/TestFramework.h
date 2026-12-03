#pragma once

// Minimal self-contained test harness (no external dependency, works offline and in CI).

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace test
{

struct Case
{
    std::string name;
    std::function<void()> body;
};

inline std::vector<Case>& registry()
{
    static std::vector<Case> cases;
    return cases;
}

inline int& failures()
{
    static int count = 0;
    return count;
}

struct Registrar
{
    Registrar (const char* name, std::function<void()> body) { registry().push_back ({ name, std::move (body) }); }
};

inline void expectNear (double actual, double expected, double tolerance, const char* what, const char* file, int line)
{
    if (std::abs (actual - expected) <= tolerance && std::isfinite (actual))
        return;

    ++failures();
    std::printf ("    FAIL %s:%d  %s: got %.6g, expected %.6g +/- %.3g\n", file, line, what, actual, expected, tolerance);
}

inline void expectTrue (bool condition, const char* what, const char* file, int line)
{
    if (condition)
        return;

    ++failures();
    std::printf ("    FAIL %s:%d  %s\n", file, line, what);
}

} // namespace test

#define TEST_CONCAT_INNER(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT_INNER (a, b)

#define TEST_CASE(name)                                                                       \
    static void TEST_CONCAT (testBody_, __LINE__)();                                          \
    static test::Registrar TEST_CONCAT (testRegistrar_, __LINE__) (name, TEST_CONCAT (testBody_, __LINE__)); \
    static void TEST_CONCAT (testBody_, __LINE__)()

#define EXPECT_NEAR(actual, expected, tolerance) \
    test::expectNear ((actual), (expected), (tolerance), #actual, __FILE__, __LINE__)

#define EXPECT_TRUE(condition) test::expectTrue ((condition), #condition, __FILE__, __LINE__)
