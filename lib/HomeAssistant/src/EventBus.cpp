#ifndef NATIVE_BUILD

#include "EventBus.h"
#include "Processor.h"

#include "esp_log.h"

#define TAG "HA_LOOP"

// How long other tasks wait for room in the queue before dropping an event. Bounded so a
// producer holding a lock (e.g. the process task) can never deadlock against the event task.
#define ENQUEUE_TIMEOUT_MS 100

EventBus::EventBus() noexcept
{
    m_queue = xQueueCreate(20, sizeof(BridgeEvent));
}

EventBus::~EventBus() noexcept
{
    BridgeEvent event{};
    event.Type = BridgeEvent::Type::Shutdown;
    xQueueSend(m_queue, &event, 0);
    vTaskDelay(pdMS_TO_TICKS(10));

    vQueueDelete(m_queue);
    m_queue = nullptr;
}

void EventBus::Start(std::shared_ptr<IEventProcessor> eventProcessor) noexcept
{
    m_eventProcessor = eventProcessor;
    xTaskCreate(&EventBus::TaskEntry, TAG, 4096, this, 5, &m_task);
}

bool EventBus::EnqueueEvent(const BridgeEvent& event) noexcept
{
    ESP_LOGD(TAG, "EnqueueEvent (Type: %d)", (int)event.Type);

    if (xTaskGetCurrentTaskHandle() == m_task)
    {
        // Called from our own task (e.g. a command that changes a device state). We are the only
        // consumer, so waiting for room would deadlock: never block here.
        if (xQueueSend(m_queue, &event, 0) == pdTRUE)
            return true;

        // Publishing a state is self-contained, so handle it right away instead of losing it
        if (event.Type == BridgeEvent::Type::PublishState)
        {
            if (auto eventProcessor = m_eventProcessor.lock())
            {
                eventProcessor->Process(event);
                return true;
            }
        }

        ESP_LOGW(TAG, "Event queue full, dropping event (Type: %d)", (int)event.Type);
        return false;
    }

    if (xQueueSend(m_queue, &event, pdMS_TO_TICKS(ENQUEUE_TIMEOUT_MS)) == pdTRUE)
        return true;

    ESP_LOGW(TAG, "Event queue full, dropping event (Type: %d)", (int)event.Type);
    return false;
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
        xQueueReceive(m_queue, &event, portMAX_DELAY);

        if (auto eventProcessor = m_eventProcessor.lock())
            eventProcessor->Process(event);

        if (event.Type == BridgeEvent::Type::Shutdown)
        {
            ESP_LOGI(TAG, "Shutdown");
            break;
        }
    }
}

#endif
