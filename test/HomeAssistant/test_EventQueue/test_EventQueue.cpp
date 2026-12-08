#include <unity.h>

#include <EventQueue.h>

#include <string>

void setUp(void)
{
}

void tearDown(void)
{
}

static BridgeEvent MakeEvent(int number)
{
    return BridgeEvent::PublishState(std::to_string(number));
}

static int NumberOf(const BridgeEvent& event)
{
    return std::stoi(std::string(event.GetDeviceId()));
}

void EventQueue_Contains_FindsOnlyQueuedEvents()
{
    // Arrange
    EventQueue queue(4);
    queue.Push(MakeEvent(1));
    queue.Push(MakeEvent(2));

    // Act & Assert
    TEST_ASSERT_TRUE(queue.Contains(MakeEvent(1)));
    TEST_ASSERT_TRUE(queue.Contains(MakeEvent(2)));
    TEST_ASSERT_FALSE(queue.Contains(MakeEvent(3)));
    TEST_ASSERT_FALSE(queue.Contains(BridgeEvent::UnregisterDevice("1")));
}

void EventQueue_Contains_AfterPop_IsFalse()
{
    // Arrange
    EventQueue queue(4);
    BridgeEvent event{};
    queue.Push(MakeEvent(1));
    queue.TryPop(event);

    // Act & Assert
    TEST_ASSERT_FALSE(queue.Contains(MakeEvent(1)));
}

void EventQueue_TryPop_Empty_ReturnsFalse()
{
    // Arrange
    EventQueue queue(4);
    BridgeEvent event{};

    // Act & Assert
    TEST_ASSERT_FALSE(queue.TryPop(event));
}

void EventQueue_PushAndPop_KeepsOrder()
{
    // Arrange
    EventQueue queue(4);
    queue.Push(MakeEvent(1));
    queue.Push(MakeEvent(2));
    queue.Push(MakeEvent(3));
    BridgeEvent event{};

    // Act & Assert
    TEST_ASSERT_TRUE(queue.TryPop(event));
    TEST_ASSERT_EQUAL(1, NumberOf(event));
    TEST_ASSERT_TRUE(queue.TryPop(event));
    TEST_ASSERT_EQUAL(2, NumberOf(event));
    TEST_ASSERT_TRUE(queue.TryPop(event));
    TEST_ASSERT_EQUAL(3, NumberOf(event));
    TEST_ASSERT_FALSE(queue.TryPop(event));
}

void EventQueue_Push_Full_GrowsAndKeepsEveryEvent()
{
    // Arrange
    EventQueue queue(2);

    // Act
    for (int i = 0; i < 100; i++)
        queue.Push(MakeEvent(i));

    // Assert
    TEST_ASSERT_EQUAL(100, queue.Count());
    TEST_ASSERT_TRUE(queue.Capacity() >= 100);

    BridgeEvent event{};
    for (int i = 0; i < 100; i++)
    {
        TEST_ASSERT_TRUE(queue.TryPop(event));
        TEST_ASSERT_EQUAL(i, NumberOf(event));
    }
    TEST_ASSERT_FALSE(queue.TryPop(event));
}

void EventQueue_Push_FullAndWrappedAround_GrowsInOrder()
{
    // Arrange
    EventQueue queue(4);
    BridgeEvent event{};
    queue.Push(MakeEvent(0));
    queue.Push(MakeEvent(1));
    queue.Push(MakeEvent(2));
    queue.TryPop(event);
    queue.TryPop(event);
    queue.Push(MakeEvent(3));
    queue.Push(MakeEvent(4));
    queue.Push(MakeEvent(5));

    // Act
    queue.Push(MakeEvent(6));

    // Assert
    TEST_ASSERT_EQUAL(8, queue.Capacity());
    for (int i = 2; i <= 6; i++)
    {
        TEST_ASSERT_TRUE(queue.TryPop(event));
        TEST_ASSERT_EQUAL(i, NumberOf(event));
    }
    TEST_ASSERT_FALSE(queue.TryPop(event));
}

void EventQueue_PushAndPopRepeatedly_DoesNotGrow()
{
    // Arrange
    EventQueue queue(4);
    BridgeEvent event{};

    // Act
    for (int i = 0; i < 1000; i++)
    {
        queue.Push(MakeEvent(i));
        queue.Push(MakeEvent(i));
        queue.TryPop(event);
        queue.TryPop(event);
    }

    // Assert
    TEST_ASSERT_EQUAL(4, queue.Capacity());
    TEST_ASSERT_EQUAL(0, queue.Count());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(EventQueue_Contains_FindsOnlyQueuedEvents);
    RUN_TEST(EventQueue_Contains_AfterPop_IsFalse);
    RUN_TEST(EventQueue_TryPop_Empty_ReturnsFalse);
    RUN_TEST(EventQueue_PushAndPop_KeepsOrder);
    RUN_TEST(EventQueue_Push_Full_GrowsAndKeepsEveryEvent);
    RUN_TEST(EventQueue_Push_FullAndWrappedAround_GrowsInOrder);
    RUN_TEST(EventQueue_PushAndPopRepeatedly_DoesNotGrow);

    return UNITY_END();
}
