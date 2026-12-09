#include "todo_alarm_runtime.h"

#include <algorithm>
#include <ctime>
#include <mutex>
#include <set>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "feature_flags.h"
#include "feedback_service.h"
#include "timeline_format.h"
#include "timezone_service.h"

namespace todo_alarm_runtime {
namespace {

constexpr const char* kTag = "TodoAlarm";
constexpr uint64_t kPollPeriodUs = 30ULL * 1000ULL * 1000ULL;
constexpr time_t kMinValidEpoch = 1704067200;  // 2024-01-01: clock not set before this
constexpr int kLoudRepeats = 3;

struct Armed {
    std::string recording_id;
    std::string title;
    std::string planned_date;
    int alarm_minutes = -1;
    bool loud = true;
};

std::mutex s_mutex;
bool s_initialized = false;
esp_timer_handle_t s_timer = nullptr;
DueChangedCallback s_on_due_changed = nullptr;
std::vector<Armed> s_armed = {};
// Ids that already rang this boot, so a 30 s tick doesn't replay the cue every time.
std::set<std::string> s_rang = {};
std::vector<DueAlarm> s_due = {};

std::vector<DueAlarm> ComputeDueLocked(const std::string& today, int minutes_now)
{
    std::vector<DueAlarm> due;
    if (today.empty()) {
        return due;
    }
    for (const Armed& alarm : s_armed) {
        const bool is_due = alarm.planned_date < today ||
                            (alarm.planned_date == today && alarm.alarm_minutes <= minutes_now);
        if (is_due) {
            due.push_back({alarm.recording_id, alarm.title, alarm.alarm_minutes, alarm.loud});
        }
    }
    std::sort(due.begin(), due.end(),
              [](const DueAlarm& a, const DueAlarm& b) { return a.alarm_minutes > b.alarm_minutes; });
    return due;
}

void Evaluate()
{
    const time_t now = time(nullptr);
    if (now < kMinValidEpoch) {
        return;
    }
    std::tm local = {};
    localtime_r(&now, &local);
    const int minutes_now = (local.tm_hour * 60) + local.tm_min;
    const std::string today = timezone_service::GetSnapshot().runtime.current_date;

    bool changed = false;
    bool ring = false;
    DueChangedCallback callback = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        // Settings > Features: Todo alarms (or Todos) off -> nothing is ever due.
        const feature_flags::Flags flags = feature_flags::Get();
        std::vector<DueAlarm> due = flags.todos && flags.todo_alarms
                                        ? ComputeDueLocked(today, minutes_now)
                                        : std::vector<DueAlarm>{};
        changed = due.size() != s_due.size() ||
                  !std::equal(due.begin(), due.end(), s_due.begin(),
                              [](const DueAlarm& a, const DueAlarm& b) {
                                  return a.recording_id == b.recording_id;
                              });
        for (const DueAlarm& alarm : due) {
            if (s_rang.insert(alarm.recording_id).second && alarm.loud) {
                ring = true;
            }
        }
        s_due = std::move(due);
        callback = s_on_due_changed;
    }
    if (ring) {
        for (int i = 0; i < kLoudRepeats; ++i) {
            (void)feedback_service::Play(feedback_service::FeedbackEvent::kAlarm);
        }
    }
    if (changed && callback != nullptr) {
        callback();
    }
}

void OnTimer(void*)
{
    Evaluate();
}

}  // namespace

esp_err_t Init(DueChangedCallback on_due_changed)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_initialized) {
            return ESP_OK;
        }
        s_on_due_changed = on_due_changed;
    }
    esp_timer_create_args_t args = {};
    args.callback = &OnTimer;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "todo_alarm";
    args.skip_unhandled_events = true;
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &s_timer), kTag, "timer create failed");
    ESP_RETURN_ON_ERROR(esp_timer_start_periodic(s_timer, kPollPeriodUs), kTag,
                        "timer start failed");
    std::lock_guard<std::mutex> lock(s_mutex);
    s_initialized = true;
    return ESP_OK;
}

void UpdateFromArchive(const std::vector<recording_archive_service::RecordingEntry>& entries)
{
    std::vector<Armed> armed;
    for (const auto& entry : entries) {
        const auto& m = entry.metadata;
        if (m.tag != recording_archive_service::RecordingTag::kTask || m.archived || m.completed ||
            !m.alarm_enabled || m.alarm_minutes < 0 || m.alarm_dismissed_unix_seconds > 0 ||
            m.planned_date.empty()) {
            continue;
        }
        armed.push_back({entry.recording_id, timeline_format::TrimTranscript(entry.transcript_text),
                         m.planned_date, m.alarm_minutes, m.alarm_loud});
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_armed = std::move(armed);
        // Forget "already rang" for alarms that were dismissed, completed or re-timed.
        for (auto it = s_rang.begin(); it != s_rang.end();) {
            const bool still_armed =
                std::any_of(s_armed.begin(), s_armed.end(),
                            [&](const Armed& alarm) { return alarm.recording_id == *it; });
            it = still_armed ? std::next(it) : s_rang.erase(it);
        }
    }
    Evaluate();
}

std::vector<DueAlarm> GetDueAlarms()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_due;
}

}  // namespace todo_alarm_runtime
