#ifndef WIFI_PAGE_INTERACTIONS_H_
#define WIFI_PAGE_INTERACTIONS_H_

#include <cstdint>
#include <functional>

#include "page_action_result.h"
#include "wifi_page_coordinator.h"

namespace wifi_page_interactions {

enum class ActivateIntent : uint8_t {
    kNone = 0,
    kShowHome,
    kShowSettings,
    kShowTime,
    kForceRefresh,
    kActivateRow,
};

struct ActivateResult {
    ActivateIntent intent = ActivateIntent::kNone;
    bool handled = false;
    bool play_activate_cue = false;
    bool apply_page_state = false;
    NetworkRow row = NetworkRow::kNone;
};

using FocusMoveResult = page_actions::FocusMoveOutcome;

struct ActivateCallbacks {
    std::function<void()> show_home;
    std::function<void()> show_settings;
    std::function<void()> show_time;
    std::function<void()> force_refresh;
    std::function<void(NetworkRow)> activate_row;
};

ActivateResult HandlePrimaryActivate(WifiPageCoordinator& coordinator);
void ApplyPrimaryActivateResult(const ActivateResult& result, const ActivateCallbacks& callbacks);
FocusMoveResult HandleMoveFocus(WifiPageCoordinator& coordinator, int delta);

}  // namespace wifi_page_interactions

#endif  // WIFI_PAGE_INTERACTIONS_H_
