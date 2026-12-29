#include "WebServer.h"

#include <FirmwareUpdate.h>
#include <FormDecoder.h>
#include <IniReader.h>
#include <KnownFiltersWriter.h>
#include <NumberUtilities.h>
#include <PinNames.h>

#include "KeyVault.h"
#include "LastRestart.h"
#include "OtaFirmwareWriter.h"

#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <vector>

constexpr size_t FirmwareChunkSize = 4096;
constexpr int MaxConsecutiveReceiveTimeouts = 6;
constexpr uint64_t RestartDelayMicroseconds = 1000 * 1000;

struct WebServerContext
{
    std::string_view version;
    IStorage* storage;
    Manager* manager;
    SystemClock* systemClock;
    Wifi* wifi;
    const HomeAssistantBridge* homeAssistantBridge;
    ApiPassword* apiPassword;
    const ScanHistory* scanHistory;
};

static std::string ReadAuthorizationHeader(httpd_req_t *req)
{
    const size_t length = httpd_req_get_hdr_value_len(req, "Authorization");
    std::string value(length + 1, '\0');
    if (length == 0 || httpd_req_get_hdr_value_str(req, "Authorization", value.data(), value.size()) != ESP_OK)
        return {};

    value.resize(length);
    return value;
}

template <esp_err_t (*Handler)(httpd_req_t *req)>
esp_err_t RequirePassword(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    if (!context->apiPassword->Authorizes(ReadAuthorizationHeader(req)))
    {
        httpd_resp_set_hdr(req, "Connection", "close");
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Missing or wrong password");
        return ESP_FAIL;
    }

    return Handler(req);
}

esp_err_t index_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;

    char response[384];
    size_t length = 0;

    auto append = [&](int written)
    {
        if (written > 0)
            length = std::min(length + (size_t)written, sizeof(response) - 1);
    };

    append(snprintf(response, sizeof(response),
        "Domotech CTRL\n\nVersion: %.*s\nPartition: %s\nFree memory: %u bytes\nFree PSRAM: %u bytes\n",
        (int)context->version.length(), context->version.data(),
        esp_ota_get_running_partition()->label,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

    if (const auto rssi = context->wifi->TryGetRssi())
    {
        append(snprintf(response + length, sizeof(response) - length,
            "Wifi RSSI: %ddBm, quality: %d%%\n", (int)*rssi, (int)Wifi::RssiToQuality(*rssi)));
    }

    append(snprintf(response + length, sizeof(response) - length, "MQTT: "));
    length += context->homeAssistantBridge->GetMqttStatus().Describe(
        (uint32_t)(esp_timer_get_time() / 1000000), response + length, sizeof(response) - length);
    append(snprintf(response + length, sizeof(response) - length, "\n"));

    append(snprintf(response + length, sizeof(response) - length, "API password: %s\n",
        context->apiPassword->IsSet() ? "set" : "not set"));

    append(snprintf(response + length, sizeof(response) - length, "Current time: "));
    length += context->systemClock->WriteCurrentTime(response + length, sizeof(response) - length);

    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_send(req, response, length);
    return ESP_OK;
}

esp_err_t known_filters_handler(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    const bool sent = KnownFiltersWriter::Write([&](std::string_view chunk)
    {
        return httpd_resp_send_chunk(req, chunk.data(), chunk.size()) == ESP_OK;
    });

    httpd_resp_send_chunk(req, nullptr, 0);
    return sent ? ESP_OK : ESP_FAIL;
}

esp_err_t configuration_detect_modules_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    const auto result = context->manager->DetectModules();
    char response[32];
    snprintf(response, sizeof(response), "Found %u new module(s)", (unsigned)result.NumberOfDetectedModules);
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

// Reads the `address` query parameter of a module; on failure, sends a 400 and returns nullopt
static std::optional<uint8_t> TryGetAddressFromQuery(httpd_req_t *req)
{
    char query[32];
    char addressText[8];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK
        || httpd_query_key_value(query, "address", addressText, sizeof(addressText)) != ESP_OK)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing address");
        return std::nullopt;
    }

    const auto address = NumberUtilities::ParseInt(addressText);
    if (!address || *address < 1 || *address > 127)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid address");
        return std::nullopt;
    }

    return (uint8_t)*address;
}

// Reads the `output` query parameter, the index of an output pin. Returns false when it is not a number that fits.
static bool TryGetOutputFromQuery(httpd_req_t *req, std::optional<uint8_t>& output)
{
    char query[32];
    char outputText[8];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK)
        return false;

    output = std::nullopt;
    const auto found = httpd_query_key_value(query, "output", outputText, sizeof(outputText));
    if (found == ESP_ERR_NOT_FOUND)
        return true;

    if (found != ESP_OK)
        return false;

    const auto value = NumberUtilities::ParseInt(outputText);
    if (!value || *value < 0 || *value > UINT8_MAX)
        return false;

    output = (uint8_t)*value;
    return true;
}

// Feeds the request body to the reader in chunks; on failure, sends a 400 and returns false
static bool FeedBody(httpd_req_t *req, IniReader& reader)
{
    char chunk[128];
    size_t remaining = req->content_len;
    while (remaining > 0)
    {
        const int received = httpd_req_recv(req, chunk, std::min(remaining, sizeof(chunk)));
        if (received == HTTPD_SOCK_ERR_TIMEOUT)
            continue;

        if (received <= 0)
        {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Failed to receive body");
            return false;
        }

        reader.Feed(chunk, received);
        remaining -= received;
    }

    reader.Finalize();
    return true;
}

esp_err_t configuration_forget_module_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    const auto address = TryGetAddressFromQuery(req);
    if (!address)
        return ESP_FAIL;

    if (!context->manager->ForgetModule(*address))
    {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unknown module");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Module forgotten");
    return ESP_OK;
}

// Sends the answer to a request that did not succeed
static esp_err_t SendIrCodeError(httpd_req_t *req, const IrCodeResult& result)
{
    switch (result.Status)
    {
        case IrCodeStatus::NoError:
        case IrCodeStatus::WaitingForCode:
            break;

        case IrCodeStatus::UnknownModule:
            httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unknown module");
            break;

        case IrCodeStatus::NoIrReceiver:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "This module has no IR receiver");
            break;

        case IrCodeStatus::UnknownCode:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "This output has no IR code");
            break;

        case IrCodeStatus::TooManyCodes:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "This module cannot learn more IR codes, forget one first");
            break;

        case IrCodeStatus::AlreadyLearned:
        {
            char message[64];
            snprintf(message, sizeof(message), "This IR code is already learned as output %u", (unsigned)result.Output);
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, message);
            break;
        }

        case IrCodeStatus::StillConnected:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "This IR code is still connected to a filter");
            break;

        case IrCodeStatus::FailedToStoreModules:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to update the modules file, the change is lost at the next restart");
            break;
    }

    return ESP_FAIL;
}

// To send again every second or so: the module stops learning a few seconds after the last request
esp_err_t configuration_learn_ir_code_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    const auto address = TryGetAddressFromQuery(req);
    if (!address)
        return ESP_FAIL;

    std::optional<uint8_t> output;
    if (!TryGetOutputFromQuery(req, output))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid output");
        return ESP_FAIL;
    }

    const auto result = context->manager->LearnIrCode(*address, output);

    char response[32];
    if (result.Status == IrCodeStatus::WaitingForCode)
        snprintf(response, sizeof(response), "Waiting for an IR code");
    else if (result.Status == IrCodeStatus::NoError)
        snprintf(response, sizeof(response), "Learned output %u", (unsigned)result.Output);
    else
        return SendIrCodeError(req, result);

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

esp_err_t configuration_forget_ir_code_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    const auto address = TryGetAddressFromQuery(req);
    if (!address)
        return ESP_FAIL;

    std::optional<uint8_t> output;
    if (!TryGetOutputFromQuery(req, output) || !output)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing or invalid output");
        return ESP_FAIL;
    }

    const auto status = context->manager->ForgetIrCode(*address, *output);
    if (status != IrCodeStatus::NoError)
        return SendIrCodeError(req, { .Status = status });

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "IR code forgotten");
    return ESP_OK;
}

// Reads the URL-encoded `id` query parameter, which httpd_query_key_value does not decode
static bool TryGetIdFromQuery(httpd_req_t *req, std::string& id)
{
    const size_t queryLength = httpd_req_get_url_query_len(req);
    std::string query(queryLength + 1, '\0');
    id.assign(queryLength + 1, '\0'); // Decoding never makes it longer
    if (queryLength == 0
        || httpd_req_get_url_query_str(req, query.data(), query.size()) != ESP_OK
        || !FormDecoder::TryGetValue(std::string_view(query.data(), queryLength), "id", id.data(), id.size())
        || id[0] == '\0')
    {
        return false;
    }

    id.resize(strlen(id.c_str()));
    return true;
}

esp_err_t configuration_modules_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    const bool sent = context->manager->DescribeModules([&](std::string_view chunk)
    {
        return httpd_resp_send_chunk(req, chunk.data(), chunk.size()) == ESP_OK;
    });

    httpd_resp_send_chunk(req, nullptr, 0);
    return sent ? ESP_OK : ESP_FAIL;
}

esp_err_t configuration_remove_filter_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    std::string id;
    if (!TryGetIdFromQuery(req, id))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing id");
        return ESP_FAIL;
    }

    switch (context->manager->RemoveFilter(id))
    {
        case RemoveFilterStatus::NoError:
            break;

        case RemoveFilterStatus::UnknownFilter:
            httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unknown filter");
            return ESP_FAIL;

        case RemoveFilterStatus::FailedToStoreFilters:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Filter removed, but failed to update the filters file");
            return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Filter removed");
    return ESP_OK;
}

esp_err_t configuration_forget_everything_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    context->manager->ForgetEverything();
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Forgot all modules and filters");
    return ESP_OK;
}

static void SendCreateFilterError(httpd_req_t *req, const CreateFilterResult& result)
{
    const auto reason = DescribeCreateFilterStatus(result.Status);
    char message[96];
    if (result.FailedAtMappingIndex)
        snprintf(message, sizeof(message), "%.*s at mapping %u", (int)reason.length(), reason.data(), (unsigned)*result.FailedAtMappingIndex);
    else
        snprintf(message, sizeof(message), "%.*s", (int)reason.length(), reason.data());

    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, message);
}

esp_err_t configuration_create_filter_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    bool inFilterSection = false;
    size_t numberOfFilterSections = 0;
    std::string name;
    std::string type;
    std::string connections;
    std::string settings;
    std::string members;
    std::string schedule;

    IniReader reader;
    reader.OnSection([&](std::string_view section)
    {
        inFilterSection = (section == "Filter");
        if (inFilterSection)
            numberOfFilterSections++;
    });

    reader.OnKeyValue([&](std::string_view, std::string_view key, std::string_view value)
    {
        if (!inFilterSection || numberOfFilterSections != 1)
            return;

        if (key == "Name") name = value;
        else if (key == "Type") type = value;
        else if (key == "Connections") connections = value;
        else if (key == "Settings") settings = value;
        else if (key == "Members") members = value;
        else if (key == "Schedule") schedule = value;
    });

    if (!FeedBody(req, reader))
        return ESP_FAIL;

    if (numberOfFilterSections != 1)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Expected exactly one [Filter] section");
        return ESP_FAIL;
    }

    if (connections.empty())
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing connections");
        return ESP_FAIL;
    }

    const auto result = context->manager->CreateFilter(name, type, connections, settings, members, schedule);
    if (result.Status == CreateFilterStatus::FailedToStoreFilter)
    {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to update the filters file, the filter was not created");
        return ESP_FAIL;
    }

    if (result.Status != CreateFilterStatus::NoError)
    {
        SendCreateFilterError(req, result);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_send(req, result.Id.data(), result.Id.length());
    return ESP_OK;
}

// Body: a single [Filter] section like the create endpoint takes. Name, Type, Settings, Members and Schedule are optional
// and default to those of the filter being updated, and Type must be the same; Connections is required. All or nothing:
// on failure the filter stays as it was.
esp_err_t configuration_update_filter_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    std::string id;
    if (!TryGetIdFromQuery(req, id))
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing id");
        return ESP_FAIL;
    }

    bool inFilterSection = false;
    size_t numberOfFilterSections = 0;
    std::string name;
    std::string type;
    std::string connections;
    std::optional<std::string> settings;
    std::optional<std::string> members;
    std::optional<std::string> schedule;

    IniReader reader;
    reader.OnSection([&](std::string_view section)
    {
        inFilterSection = (section == "Filter");
        if (inFilterSection)
            numberOfFilterSections++;
    });

    reader.OnKeyValue([&](std::string_view, std::string_view key, std::string_view value)
    {
        if (!inFilterSection || numberOfFilterSections != 1)
            return;

        if (key == "Name") name = value;
        else if (key == "Type") type = value;
        else if (key == "Connections") connections = value;
        else if (key == "Settings") settings = std::string(value);
        else if (key == "Members") members = std::string(value);
        else if (key == "Schedule") schedule = std::string(value);
    });

    if (!FeedBody(req, reader))
        return ESP_FAIL;

    if (numberOfFilterSections != 1)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Expected exactly one [Filter] section");
        return ESP_FAIL;
    }

    if (connections.empty())
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing connections");
        return ESP_FAIL;
    }

    const auto result = context->manager->UpdateFilter(id, name, type, connections, settings, members, schedule);
    switch (result.Status)
    {
        case UpdateFilterStatus::NoError:
            break;

        case UpdateFilterStatus::UnknownFilter:
            httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unknown filter");
            return ESP_FAIL;

        case UpdateFilterStatus::TypeMismatch:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "The type of a filter cannot change");
            return ESP_FAIL;

        case UpdateFilterStatus::InvalidReplacement:
            SendCreateFilterError(req, result.Replacement);
            return ESP_FAIL;

        case UpdateFilterStatus::FailedToStoreFilter:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to update the filters file, the filter was left unchanged");
            return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Filter updated");
    return ESP_OK;
}

// Body: a single [Module] section naming the module ("Name=Fuse box") and its pins ("Input.0=Living", "Output.3=Hall");
// an empty value clears a name. "Settings=TemperatureOffset:-1.5" changes the settings of modules that have them. What is
// not listed stays as it is. All or nothing: on failure nothing changes.
esp_err_t configuration_update_module_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    const auto address = TryGetAddressFromQuery(req);
    if (!address)
        return ESP_FAIL;

    bool inModuleSection = false;
    size_t numberOfModuleSections = 0;
    std::optional<std::string> name;
    std::vector<PinNameUpdate> pinNames;
    std::string settings;
    std::vector<IrCodeUpdate> irCodes;
    std::string unknownKey;

    IniReader reader;
    reader.OnSection([&](std::string_view section)
    {
        inModuleSection = (section == "Module");
        if (inModuleSection)
            numberOfModuleSections++;
    });

    reader.OnKeyValue([&](std::string_view, std::string_view key, std::string_view value)
    {
        if (!inModuleSection || numberOfModuleSections != 1)
            return;

        if (const auto pinNameKey = TryParsePinNameKey(key))
            pinNames.push_back({ .Direction = pinNameKey->Direction, .Index = pinNameKey->Index, .Name = std::string(value) });
        else if (const auto irCodeOutput = TryParseIrCodeKey(key))
            irCodes.push_back({ .Output = *irCodeOutput, .Code = std::string(value) });
        else if (key == "Name")
            name = value;
        else if (key == "Settings")
            settings = value;
        else if (key != "Address" && key != "Id" && key != "Type" && unknownKey.empty())
            unknownKey = key;
    });

    if (!FeedBody(req, reader))
        return ESP_FAIL;

    if (numberOfModuleSections != 1)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Expected exactly one [Module] section");
        return ESP_FAIL;
    }

    if (!unknownKey.empty())
    {
        char message[64];
        snprintf(message, sizeof(message), "Unknown key %.32s", unknownKey.c_str());
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, message);
        return ESP_FAIL;
    }

    switch (context->manager->UpdateModule(*address, name, pinNames, settings, irCodes))
    {
        case UpdateModuleStatus::NoError:
            break;

        case UpdateModuleStatus::UnknownModule:
            httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Unknown module");
            return ESP_FAIL;

        case UpdateModuleStatus::PinIndexOutOfRange:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Pin index out of range");
            return ESP_FAIL;

        case UpdateModuleStatus::InvalidModuleName:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid module name: at most 32 characters, no commas, line breaks or surrounding spaces");
            return ESP_FAIL;

        case UpdateModuleStatus::InvalidPinName:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid pin name: at most 32 characters, no commas, line breaks or surrounding spaces");
            return ESP_FAIL;

        case UpdateModuleStatus::InvalidSettings:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid settings");
            return ESP_FAIL;

        case UpdateModuleStatus::NoIrReceiver:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "This module has no IR receiver");
            return ESP_FAIL;

        case UpdateModuleStatus::InvalidIrCode:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid IR code");
            return ESP_FAIL;

        case UpdateModuleStatus::DuplicateIrCode:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "An IR code is already learned as another output, forget that one first");
            return ESP_FAIL;

        case UpdateModuleStatus::FailedToStoreModules:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to update the modules file, the module was left unchanged");
            return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Module updated");
    return ESP_OK;
}

esp_err_t list_files_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;

    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    bool ok = context->storage->EnumerateFiles(
        [&](std::string_view fileName)
        {
            if (httpd_resp_send_chunk(req, fileName.data(), fileName.size()) != ESP_OK)
                return false;

            if (httpd_resp_send_chunk(req, "\n", 1) != ESP_OK)
                return false;

            return true;
        });

    httpd_resp_send_chunk(req, nullptr, 0);

    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t get_file_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    const char* fileName = req->uri + strlen("/files/");

    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "application/octet-stream");

    bool ok = context->storage->ReadFileInChunks(
        fileName,
        [&](const char* chunk, size_t chunkSize)
        {
            return httpd_resp_send_chunk(req, chunk, chunkSize) == ESP_OK;
        });

    httpd_resp_send_chunk(req, nullptr, 0);

    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t diagnostics_handler(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    const auto* context = (WebServerContext*)req->user_ctx;
    const std::string modules = "Modules not answering: " + context->manager->DescribeModulesNotAnswering() + "\n\n";
    if (httpd_resp_send_chunk(req, modules.data(), modules.size()) != ESP_OK)
        return ESP_FAIL;

    char line[160];
    int length = snprintf(line, sizeof(line), "Last restart: %s\n\n", DescribeLastRestart());
    if (httpd_resp_send_chunk(req, line, std::min(length, (int)sizeof(line) - 1)) != ESP_OK)
        return ESP_FAIL;

    // Internal RAM holds task stacks and DMA buffers and runs out first; PSRAM holds the rest (see sdkconfig.defaults)
    const struct { const char* name; uint32_t caps; } regions[] =
    {
        { "Internal RAM", MALLOC_CAP_INTERNAL },
        { "PSRAM", MALLOC_CAP_SPIRAM },
    };
    for (const auto& region : regions)
    {
        length = snprintf(line, sizeof(line),
            "%s free: %u bytes\n%s minimum free: %u bytes\n%s largest free block: %u bytes\n\n",
            region.name, (unsigned)heap_caps_get_free_size(region.caps),
            region.name, (unsigned)heap_caps_get_minimum_free_size(region.caps),
            region.name, (unsigned)heap_caps_get_largest_free_block(region.caps));
        if (httpd_resp_send_chunk(req, line, std::min(length, (int)sizeof(line) - 1)) != ESP_OK)
            return ESP_FAIL;
    }

    length = snprintf(line, sizeof(line), "%-16s %s\n", "Task", "Minimum free stack (bytes)");
    if (httpd_resp_send_chunk(req, line, std::min(length, (int)sizeof(line) - 1)) != ESP_OK)
        return ESP_FAIL;

    const UBaseType_t capacity = uxTaskGetNumberOfTasks() + 2; // Room for tasks created meanwhile
    std::unique_ptr<TaskStatus_t[]> tasks(new (std::nothrow) TaskStatus_t[capacity]);
    if (tasks)
    {
        const UBaseType_t count = uxTaskGetSystemState(tasks.get(), capacity, nullptr);
        for (UBaseType_t i = 0; i < count; i++)
        {
            // On ESP-IDF the stack high water mark is in bytes
            length = snprintf(line, sizeof(line), "%-16s %u\n", tasks[i].pcTaskName, (unsigned)tasks[i].usStackHighWaterMark);
            if (httpd_resp_send_chunk(req, line, std::min(length, (int)sizeof(line) - 1)) != ESP_OK)
                return ESP_FAIL;
        }
    }

    httpd_resp_send_chunk(req, nullptr, 0);
    return ESP_OK;
}

esp_err_t scanning_diagnostics_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    const std::string history = context->scanHistory->Describe();
    return httpd_resp_send(req, history.data(), history.size());
}

esp_err_t scanning_modules_diagnostics_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");

    const std::string modules = context->scanHistory->DescribeModules();
    return httpd_resp_send(req, modules.data(), modules.size());
}

// Body: the new password as is, at most ApiPassword::MaxLength printable ASCII characters without surrounding spaces.
// While no password is set anyone may set one; after that, changing it takes the current one like any other request.
esp_err_t password_handler(httpd_req_t *req)
{
    const auto* context = (WebServerContext*)req->user_ctx;
    httpd_resp_set_hdr(req, "Connection", "close");

    char invalidPasswordMessage[96];
    snprintf(invalidPasswordMessage, sizeof(invalidPasswordMessage),
        "Invalid password: 1 to %u printable ASCII characters, without surrounding spaces", (unsigned)ApiPassword::MaxLength);

    if (req->content_len > ApiPassword::MaxLength)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, invalidPasswordMessage);
        return ESP_FAIL;
    }

    std::string newPassword(req->content_len, '\0');
    size_t received = 0;
    while (received < newPassword.size())
    {
        const int result = httpd_req_recv(req, newPassword.data() + received, newPassword.size() - received);
        if (result == HTTPD_SOCK_ERR_TIMEOUT)
            continue;

        if (result <= 0)
        {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Failed to receive body");
            return ESP_FAIL;
        }

        received += result;
    }

    switch (context->apiPassword->Change(newPassword))
    {
        case ChangePasswordStatus::NoError:
            break;

        case ChangePasswordStatus::InvalidPassword:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, invalidPasswordMessage);
            return ESP_FAIL;

        case ChangePasswordStatus::FailedToHashPassword:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to hash the password, it was left unchanged");
            return ESP_FAIL;

        case ChangePasswordStatus::FailedToStorePassword:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to store the password, it was left unchanged");
            return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Password set");
    return ESP_OK;
}

static void SendFirmwareUpdateError(httpd_req_t *req, FirmwareUpdateStatus status, size_t capacity)
{
    switch (status)
    {
        case FirmwareUpdateStatus::NoError:
            break;

        case FirmwareUpdateStatus::EmptyImage:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing firmware image");
            break;

        case FirmwareUpdateStatus::ImageTooLarge:
        {
            char message[64];
            snprintf(message, sizeof(message), "Firmware image too large: at most %u bytes", (unsigned)capacity);
            httpd_resp_send_err(req, HTTPD_413_CONTENT_TOO_LARGE, message);
            break;
        }

        case FirmwareUpdateStatus::NotAnAppImage:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Not an ESP32 app image, pick firmware.bin");
            break;

        case FirmwareUpdateStatus::SizeMismatch:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "The firmware image is not as long as announced");
            break;

        case FirmwareUpdateStatus::InvalidImage:
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid firmware image: corrupt or not for this chip");
            break;

        case FirmwareUpdateStatus::NoUpdatePartition:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No partition to update, flash the OTA partition table over USB first");
            break;

        case FirmwareUpdateStatus::FailedToBegin:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to prepare the update partition");
            break;

        case FirmwareUpdateStatus::FailedToWrite:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to write the firmware");
            break;

        case FirmwareUpdateStatus::FailedToActivate:
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to boot from the new firmware");
            break;
    }
}

static void RestartShortly()
{
    const esp_timer_create_args_t args =
    {
        .callback = [](void*) { esp_restart(); },
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "restart",
        .skip_unhandled_events = false,
    };

    esp_timer_handle_t timer = nullptr;
    if (esp_timer_create(&args, &timer) != ESP_OK || esp_timer_start_once(timer, RestartDelayMicroseconds) != ESP_OK)
        esp_restart();
}

// Body: the firmware image as built (firmware.bin), sent as is. It goes to the app partition that is not running and
// is booted from after a restart, which follows a second after the answer. The whole body is read, also after a
// failure, so the client gets the reason.
esp_err_t firmware_handler(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Connection", "close");

    std::unique_ptr<uint8_t[]> chunk(new (std::nothrow) uint8_t[FirmwareChunkSize]);
    if (!chunk)
    {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Not enough memory to receive the firmware");
        return ESP_FAIL;
    }

    OtaFirmwareWriter writer;
    FirmwareUpdate update(writer);
    update.Begin(req->content_len);

    size_t remaining = req->content_len;
    int consecutiveTimeouts = 0;
    while (remaining > 0)
    {
        const int received = httpd_req_recv(req, (char*)chunk.get(), std::min(remaining, FirmwareChunkSize));
        if (received == HTTPD_SOCK_ERR_TIMEOUT && ++consecutiveTimeouts < MaxConsecutiveReceiveTimeouts)
            continue;

        if (received == HTTPD_SOCK_ERR_TIMEOUT)
        {
            httpd_resp_send_err(req, HTTPD_408_REQ_TIMEOUT, "Timed out receiving the firmware");
            return ESP_FAIL;
        }

        if (received <= 0)
        {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Failed to receive the firmware");
            return ESP_FAIL;
        }

        consecutiveTimeouts = 0;
        update.Write(std::span<const uint8_t>(chunk.get(), received));
        remaining -= received;
    }

    const auto status = update.Finish();
    if (status != FirmwareUpdateStatus::NoError)
    {
        SendFirmwareUpdateError(req, status, writer.GetCapacity());
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Firmware updated, restarting");
    RestartShortly();
    return ESP_OK;
}

esp_err_t reset_handler(httpd_req_t *req)
{
    KeyVault::Clear();
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Reset complete! Please reboot the device.");
    return ESP_OK;
}

bool WebServer::Start(std::string_view version, IStorage& storage, Manager& manager, SystemClock& systemClock, Wifi& wifi, const HomeAssistantBridge& homeAssistantBridge, ApiPassword& apiPassword, const ScanHistory& scanHistory) noexcept
{
    static WebServerContext context
    {
        .version = version,
        .storage = &storage,
        .manager = &manager,
        .systemClock = &systemClock,
        .wifi = &wifi,
        .homeAssistantBridge = &homeAssistantBridge,
        .apiPassword = &apiPassword,
        .scanHistory = &scanHistory,
    };

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;

    config.stack_size = 8192;
    config.max_uri_handlers = 20; // Exactly the handlers registered below; raise when adding one
    config.uri_match_fn = httpd_uri_match_wildcard;

    const bool started = httpd_start(&server, &config) == ESP_OK;
    if (started)
    {
        httpd_uri_t hello_uri =
        {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = index_handler,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &hello_uri);

        httpd_uri_t known_filters_uri =
        {
            .uri       = "/known-filters",
            .method    = HTTP_GET,
            .handler   = RequirePassword<known_filters_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &known_filters_uri);

        httpd_uri_t configuration_detect_modules_uri =
        {
            .uri       = "/configuration/detect-modules",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_detect_modules_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_detect_modules_uri);

        httpd_uri_t configuration_modules_uri =
        {
            .uri       = "/configuration/modules",
            .method    = HTTP_GET,
            .handler   = RequirePassword<configuration_modules_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_modules_uri);

        httpd_uri_t configuration_update_module_uri =
        {
            .uri       = "/configuration/update-module",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_update_module_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_update_module_uri);

        httpd_uri_t configuration_update_filter_uri =
        {
            .uri       = "/configuration/update-filter",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_update_filter_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_update_filter_uri);

        httpd_uri_t configuration_forget_module_uri =
        {
            .uri       = "/configuration/forget-module",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_forget_module_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_forget_module_uri);

        httpd_uri_t configuration_learn_ir_code_uri =
        {
            .uri       = "/configuration/learn-ir-code",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_learn_ir_code_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_learn_ir_code_uri);

        httpd_uri_t configuration_forget_ir_code_uri =
        {
            .uri       = "/configuration/forget-ir-code",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_forget_ir_code_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_forget_ir_code_uri);

        httpd_uri_t configuration_remove_filter_uri =
        {
            .uri       = "/configuration/remove-filter",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_remove_filter_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_remove_filter_uri);

        httpd_uri_t configuration_forget_everything_uri =
        {
            .uri       = "/configuration/forget-everything",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_forget_everything_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_forget_everything_uri);

        httpd_uri_t configuration_create_filter_uri =
        {
            .uri       = "/configuration/filter",
            .method    = HTTP_POST,
            .handler   = RequirePassword<configuration_create_filter_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &configuration_create_filter_uri);

        httpd_uri_t list_files_uri =
        {
            .uri       = "/files",
            .method    = HTTP_GET,
            .handler   = RequirePassword<list_files_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &list_files_uri);

        httpd_uri_t get_file_uri =
        {
            .uri       = "/files/*",
            .method    = HTTP_GET,
            .handler   = RequirePassword<get_file_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &get_file_uri);

        httpd_uri_t diagnostics_uri =
        {
            .uri       = "/diagnostics",
            .method    = HTTP_GET,
            .handler   = RequirePassword<diagnostics_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &diagnostics_uri);

        httpd_uri_t scanning_diagnostics_uri =
        {
            .uri       = "/diagnostics/scanning",
            .method    = HTTP_GET,
            .handler   = RequirePassword<scanning_diagnostics_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &scanning_diagnostics_uri);

        httpd_uri_t scanning_modules_diagnostics_uri =
        {
            .uri       = "/diagnostics/scanning/modules",
            .method    = HTTP_GET,
            .handler   = RequirePassword<scanning_modules_diagnostics_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &scanning_modules_diagnostics_uri);

        httpd_uri_t reset_uri =
        {
            .uri       = "/reset",
            .method    = HTTP_POST,
            .handler   = RequirePassword<reset_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &reset_uri);

        httpd_uri_t password_uri =
        {
            .uri       = "/password",
            .method    = HTTP_POST,
            .handler   = RequirePassword<password_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &password_uri);

        httpd_uri_t firmware_uri =
        {
            .uri       = "/firmware",
            .method    = HTTP_POST,
            .handler   = RequirePassword<firmware_handler>,
            .user_ctx  = &context,
        };
        httpd_register_uri_handler(server, &firmware_uri);
    }

    return started;
}
