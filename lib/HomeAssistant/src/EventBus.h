#pragma once

#include "IEventBus.h"
#include "IEventProcessor.h"

#include <memory>

#ifndef NATIVE_BUILD

#include "EventQueue.h"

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
    bool IsQueued(const BridgeEvent& event) const noexcept override;

private:
    EventQueue m_queue;
    TaskHandle_t m_task = nullptr;
    std::weak_ptr<IEventProcessor> m_eventProcessor;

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
    bool IsQueued(const BridgeEvent& event) const noexcept { return false; };
};

#endif
