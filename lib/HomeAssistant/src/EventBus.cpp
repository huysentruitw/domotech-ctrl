#ifndef NATIVE_BUILD

#include "EventBus.h"
#include "Processor.h"

#include "esp_log.h"

#define TAG "HA_LOOP"

EventBus::EventBus() noexcept
    : m_queue(20)
{
}

EventBus::~EventBus() noexcept
{
    EnqueueEvent(BridgeEvent::Shutdown());
    vTaskDelay(pdMS_TO_TICKS(10));
}

void EventBus::Start(std::shared_ptr<IEventProcessor> eventProcessor) noexcept
{
    m_eventProcessor = eventProcessor;
    xTaskCreate(&EventBus::TaskEntry, TAG, 6144, this, 5, &m_task);
}

void EventBus::EnqueueEvent(const BridgeEvent& event) noexcept
{
    ESP_LOGD(TAG, "EnqueueEvent (Type: %d)", (int)event.GetType());

    m_queue.Push(event);

    if (m_task)
        xTaskNotifyGive(m_task);
}

bool EventBus::IsQueued(const BridgeEvent& event) const noexcept
{
    return m_queue.Contains(event);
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
        while (m_queue.TryPop(event))
        {
            if (auto eventProcessor = m_eventProcessor.lock())
                eventProcessor->Process(event);

            if (event.GetType() == BridgeEvent::Type::Shutdown)
            {
                ESP_LOGI(TAG, "Shutdown");
                return;
            }
        }

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}

#endif
