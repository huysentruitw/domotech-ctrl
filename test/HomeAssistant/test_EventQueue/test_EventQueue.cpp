#include <unity.h>

#include <EventQueue.h>

#include <cstdio>

void setUp(void)
{
}

void tearDown(void)
{
}

static BridgeEvent MakeEvent(int number)
{
    BridgeEvent event{};
    event.Type = BridgeEvent::Type::PublishState;
    event.PayloadLength = snprintf(event.Payload, sizeof(event.Payload), "%d", number);
    return event;
}

static int NumberOf(const BridgeEvent& event)
{
    int number = -1;
    sscanf(event.Payload, "%d", &number);
    return number;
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

    RUN_TEST(EventQueue_TryPop_Empty_ReturnsFalse);
    RUN_TEST(EventQueue_PushAndPop_KeepsOrder);
    RUN_TEST(EventQueue_Push_Full_GrowsAndKeepsEveryEvent);
    RUN_TEST(EventQueue_Push_FullAndWrappedAround_GrowsInOrder);
    RUN_TEST(EventQueue_PushAndPopRepeatedly_DoesNotGrow);

    return UNITY_END();
}
