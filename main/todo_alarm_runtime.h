#ifndef TODO_ALARM_RUNTIME_H_
#define TODO_ALARM_RUNTIME_H_

#include <string>
#include <vector>

#include "esp_err.h"
#include "recording_archive_service.h"

// Watches todo alarms ("call the bank at 2 pm"). The armed list is rebuilt from an archive scan
// that already runs on every archive change (lock_screen_runtime's todo-summary worker), so this
// adds no SD reads of its own. A 30 s esp_timer compares the armed list against the clock; when an
// alarm becomes due it plays the alarm cue (loud alarms only, 3x) once and asks the app to repaint
// the Todos/Home due card through the due-changed callback.
namespace todo_alarm_runtime {

struct DueAlarm {
    std::string recording_id = {};
    std::string title = {};
    int alarm_minutes = -1;
    bool loud = true;
};

using DueChangedCallback = void (*)();

esp_err_t Init(DueChangedCallback on_due_changed);

// Rebuild the armed list from a fresh archive listing (any task; cheap).
void UpdateFromArchive(const std::vector<recording_archive_service::RecordingEntry>& entries);

// Alarms currently due, most recent first (used by the Home due card and the lock screen).
std::vector<DueAlarm> GetDueAlarms();

}  // namespace todo_alarm_runtime

#endif  // TODO_ALARM_RUNTIME_H_
