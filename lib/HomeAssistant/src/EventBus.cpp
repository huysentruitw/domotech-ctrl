#ifndef NATIVE_BUILD

#include "EventBus.h"
#include "Processor.h"

#include <LockGuard.h>

#include "esp_log.h"

#define TAG "HA_LOOP"

EventBus::EventBus() noexcept
    : m_events(20)
{
}

EventBus::~EventBus() noexcept
{
    BridgeEvent event{};
    event.Type = BridgeEvent::Type::Shutdown;
    EnqueueEvent(event);
    vTaskDelay(pdMS_TO_TICKS(10));
}

void EventBus::Start(std::shared_ptr<IEventProcessor> eventProcessor) noexcept
{
    m_eventProcessor = eventProcessor;
    xTaskCreate(&EventBus::TaskEntry, TAG, 4096, this, 5, &m_task);
}

void EventBus::EnqueueEvent(const BridgeEvent& event) noexcept
{
    ESP_LOGI(TAG, "EnqueueEvent (Type: %d)", (int)event.Type);

    TaskHandle_t task;
    {
        LockGuard guard(m_syncRoot);
        m_events.Push(event);
        task = m_task;
    }

    if (task)
        xTaskNotifyGive(task);
}

bool EventBus::TryDequeueEvent(BridgeEvent& event) noexcept
{
    LockGuard guard(m_syncRoot);
    return m_events.TryPop(event);
}

void EventBus::TaskEntry(void* arg) noexcept
{
    static_cast<EventBus*>(arg)->Task();

    vTaskDelete(NULL);
}

void EventBus::Task() noexcept
{
    BridgeEvent event{};

    ESP_LOGI(TAG, "Started");
    while (true)
    {
        while (TryDequeueEvent(event))
        {
            if (auto eventProcessor = m_eventProcessor.lock())
                eventProcessor->Process(event);

            if (event.Type == BridgeEvent::Type::Shutdown)
            {
                ESP_LOGI(TAG, "Shutdown");
                return;
            }
        }

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}

#endif
