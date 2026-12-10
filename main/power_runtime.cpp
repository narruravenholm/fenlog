#include "power_runtime.h"

#include <cstdio>
#include <ctime>
#include <string>
#include <sys/stat.h>

#include "device_sleep_runtime.h"
#include "device_sleep_service.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lock_screen_runtime.h"
#include "power_service.h"
#include "sdkconfig.h"
#include "storage_service.h"

#if CONFIG_PM_ENABLE
#include "esp_pm.h"
#endif

namespace power_runtime {
namespace {

constexpr const char* kTag = "PowerRuntime";
constexpr int kMinSyncBatteryPercent = 15;
constexpr uint64_t kBatteryLogPeriodUs = 60ULL * 60ULL * 1000000ULL;

esp_timer_handle_t s_log_timer = nullptr;

const char* CurrentStateName()
{
    if (lock_screen_runtime::IsActive()) {
        return "locked";
    }
    const device_sleep_service::Snapshot sleep = device_sleep_service::GetSnapshot();
    return sleep.runtime.stage == device_sleep_service::Stage::kAwake ? "active" : "idle";
}

// One CSV line per hour: epoch, percent, state, usb. Target: locked < 1 %/day.
void BatteryLogTimerCallback(void*)
{
    if (!storage_service::IsMounted()) {
        return;
    }
    power_service::Status status = {};
    if (power_service::ReadStatus(&status) != ESP_OK || !status.battery.available) {
        return;
    }
    const std::string folder = std::string(storage_service::MountPoint()) + "/fenlog";
    (void)mkdir(folder.c_str(), 0775);
    const std::string path = folder + "/battery.csv";
    FILE* file = std::fopen(path.c_str(), "a");
    if (file == nullptr) {
        ESP_LOGW(kTag, "Opening %s failed", path.c_str());
        return;
    }
    std::fprintf(file, "%lld,%u,%s,%d\n", static_cast<long long>(std::time(nullptr)),
                 static_cast<unsigned>(status.battery.state_of_charge_percent),
                 CurrentStateName(), status.usb_detected ? 1 : 0);
    std::fclose(file);
}

void ConfigureFrequencyScaling()
{
#if CONFIG_PM_ENABLE
    esp_pm_config_t config = {};
    config.max_freq_mhz = 240;
    config.min_freq_mhz = 80;
    // Auto light sleep stays opt-in until button/PMIC wake-up is verified on the board.
#if CONFIG_CHRONINKLE_PM_AUTO_LIGHT_SLEEP
    config.light_sleep_enable = true;
#else
    config.light_sleep_enable = false;
#endif
    const esp_err_t err = esp_pm_configure(&config);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "esp_pm_configure failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(kTag, "CPU frequency scaling 80-240 MHz, auto light sleep %s",
                 config.light_sleep_enable ? "on" : "off");
    }
#endif
}

}  // namespace

void Init()
{
    ConfigureFrequencyScaling();
    if (s_log_timer == nullptr) {
        const esp_timer_create_args_t args = {
            .callback = &BatteryLogTimerCallback,
            .arg = nullptr,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "battery_log",
            .skip_unhandled_events = true,
        };
        if (esp_timer_create(&args, &s_log_timer) == ESP_OK) {
            (void)esp_timer_start_periodic(s_log_timer, kBatteryLogPeriodUs);
        }
    }
}

void RecordBoot(const char* reset_reason)
{
    const char* sleep_step = device_sleep_runtime::PreviousBootSleepStep();
    ESP_LOGI(kTag, "Boot record: reset=%s previous_sleep_step=%s", reset_reason, sleep_step);
    if (!storage_service::IsMounted()) {
        return;
    }
    const std::string folder = std::string(storage_service::MountPoint()) + "/fenlog";
    (void)mkdir(folder.c_str(), 0775);
    const std::string path = folder + "/boot.csv";
    FILE* file = std::fopen(path.c_str(), "a");
    if (file == nullptr) {
        ESP_LOGW(kTag, "Opening %s failed", path.c_str());
        return;
    }
    std::fprintf(file, "%lld,%s,%s\n", static_cast<long long>(std::time(nullptr)), reset_reason,
                 sleep_step);
    std::fclose(file);
}

bool SyncAllowed()
{
    if (lock_screen_runtime::IsActive()) {
        return false;
    }
    power_service::Status status = {};
    if (power_service::ReadStatus(&status) != ESP_OK || !status.battery.available ||
        status.usb_detected) {
        return true;
    }
    return status.battery.state_of_charge_percent >= kMinSyncBatteryPercent;
}

}  // namespace power_runtime
