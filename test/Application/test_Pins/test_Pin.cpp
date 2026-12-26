#include <cstdlib>
#include <memory>
#include <new>
#include <string>

#include <unity.h>

#include <IPinObserver.h>
#include <Pin.h>
#include <PinFactory.h>

// Count live heap allocations so tests can detect memory that is kept alive
static long g_liveAllocations = 0;

void* operator new(std::size_t size)
{
    g_liveAllocations++;
    if (void* p = std::malloc(size ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept
{
    if (p)
    {
        g_liveAllocations--;
        std::free(p);
    }
}

void operator delete(void* p, std::size_t) noexcept
{
    operator delete(p);
}

void setUp(void)
{
    // Setup for each test
}

void tearDown(void)
{
    // Clean up after each test
}

// Callback function for testing InputPin
class StateObserver : public IPinObserver
{
public:
    int g_callbackCounter = 0;
    DigitalValue g_lastState = DigitalValue(false);

    void OnPinStateChanged(const Pin& pin) noexcept override
    {
        g_callbackCounter++;
        g_lastState = pin.GetStateAs<DigitalValue>();        
    }
};

void InputPin_InitialState()
{
    // Arrange & Act
    StateObserver observer;
    auto pin = PinFactory::CreateInputPin<DigitalValue>(&observer, DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), pin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(0, observer.g_callbackCounter); // Constructor shouldn't trigger callback
    TEST_ASSERT_FALSE(pin->IsConnected());
}

void InputPin_StateChange_TriggersCallback()
{
    // Arrange
    StateObserver observer;
    auto pin = PinFactory::CreateInputPin<DigitalValue>(&observer);
    
    // Act
    pin->SetState(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), pin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter);
    TEST_ASSERT_TRUE(observer.g_lastState);
    
    // Act again - same state should not trigger callback
    pin->SetState(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter); // No additional callback
}

void OutputPin_InitialState()
{
    // Arrange & Act
    auto pin = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), pin->GetStateAs<DigitalValue>());
    TEST_ASSERT_FALSE(pin->IsConnected());
}

void OutputPin_StateChange()
{
    // Arrange
    auto pin = PinFactory::CreateOutputPin<DigitalValue>();
    
    // Act
    pin->SetState(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), pin->GetStateAs<DigitalValue>());
}

void PinConnection_PropagatesInitialState()
{
    // Arrange
    StateObserver observer;
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>(&observer);
    
    // Act
    bool result = Pin::Connect(inputPin, outputPin);
    
    // Assert
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(DigitalValue(true), inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter);
}

void PinConnection_PropagatesStateChanges()
{
    // Arrange
    StateObserver observer;
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>(&observer);
    Pin::Connect(inputPin, outputPin);
    observer.g_callbackCounter = 0; // Reset after connection
    
    // Act
    outputPin->SetState(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter);
    TEST_ASSERT_EQUAL(DigitalValue(true), observer.g_lastState);
}

void PinConnection_OneOutputToMultipleInputs_AllInputsReceiveState()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    
    StateObserver observer1;
    auto inputPin1 = PinFactory::CreateInputPin<DigitalValue>(&observer1);

    StateObserver observer2;
    auto inputPin2 = PinFactory::CreateInputPin<DigitalValue>(&observer2);
    
    // Act
    Pin::Connect(inputPin1, outputPin);
    Pin::Connect(inputPin2, outputPin);
    observer1.g_callbackCounter = observer2.g_callbackCounter = 0; // Reset after connections
    
    outputPin->SetState(DigitalValue(true));
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(true), inputPin1->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(DigitalValue(true), inputPin2->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, observer1.g_callbackCounter);
    TEST_ASSERT_EQUAL(1, observer2.g_callbackCounter);
    TEST_ASSERT_EQUAL(DigitalValue(true), observer1.g_lastState);
    TEST_ASSERT_EQUAL(DigitalValue(true), observer2.g_lastState);
}

void PinConnection_Disconnect_InputResetsToDefaultState()
{
    // Arrange
    StateObserver observer;
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>(&observer, DigitalValue(false));
    Pin::Connect(inputPin, outputPin);
    observer.g_callbackCounter = 0; // Reset after connection
    
    // Act
    Pin::Disconnect(inputPin, outputPin);
    outputPin->SetState(false); // Change state after disconnect
    
    // Assert
    TEST_ASSERT_EQUAL(DigitalValue(false), inputPin->GetStateAs<DigitalValue>()); // Input should have reset to default state (false)
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter); // Callback triggered by disconnect
}

void PinConnection_ExpiredOutputPin()
{
    // Arrange
    StateObserver observer;    
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>(&observer);
    
    // Act
    bool result;
    {
        auto tempOutputPin = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
        result = Pin::Connect(inputPin, tempOutputPin);
        observer.g_callbackCounter = 0; // Reset after connection
    } // tempOutputPin goes out of scope here
    
    // Assert
    TEST_ASSERT_TRUE(result); // Connection was successful
    TEST_ASSERT_EQUAL(DigitalValue(false), inputPin->GetStateAs<DigitalValue>()); // Input state back to default
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter); // Callback triggered by connection
}

void PinConnection_ExpiredInputPin()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    
    // Act
    {
        StateObserver observer;
        auto tempInputPin = PinFactory::CreateInputPin<DigitalValue>(&observer);
        Pin::Connect(tempInputPin, outputPin);
    } // tempInputPin goes out of scope here
    
    // Clean up expired weak pointers by triggering a state change
    outputPin->SetState(DigitalValue(true));
    
    // There's no explicit assertion here since we're mainly testing that
    // the code doesn't crash when handling expired weak pointers
    TEST_ASSERT_TRUE(true);
}

void DimmerInput_FollowsTheHighestPercentage()
{
    // Arrange
    auto outputPin1 = PinFactory::CreateOutputPin<DimmerControlValue>(DimmerControlValue(80, 0));
    auto outputPin2 = PinFactory::CreateOutputPin<DimmerControlValue>(DimmerControlValue(30, 5));
    auto inputPin = PinFactory::CreateInputPin<DimmerControlValue>();
    TEST_ASSERT_TRUE(Pin::Connect(inputPin, outputPin1));
    TEST_ASSERT_TRUE(Pin::Connect(inputPin, outputPin2));

    // Act & Assert
    TEST_ASSERT_TRUE(DimmerControlValue(80, 0) == inputPin->GetStateAs<DimmerControlValue>());

    outputPin1->SetState(DimmerControlValue(20, 0));
    TEST_ASSERT_TRUE(DimmerControlValue(30, 5) == inputPin->GetStateAs<DimmerControlValue>());
}

void DimmerInput_SwitchedOff_KeepsTheFadeTime()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DimmerControlValue>(DimmerControlValue(80, 0));
    auto inputPin = PinFactory::CreateInputPin<DimmerControlValue>();
    Pin::Connect(inputPin, outputPin);

    // Act
    outputPin->SetState(DimmerControlValue(0, 2));

    // Assert
    TEST_ASSERT_TRUE(DimmerControlValue(0, 2) == inputPin->GetStateAs<DimmerControlValue>());
}

void TemperatureInput_FollowsTheHighestKnownTemperature()
{
    // Arrange
    auto outputPin1 = PinFactory::CreateOutputPin<TemperatureValue>();
    auto outputPin2 = PinFactory::CreateOutputPin<TemperatureValue>(TemperatureValue(-5.0f));
    auto inputPin = PinFactory::CreateInputPin<TemperatureValue>();
    Pin::Connect(inputPin, outputPin1);
    Pin::Connect(inputPin, outputPin2);

    // Act & Assert: unknown is lower than any temperature, also below zero
    TEST_ASSERT_TRUE(TemperatureValue(-5.0f) == inputPin->GetStateAs<TemperatureValue>());

    outputPin1->SetState(TemperatureValue(-3.0f));
    TEST_ASSERT_TRUE(TemperatureValue(-3.0f) == inputPin->GetStateAs<TemperatureValue>());

    outputPin1->SetState(TemperatureValue());
    outputPin2->SetState(TemperatureValue());
    TEST_ASSERT_FALSE(inputPin->GetStateAs<TemperatureValue>().IsKnown());
}

void PinConnection_SwappedPins_Fails()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();

    // Act & Assert
    TEST_ASSERT_FALSE(Pin::Connect(outputPin, inputPin));
    TEST_ASSERT_FALSE(inputPin->IsConnected());

    Pin::Connect(inputPin, outputPin);
    TEST_ASSERT_FALSE(Pin::Disconnect(outputPin, inputPin));
    TEST_ASSERT_TRUE(inputPin->IsConnected());
    TEST_ASSERT_TRUE(outputPin->IsConnected());
}

void PinConnection_IsConnectedTrue()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();

    // Act
    Pin::Connect(inputPin, outputPin);

    // Assert
    TEST_ASSERT_TRUE(inputPin->IsConnected());
    TEST_ASSERT_TRUE(outputPin->IsConnected());
}

void PinConnection_Disconnect_IsConnectedFalse()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(inputPin, outputPin);

    // Act
    Pin::Disconnect(inputPin, outputPin);    

    // Assert
    TEST_ASSERT_FALSE(inputPin->IsConnected());
    TEST_ASSERT_FALSE(outputPin->IsConnected());
}

void PinConnection_ExpiredConnection_IsConnectedFalse()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();

    // Act
    {
        auto tempOutputPin = PinFactory::CreateOutputPin<DigitalValue>();
        Pin::Connect(inputPin, tempOutputPin);
    } // tempOutputPin goes out of scope here

    // Assert
    TEST_ASSERT_FALSE(inputPin->IsConnected());
}

void PinConnection_DestroyedInputPin_ReleasesItsMemory()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    auto keepAlive = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(keepAlive, outputPin); // Ensures the output's connection list is already allocated

    const long before = g_liveAllocations;
    {
        auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
        Pin::Connect(inputPin, outputPin);
    } // Act: inputPin destroyed, output state never changes afterwards

    // Assert: the input pin's make_shared block must not be pinned by the output's weak_ptr
    TEST_ASSERT_EQUAL(before, g_liveAllocations);
}

void GetConnectedPins_Input_ReturnsItsOutput()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(inputPin, outputPin);

    // Act
    const auto connectedPins = inputPin->GetConnectedPins();

    // Assert
    TEST_ASSERT_EQUAL(1, connectedPins.size());
    TEST_ASSERT_TRUE(connectedPins[0].lock() == outputPin);
}

void GetConnectedPins_Output_ReturnsItsLiveInputs()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    auto inputPin1 = PinFactory::CreateInputPin<DigitalValue>();
    auto inputPin2 = PinFactory::CreateInputPin<DigitalValue>();
    Pin::Connect(inputPin1, outputPin);
    Pin::Connect(inputPin2, outputPin);
    {
        auto expiredInputPin = PinFactory::CreateInputPin<DigitalValue>();
        Pin::Connect(expiredInputPin, outputPin);
    }

    // Act
    const auto connectedPins = outputPin->GetConnectedPins();

    // Assert
    TEST_ASSERT_EQUAL(2, connectedPins.size());
    TEST_ASSERT_TRUE(connectedPins[0].lock() == inputPin1);
    TEST_ASSERT_TRUE(connectedPins[1].lock() == inputPin2);
}

void GetConnectedPins_Unconnected_ReturnsNothing()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>();
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();

    // Act & Assert
    TEST_ASSERT_EQUAL(0, inputPin->GetConnectedPins().size());
    TEST_ASSERT_EQUAL(0, outputPin->GetConnectedPins().size());
}

void SetName_KeepsItsOwnCopy()
{
    // Arrange
    auto pin = PinFactory::CreateInputPin<DigitalValue>();

    // Act: the source of the name changes before the name is read
    {
        std::string name = "A name long enough to live on the heap";
        pin->SetName(name);
        name.assign(name.size(), 'x');
    }

    // Assert
    TEST_ASSERT_EQUAL_STRING("A name long enough to live on the heap", std::string(pin->GetName()).c_str());
}

void DigitalInput_IsOnWhileAnyOutputIsOn()
{
    // Arrange
    StateObserver observer;
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle", &observer);
    auto outputPin1 = PinFactory::CreateOutputPin<DigitalValue>();
    auto outputPin2 = PinFactory::CreateOutputPin<DigitalValue>();
    TEST_ASSERT_TRUE(Pin::Connect(inputPin, outputPin1));
    TEST_ASSERT_TRUE(Pin::Connect(inputPin, outputPin2));

    // Act & Assert: overlapping presses are one press
    outputPin1->SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());
    outputPin2->SetState(DigitalValue(true));
    outputPin1->SetState(DigitalValue(false));
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, observer.g_callbackCounter);

    outputPin2->SetState(DigitalValue(false));
    TEST_ASSERT_FALSE(inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(2, observer.g_callbackCounter);
}

void DigitalInput_ConnectOutputThatIsOff_StaysOn()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    auto outputPin1 = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    auto outputPin2 = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(inputPin, outputPin1);

    // Act
    Pin::Connect(inputPin, outputPin2);

    // Assert
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());
}

void DigitalInput_Disconnect_FollowsTheRemainingOutputs()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    auto outputPin1 = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    auto outputPin2 = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    Pin::Connect(inputPin, outputPin1);
    Pin::Connect(inputPin, outputPin2);

    // Act & Assert
    TEST_ASSERT_TRUE(Pin::Disconnect(inputPin, outputPin1));
    TEST_ASSERT_FALSE(outputPin1->IsConnected());
    TEST_ASSERT_TRUE(inputPin->IsConnected());
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());

    TEST_ASSERT_TRUE(Pin::Disconnect(inputPin, outputPin2));
    TEST_ASSERT_FALSE(inputPin->IsConnected());
    TEST_ASSERT_FALSE(inputPin->GetStateAs<DigitalValue>());
}

void DigitalInput_DestroyedOutput_FollowsTheRemainingOutputs()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    auto outputPin1 = PinFactory::CreateOutputPin<DigitalValue>();
    auto outputPin2 = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    Pin::Connect(inputPin, outputPin1);
    Pin::Connect(inputPin, outputPin2);

    // Act: a module is removed while its button is pressed
    outputPin2.reset();

    // Assert
    TEST_ASSERT_FALSE(inputPin->GetStateAs<DigitalValue>());
    TEST_ASSERT_EQUAL(1, inputPin->GetConnectedPins().size());
    outputPin1->SetState(DigitalValue(true));
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());
}

void DigitalInput_Destroyed_DisconnectsEveryOutput()
{
    // Arrange
    auto outputPin1 = PinFactory::CreateOutputPin<DigitalValue>();
    auto outputPin2 = PinFactory::CreateOutputPin<DigitalValue>();
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    Pin::Connect(inputPin, outputPin1);
    Pin::Connect(inputPin, outputPin2);

    // Act
    inputPin.reset();

    // Assert
    TEST_ASSERT_FALSE(outputPin1->IsConnected());
    TEST_ASSERT_FALSE(outputPin2->IsConnected());
}

void DigitalInput_SameOutputTwice_ConnectFails()
{
    // Arrange
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    Pin::Connect(inputPin, outputPin);

    // Act & Assert
    TEST_ASSERT_FALSE(Pin::Connect(inputPin, outputPin));
    TEST_ASSERT_EQUAL(1, inputPin->GetConnectedPins().size());
}

void DigitalInput_OtherValueType_ConnectFails()
{
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>("Toggle");
    auto outputPin = PinFactory::CreateOutputPin<DimmerControlValue>();

    TEST_ASSERT_FALSE(Pin::Connect(inputPin, outputPin));
    TEST_ASSERT_FALSE(inputPin->IsConnected());
}

void OutputPin_Resend_NotifiesTheInputsOnce()
{
    // Arrange
    class CountingObserver final : public IPinObserver
    {
    public:
        int Calls = 0;
        void OnPinStateChanged(const Pin&) noexcept override { Calls++; }
    } observer;
    auto inputPin = PinFactory::CreateInputPin<DigitalValue>(&observer);
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    auto otherOutputPin = PinFactory::CreateOutputPin<DigitalValue>(DigitalValue(true));
    Pin::Connect(inputPin, outputPin);
    Pin::Connect(inputPin, otherOutputPin);
    observer.Calls = 0;

    // Act
    outputPin->Resend();

    // Assert: The highest value still counts
    TEST_ASSERT_EQUAL(1, observer.Calls);
    TEST_ASSERT_TRUE(inputPin->GetStateAs<DigitalValue>());
}

void OutputPin_IsConfirmed_OnlyWhenEveryInputIs()
{
    // Arrange
    auto outputPin = PinFactory::CreateOutputPin<DigitalValue>();
    auto inputPin1 = PinFactory::CreateInputPin<DigitalValue>();
    auto inputPin2 = PinFactory::CreateInputPin<DigitalValue>();
    TEST_ASSERT_TRUE(outputPin->IsConfirmed());
    Pin::Connect(inputPin1, outputPin);
    Pin::Connect(inputPin2, outputPin);
    TEST_ASSERT_TRUE(outputPin->IsConfirmed());

    // Act & Assert
    inputPin2->SetConfirmed(false);
    TEST_ASSERT_FALSE(outputPin->IsConfirmed());

    inputPin2->SetConfirmed(true);
    TEST_ASSERT_TRUE(outputPin->IsConfirmed());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(SetName_KeepsItsOwnCopy);
    RUN_TEST(GetConnectedPins_Input_ReturnsItsOutput);
    RUN_TEST(GetConnectedPins_Output_ReturnsItsLiveInputs);
    RUN_TEST(GetConnectedPins_Unconnected_ReturnsNothing);
    RUN_TEST(InputPin_InitialState);
    RUN_TEST(InputPin_StateChange_TriggersCallback);
    RUN_TEST(OutputPin_InitialState);
    RUN_TEST(OutputPin_StateChange);
    RUN_TEST(OutputPin_Resend_NotifiesTheInputsOnce);
    RUN_TEST(PinConnection_PropagatesInitialState);
    RUN_TEST(PinConnection_PropagatesStateChanges);
    RUN_TEST(PinConnection_OneOutputToMultipleInputs_AllInputsReceiveState);
    RUN_TEST(PinConnection_Disconnect_InputResetsToDefaultState);
    RUN_TEST(PinConnection_ExpiredOutputPin);
    RUN_TEST(PinConnection_ExpiredInputPin);
    RUN_TEST(DimmerInput_FollowsTheHighestPercentage);
    RUN_TEST(DimmerInput_SwitchedOff_KeepsTheFadeTime);
    RUN_TEST(TemperatureInput_FollowsTheHighestKnownTemperature);
    RUN_TEST(PinConnection_SwappedPins_Fails);
    RUN_TEST(PinConnection_IsConnectedTrue);
    RUN_TEST(PinConnection_Disconnect_IsConnectedFalse);
    RUN_TEST(PinConnection_ExpiredConnection_IsConnectedFalse);
    RUN_TEST(PinConnection_DestroyedInputPin_ReleasesItsMemory);
    RUN_TEST(DigitalInput_IsOnWhileAnyOutputIsOn);
    RUN_TEST(DigitalInput_ConnectOutputThatIsOff_StaysOn);
    RUN_TEST(DigitalInput_Disconnect_FollowsTheRemainingOutputs);
    RUN_TEST(DigitalInput_DestroyedOutput_FollowsTheRemainingOutputs);
    RUN_TEST(DigitalInput_Destroyed_DisconnectsEveryOutput);
    RUN_TEST(DigitalInput_SameOutputTwice_ConnectFails);
    RUN_TEST(DigitalInput_OtherValueType_ConnectFails);
    RUN_TEST(OutputPin_IsConfirmed_OnlyWhenEveryInputIs);

    return UNITY_END();
}
