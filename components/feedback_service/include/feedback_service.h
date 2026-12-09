#ifndef FEEDBACK_SERVICE_H_
#define FEEDBACK_SERVICE_H_

#include "esp_err.h"

namespace feedback_service {

enum class FeedbackEvent {
    kStartup,
    kGeminiConnected,
    kLock,
    kUnlock,
    kRecordingStart,
    kModalOpen,
    kButtonClick,
    kButtonDoubleClick,
    kButtonLongPress,
    kShutdown,
    kError,
    // Loud todo alarm: plays even with Settings > Sounds off.
    kAlarm,
};

esp_err_t Init();
esp_err_t Play(FeedbackEvent event);
// Settings > Sounds off: UI sounds (clicks, lock/unlock, popups, startup, shutdown) are skipped.
// Errors still play. Recording cues do not go through this service and always play.
void SetMuted(bool muted);

}  // namespace feedback_service

#endif  // FEEDBACK_SERVICE_H_
