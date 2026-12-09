#ifndef ONBOARDING_PAGE_RUNTIME_H_
#define ONBOARDING_PAGE_RUNTIME_H_

#include <string>

#include "app_interaction_target.h"
#include "display_service.h"
#include "esp_err.h"
#include "onboarding_page_interactions.h"
#include "page_action_result.h"

namespace onboarding_page_runtime {

esp_err_t UpdateDisplayState();
esp_err_t UpdateDisplayStateAndRequestRefresh(
    display_service::RefreshMode refresh_mode = display_service::RefreshMode::kPartial);

page_actions::FocusMoveOutcome MoveFocus(int delta);
onboarding_page_interactions::ActivateResult ActivateFocusedItem();

// Reset to the first slide with the Close button focused (call on page entry).
void ResetFocus();

// Close is deferred so the screen change happens after input dispatch returns. Activation calls
// RequestDismiss(); app_shell polls ConsumePendingDismiss() to finish onboarding + show the dashboard.
void RequestDismiss();

// First setup (no Wi-Fi configured): shown on the onboarding screen in place of the carousel.
// Show() builds the Wi-Fi join QR for the setup hotspot; Hide() returns to the carousel.
void ShowFirstSetup(const std::string& ap_ssid, const std::string& fallback_address);
void HideFirstSetup();
bool IsFirstSetupVisible();
// Back on First setup: use the device offline for now (app_shell polls this).
void RequestSkipFirstSetup();
bool ConsumePendingSkipFirstSetup();
// Refresh slide 5's server state (no server / Gemini only / global / local).
void SetServerInfo(const OnboardingPageCoordinator::ServerInfo& info);
bool ConsumePendingDismiss();

// Manual (re)launch from Settings, deferred the same way. Unlike first-run onboarding this does NOT
// touch the "onboarded" NVS flag; app_shell polls ConsumePendingManualLaunch() to show the carousel
// and returns to Settings when it is dismissed.
void RequestManualLaunch();
bool ConsumePendingManualLaunch();

}  // namespace onboarding_page_runtime

#endif  // ONBOARDING_PAGE_RUNTIME_H_
