#include "feature_flags.h"

#include <mutex>

#include "esp_log.h"
#include "nvs.h"

namespace feature_flags {
namespace {

constexpr const char* kTag = "FeatureFlags";
constexpr const char* kNamespace = "features";

std::mutex s_mutex;
Flags s_flags = {};
ChangeHandler s_handler = nullptr;

struct Key {
    const char* name;
    bool Flags::*field;
};

constexpr Key kKeys[] = {
    {"todos", &Flags::todos},
    {"todo_alarms", &Flags::todo_alarms},
    {"shopping", &Flags::shopping},
    {"follow_up", &Flags::follow_up},
    {"books", &Flags::books},
    {"suggest_tags", &Flags::suggest_tags},
    {"auto_topics", &Flags::auto_topics},
    {"clock_24h", &Flags::clock_24h},
    {"wifi_auto", &Flags::wifi_auto_switch},
    {"sounds", &Flags::sounds},
};

}  // namespace

esp_err_t Init()
{
    nvs_handle_t handle = 0;
    Flags loaded = {};
    if (nvs_open(kNamespace, NVS_READONLY, &handle) == ESP_OK) {
        for (const Key& key : kKeys) {
            uint8_t value = 0;
            if (nvs_get_u8(handle, key.name, &value) == ESP_OK) {
                loaded.*key.field = value != 0;
            }
        }
        nvs_close(handle);
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    s_flags = loaded;
    return ESP_OK;
}

Flags Get()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_flags;
}

esp_err_t Set(const Flags& flags)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        for (const Key& key : kKeys) {
            const esp_err_t set_err = nvs_set_u8(handle, key.name, (flags.*key.field) ? 1 : 0);
            if (set_err != ESP_OK) {
                err = set_err;
            }
        }
        if (err == ESP_OK) {
            err = nvs_commit(handle);
        }
        nvs_close(handle);
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "Saving feature flags failed: %s", esp_err_to_name(err));
    }
    ChangeHandler handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_flags = flags;
        handler = s_handler;
    }
    if (handler != nullptr) {
        handler(flags);
    }
    return err;
}

void SetChangeHandler(ChangeHandler handler)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_handler = handler;
}

}  // namespace feature_flags
