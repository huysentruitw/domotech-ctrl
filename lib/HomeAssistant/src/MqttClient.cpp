#ifndef NATIVE_BUILD

#include "MqttClient.h"
#include "Availability.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_tls_errors.h"

#define TAG "HA_CLIENT"

static const char* ToString(esp_mqtt_event_id_t id) noexcept; // forward declaration

static uint32_t UptimeSeconds() noexcept
{
    return (uint32_t)(esp_timer_get_time() / 1000000);
}

static MqttError ToMqttError(esp_err_t tlsError) noexcept
{
    switch (tlsError)
    {
        case ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME: return MqttError::HostNotFound;
        case ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST:  return MqttError::ConnectionFailed;
        case ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT:      return MqttError::Timeout;
        default:                                      return MqttError::Network;
    }
}

MqttClient::MqttClient(const char* uri, const char* username, const char* password, IEventBus& eventBus, MqttStatus& status) noexcept
    : m_eventBus(eventBus)
    , m_status(status)
{
    esp_mqtt_client_config_t config = {};
    config.broker.address.uri = uri;
    config.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    config.credentials.username = username;
    config.credentials.authentication.password = password;
    // The broker publishes the last will after 1.5x this without a packet, so HA sees the controller offline within ~45 s
    config.session.keepalive = 30;
    config.session.last_will.topic = Availability::Topic;
    config.session.last_will.msg = Availability::Offline;
    config.session.last_will.qos = 1;
    config.session.last_will.retain = true;

    m_client = esp_mqtt_client_init(&config);
    esp_mqtt_client_register_event(m_client, MQTT_EVENT_ANY, &MqttClient::EventHandler, this);
}

MqttClient::~MqttClient() noexcept
{
    if (m_client)
    {
        esp_mqtt_client_stop(m_client);
        esp_mqtt_client_destroy(m_client);
        m_client = nullptr;
    }
}

void MqttClient::Connect() const noexcept
{
    if (esp_mqtt_client_start(m_client) == ESP_OK)
    {
        m_status.OnStarted(UptimeSeconds());
        ESP_LOGI(TAG, "Started");
    }
    else
    {
        ESP_LOGE(TAG, "Failed to connect");
    }
}

void MqttClient::Subscribe(const char* topic) const noexcept
{
    ESP_LOGI(TAG, "Subscribe to %s", topic);
    esp_mqtt_client_subscribe(m_client, topic, 1);
}

void MqttClient::Publish(const char* topic, const char* payload, bool retain) const noexcept
{
    ESP_LOGD(TAG, "Publish to %s (Retain: %s)", topic, retain ? "true" : "false");
    esp_mqtt_client_publish(m_client, topic, payload, 0, 1, retain);
}

void MqttClient::EventHandler(void* args, esp_event_base_t base, int32_t eventId, void* data) noexcept
{
    static_cast<MqttClient*>(args)->ForwardEvent(static_cast<esp_mqtt_event_handle_t>(data));
}

void MqttClient::ForwardEvent(esp_mqtt_event_handle_t handle) noexcept
{
    const bool frequent = handle->event_id == MQTT_EVENT_DATA || handle->event_id == MQTT_EVENT_PUBLISHED;
    ESP_LOG_LEVEL_LOCAL(frequent ? ESP_LOG_DEBUG : ESP_LOG_INFO, TAG, "Event %s", ToString(handle->event_id));

    switch (static_cast<int>(handle->event_id))
    {
        case MQTT_EVENT_CONNECTED:
            m_status.OnConnected(UptimeSeconds());
            m_eventBus.EnqueueEvent(BridgeEvent::MqttConnected());
            break;

        case MQTT_EVENT_DISCONNECTED:
            m_status.OnDisconnected(UptimeSeconds());
            break;

        case MQTT_EVENT_ERROR:
            if (handle->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
                m_status.OnConnectionRefused((uint8_t)handle->error_handle->connect_return_code);
            else if (handle->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
                m_status.OnError(ToMqttError(handle->error_handle->esp_tls_last_esp_err));
            break;

        case MQTT_EVENT_DATA:
            if (auto event = BridgeEvent::MqttData(std::string_view(handle->topic, handle->topic_len), std::string_view(handle->data, handle->data_len), handle->retain))
                m_eventBus.EnqueueEvent(*event);
            else
                ESP_LOGW(TAG, "Ignoring MQTT message with oversized topic or payload");
            break;
    }
}

static const char* ToString(esp_mqtt_event_id_t id) noexcept
{
    switch (id)
    {
        case MQTT_EVENT_ANY:             return "MQTT_EVENT_ANY";
        case MQTT_EVENT_ERROR:           return "MQTT_EVENT_ERROR";
        case MQTT_EVENT_CONNECTED:       return "MQTT_EVENT_CONNECTED";
        case MQTT_EVENT_DISCONNECTED:    return "MQTT_EVENT_DISCONNECTED";
        case MQTT_EVENT_SUBSCRIBED:      return "MQTT_EVENT_SUBSCRIBED";
        case MQTT_EVENT_UNSUBSCRIBED:    return "MQTT_EVENT_UNSUBSCRIBED";
        case MQTT_EVENT_PUBLISHED:       return "MQTT_EVENT_PUBLISHED";
        case MQTT_EVENT_DATA:            return "MQTT_EVENT_DATA";
        case MQTT_EVENT_BEFORE_CONNECT:  return "MQTT_EVENT_BEFORE_CONNECT";
        case MQTT_EVENT_DELETED:         return "MQTT_EVENT_DELETED";
        case MQTT_USER_EVENT:            return "MQTT_USER_EVENT";
        default:                         return "UNKNOWN_MQTT_EVENT";
    }
}

#endif /* NATIVE_BUILD */
