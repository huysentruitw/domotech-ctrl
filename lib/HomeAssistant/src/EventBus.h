#pragma once

#include "IEventBus.h"
#include "IEventProcessor.h"

#ifndef NATIVE_BUILD

#include "EventQueue.h"

#include <Lock.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

class EventBus final : public IEventBus
{
    friend class HomeAssistantBridge;

public:
    EventBus() noexcept;
    ~EventBus() noexcept;

    void Start(std::shared_ptr<IEventProcessor> eventProcessor) noexcept;

    void EnqueueEvent(const BridgeEvent& event) noexcept override;

private:
    const Lock m_syncRoot;
    EventQueue m_events;
    TaskHandle_t m_task = nullptr;
    std::weak_ptr<IEventProcessor> m_eventProcessor;

    bool TryDequeueEvent(BridgeEvent& event) noexcept;

    static void TaskEntry(void* arg) noexcept;
    void Task() noexcept;
};

#else

class EventBus final : public IEventBus
{
    friend class HomeAssistantBridge;

public:
    EventBus() noexcept {};
    ~EventBus() noexcept {};

    void Start(std::shared_ptr<IEventProcessor> eventProcessor) noexcept {};

    void EnqueueEvent(const BridgeEvent& event) noexcept {};
};

#endif
