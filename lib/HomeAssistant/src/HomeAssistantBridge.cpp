#include "HomeAssistantBridge.h"

#include "Devices/BinarySensorDevice.h"
#include "Devices/ClimateDevice.h"
#include "Devices/CoverDevice.h"
#include "Devices/DimmableLightDevice.h"
#include "Devices/LightDevice.h"
#include "Devices/SwitchDevice.h"
#include "Devices/TemperatureSensorDevice.h"

#include <Filters/ClimateFilter.h>
#include <Filters/DigitalPassthroughFilter.h>
#include <Filters/DimmerFilter.h>
#include <Filters/LightFilter.h>
#include <Filters/ShutterFilter.h>
#include <Filters/SwitchFilter.h>
#include <Filters/TemperatureSensorFilter.h>
#include <PinFactory.h>

#ifndef NATIVE_BUILD
    #include "esp_log.h"
#else
    #define ESP_LOGI(...) {}
#endif

#define TAG "HA_BRIDGE"

void HomeAssistantBridge::Init(const char* uri, const char* username, const char* password, std::string_view firmwareVersion, IGraphAccess& graph) noexcept
{
    ESP_LOGI(TAG, "Init");
    m_eventBus = std::make_shared<EventBus>();
    m_mqttClient = std::make_shared<MqttClient>(uri, username, password, *m_eventBus, m_mqttStatus);
    m_processor = std::make_shared<Processor>(*m_mqttClient, *m_eventBus, graph);
    m_healthReporter = std::make_unique<HealthReporter>(*m_mqttClient, m_mqttStatus, firmwareVersion);
    m_filterAvailabilityReporter = std::make_unique<FilterAvailabilityReporter>(*m_mqttClient, m_mqttStatus);

    m_eventBus->Start(m_processor);
}

void HomeAssistantBridge::Connect() noexcept
{
    m_mqttClient->Connect();
}

void HomeAssistantBridge::ReportHealth(const ControllerHealth& health) noexcept
{
    m_healthReporter->Report(health);
}

void HomeAssistantBridge::ReportFilterAvailability(const std::map<std::string, bool>& availabilityByFilterId) noexcept
{
    m_filterAvailabilityReporter->Report(availabilityByFilterId);
}

bool HomeAssistantBridge::RegisterAsDevice(std::weak_ptr<Filter> filter) noexcept
{
    const auto filterPtr = filter.lock();
    if (!filterPtr)
        return false;

    const std::string& deviceId = filterPtr->GetId();
    ESP_LOGI(TAG, "RegisterAsDevice (Id: %.*s)", (int)deviceId.length(), deviceId.data());

    const auto filterType = filterPtr->GetType();
    if (filterType == FilterType::Switch)
    {
        auto switchFilter = std::static_pointer_cast<SwitchFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<SwitchDevice>(deviceId, switchFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::Light)
    {
        auto lightFilter = std::static_pointer_cast<LightFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<LightDevice>(deviceId, lightFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::Dimmer)
    {
        auto dimmerFilter = std::static_pointer_cast<DimmerFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<DimmableLightDevice>(deviceId, dimmerFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::Shutter)
    {
        auto shutterFilter = std::static_pointer_cast<ShutterFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<CoverDevice>(deviceId, shutterFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::Climate)
    {
        auto climateFilter = std::static_pointer_cast<ClimateFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<ClimateDevice>(deviceId, climateFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::DigitalPassthrough)
    {
        auto digitalPassthroughFilter = std::static_pointer_cast<DigitalPassthroughFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<BinarySensorDevice>(deviceId, digitalPassthroughFilter, m_eventBus));
        return true;
    }

    if (filterType == FilterType::TemperatureSensor)
    {
        auto temperatureSensorFilter = std::static_pointer_cast<TemperatureSensorFilter>(filterPtr);
        m_processor->RegisterDevice(std::make_shared<TemperatureSensorDevice>(deviceId, temperatureSensorFilter, m_eventBus));
        return true;
    }

    return false;
}

bool HomeAssistantBridge::UnregisterAsDevice(std::weak_ptr<Filter> filter) noexcept
{
    const auto filterPtr = filter.lock();
    if (!filterPtr)
        return false;

    const std::string& deviceId = filterPtr->GetId();
    ESP_LOGI(TAG, "UnregisterAsDevice (Id: %.*s)", (int)deviceId.length(), deviceId.data());
    m_processor->UnregisterDevice(deviceId);
    return true;
}
