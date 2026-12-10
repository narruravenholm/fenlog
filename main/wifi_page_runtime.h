#ifndef WIFI_PAGE_RUNTIME_H_
#define WIFI_PAGE_RUNTIME_H_

#include <cstdint>

#include "app_interaction_target.h"
#include "display_service.h"
#include "esp_err.h"
#include "footer_runtime.h"
#include "page_action_result.h"
#include "wifi_page_interactions.h"

namespace wifi_page_runtime {

esp_err_t UpdateDisplayState();
esp_err_t UpdateDisplayStateAndRequestRefresh(
    display_service::RefreshMode refresh_mode = display_service::RefreshMode::kPartial);
esp_err_t UpdateDisplayStateAndRequestRefresh(
    const display_service::RefreshRequest& refresh_request);
page_actions::FocusMoveOutcome MoveFocus(int delta);
wifi_page_interactions::ActivateResult ActivateFocusedItem();
// Runs a Network row (toggle, picker, sub page, key entry).
void ActivateRow(NetworkRow row);
// Settings > Sync: the next show of this screen opens the Sync view (design S80b).
void RequestSyncPage();
// Back gesture: leaves the "no server" sub page. False on Network or Sync (back to Settings).
bool HandleBack();
// "Add network" picker submit. False when the picker was not ours.
bool HandleSelectModalSubmit(int selected_index);
void ClearPendingSelectModal();

footer_runtime::ProjectionState BuildFooterProjectionState();
page_actions::FocusUpdateOutcome FocusFooterItem(footer_runtime::FooterFocusItem item);
void ResetFocus();
esp_err_t SyncFromService(bool request_refresh_if_active);

}  // namespace wifi_page_runtime

#endif  // WIFI_PAGE_RUNTIME_H_
