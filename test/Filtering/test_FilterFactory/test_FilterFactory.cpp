#include <unity.h>

#include <FilterFactory.h>

void setUp(void)
{
}

void tearDown(void)
{
}

void FilterFactory_TryCreateFilter_CreatesEveryKnownFilterType()
{
    for (const auto type : FilterFactory::KnownFilterTypes)
    {
        // Act
        const auto filter = FilterFactory::TryCreateFilter(type, "id");

        // Assert
        TEST_ASSERT_NOT_NULL(filter.get());
        TEST_ASSERT_EQUAL(type, filter->GetType());
        TEST_ASSERT_EQUAL_STRING("id", filter->GetId().c_str());
    }
}

void FilterFactory_TryCreateFilterByTypeName_KnownName_CreatesFilter()
{
    // Act
    const auto filter = FilterFactory::TryCreateFilterByTypeName("Dimmer", "dimmer-1");

    // Assert
    TEST_ASSERT_NOT_NULL(filter.get());
    TEST_ASSERT_EQUAL(FilterType::Dimmer, filter->GetType());
    TEST_ASSERT_EQUAL_STRING("dimmer-1", filter->GetId().c_str());
}

void FilterFactory_TryCreateFilterByTypeName_UnknownName_ReturnsNull()
{
    // Act
    const auto filter = FilterFactory::TryCreateFilterByTypeName("Unknown", "id");

    // Assert
    TEST_ASSERT_NULL(filter.get());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(FilterFactory_TryCreateFilter_CreatesEveryKnownFilterType);
    RUN_TEST(FilterFactory_TryCreateFilterByTypeName_KnownName_CreatesFilter);
    RUN_TEST(FilterFactory_TryCreateFilterByTypeName_UnknownName_ReturnsNull);

    return UNITY_END();
}
