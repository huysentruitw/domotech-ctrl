#include <cstdlib>
#include <new>
#include <string_view>

#include <unity.h>

#include <FunctionRef.h>

// Count heap allocations to prove FunctionRef never allocates
static long g_allocations = 0;

void* operator new(std::size_t size)
{
    g_allocations++;
    if (void* p = std::malloc(size ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

void setUp(void) {}
void tearDown(void) {}

static int CallTwice(FunctionRef<int(int)> fn)
{
    return fn(1) + fn(2);
}

void FunctionRef_InvokesLambdaWithCaptures()
{
    // Arrange
    int a = 10, b = 20, c = 30, d = 40;

    // Act
    const int result = CallTwice([&](int x) { return a + b + c + d + x; });

    // Assert
    TEST_ASSERT_EQUAL(203, result);
}

void FunctionRef_MutatesCapturedState()
{
    // Arrange
    size_t total = 0;
    auto count = [&](std::string_view s) { total += s.size(); return true; };
    FunctionRef<bool(std::string_view)> ref = count;

    // Act
    ref("abc");
    ref("de");

    // Assert
    TEST_ASSERT_EQUAL(5, total);
}

void FunctionRef_LargeCapture_DoesNotAllocate()
{
    // Arrange
    int a = 1, b = 2, c = 3, d = 4, e = 5, f = 6;
    const long before = g_allocations;

    // Act
    CallTwice([&, a, b, c, d, e, f](int x) { return a + b + c + d + e + f + x; });

    // Assert
    TEST_ASSERT_EQUAL(before, g_allocations);
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(FunctionRef_InvokesLambdaWithCaptures);
    RUN_TEST(FunctionRef_MutatesCapturedState);
    RUN_TEST(FunctionRef_LargeCapture_DoesNotAllocate);

    return UNITY_END();
}
