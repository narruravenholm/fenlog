#include "settings_todos_page_runtime.h"

#include <climits>
#include <cstddef>
#include <mutex>

#include "feature_flags.h"
#include "overlay_runtime.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/page_focus_projection.h"
#include "recording_archive_service.h"
#include "settings_todos_page_coordinator.h"
#include "settings_todos_page_interactions.h"
#include "ui_refresh_runtime.h"

namespace settings_todos_page_runtime {
namespace {

// Fixed choices offered by the "Archive todos after" picker, mirroring the Time page's
// timezone SelectModal pattern rather than free-form numeric entry.
struct ArchiveAfterOption {
    const char* label;
    int days;
};
constexpr ArchiveAfterOption kArchiveAfterOptions[] = {
    {"1 day", 1},   {"3 days", 3},   {"7 days", 7}, {"14 days", 14}, {"30 days", 30},
    {"60 days", 60}, {"90 days", 90}, {"Never", 0},
};
constexpr ArchiveAfterOption kArchiveKeepOptions[] = {
    {"7 days", 7}, {"14 days", 14}, {"30 days", 30}, {"90 days", 90}, {"Never", 0},
};
enum class PendingModal : uint8_t { kNone, kAfter, kKeep };
PendingModal s_pending_modal = PendingModal::kNone;

std::mutex s_mutex;
SettingsTodosPageCoordinator s_coordinator = {};
bool s_archive_after_modal_active = false;

footer_runtime::FooterFocusItem FooterItemForSelectedIndex(int selected_index)
{
    switch (selected_index) {
        case 1:
            return footer_runtime::FooterFocusItem::kSettings;
        case 2:
            return footer_runtime::FooterFocusItem::kWifi;
        case 3:
            return footer_runtime::FooterFocusItem::kTime;
        case 0:
            return footer_runtime::FooterFocusItem::kHome;
        case 4:
            return footer_runtime::FooterFocusItem::kSticky;
        default:
            return footer_runtime::FooterFocusItem::kNone;
    }
}

page_navigation::NavigationItemRole FooterRoleForFooterItem(footer_runtime::FooterFocusItem item)
{
    switch (item) {
        case footer_runtime::FooterFocusItem::kSettings:
            return page_navigation::NavigationItemRole::kFooterSettings;
        case footer_runtime::FooterFocusItem::kWifi:
            return page_navigation::NavigationItemRole::kFooterWifi;
        case footer_runtime::FooterFocusItem::kHome:
            return page_navigation::NavigationItemRole::kFooterHome;
        case footer_runtime::FooterFocusItem::kTime:
            return page_navigation::NavigationItemRole::kFooterTime;
        case footer_runtime::FooterFocusItem::kSticky:
            return page_navigation::NavigationItemRole::kFooterSticky;
        case footer_runtime::FooterFocusItem::kNone:
        case footer_runtime::FooterFocusItem::kFolder:
        case footer_runtime::FooterFocusItem::kMic:
        default:
            return page_navigation::NavigationItemRole::kUnknown;
    }
}

footer_runtime::ProjectionState BuildFooterProjectionStateLocked()
{
    const page_navigation::PageFocusProjection projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        s_coordinator.focus().index(), -1, -1);
    footer_runtime::ProjectionState state = {};
    state.focused_item = FooterItemForSelectedIndex(projection.footer_selected_index);
    return state;
}

bool FooterProjectionChangedForFocusIndexes(int old_focus_index, int new_focus_index)
{
    const page_navigation::PageFocusProjection old_projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        old_focus_index, -1, -1);
    const page_navigation::PageFocusProjection new_projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        new_focus_index, -1, -1);
    return FooterItemForSelectedIndex(old_projection.footer_selected_index) !=
           FooterItemForSelectedIndex(new_projection.footer_selected_index);
}

epaper_ui::SettingsTodosPageState BuildStateLocked()
{
    FeaturesValues values = {};
    values.flags = feature_flags::Get();
    values.archive_after_days = recording_archive_service::GetArchiveAfterDays();
    values.archive_keep_days = recording_archive_service::GetArchiveKeepDays();
    return s_coordinator.BuildState(values);
}

}  // namespace

esp_err_t UpdateDisplayState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return display_service::SetSettingsTodosPageState(BuildStateLocked());
}

esp_err_t UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode refresh_mode)
{
    return UpdateDisplayStateAndRequestRefresh(
        display_service::RefreshRequest{.refresh_mode = refresh_mode});
}

esp_err_t UpdateDisplayStateAndRequestRefresh(
    const display_service::RefreshRequest& refresh_request)
{
    return ui_refresh_runtime::Schedule(ui_refresh_runtime::SurfaceKey::kSettingsTodosPage,
                                        &UpdateDisplayState, refresh_request);
}

page_actions::FocusMoveOutcome MoveFocus(int delta)
{
    page_actions::FocusMoveOutcome result = {};
    int old_focus_index = -1;
    int new_focus_index = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        old_focus_index = s_coordinator.focus().index();
        result = settings_todos_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }

    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

settings_todos_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return settings_todos_page_interactions::HandlePrimaryActivate(s_coordinator);
}

footer_runtime::ProjectionState BuildFooterProjectionState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return BuildFooterProjectionStateLocked();
}

page_actions::FocusUpdateOutcome FocusFooterItem(footer_runtime::FooterFocusItem item)
{
    page_actions::FocusUpdateOutcome result = {};
    const page_navigation::NavigationItemRole role = FooterRoleForFooterItem(item);
    if (role == page_navigation::NavigationItemRole::kUnknown) {
        return result;
    }

    int old_focus_index = -1;
    int new_focus_index = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const int focus_index = s_coordinator.navigation_model().IndexOfRole(role);
        if (focus_index < 0) {
            return result;
        }
        old_focus_index = s_coordinator.focus().index();
        if (!s_coordinator.SetFocusIndex(focus_index)) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }

    result.handled = true;
    result.apply_page_state = true;
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

void ResetFocus()
{
    footer_runtime::ProjectionState projection = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.Show();
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

void ShowNeedsServerToast(const char* text)
{
    epaper_ui::ToastState toast = {};
    toast.visible = true;
    toast.body_text = text;
    (void)overlay_runtime::ShowToastForDuration(toast, 3000);
}

esp_err_t ShowArchiveAfterModal()
{
    epaper_ui::SelectModalState state = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        state.visible = true;
        state.title_text = "Move done todos to Archive";
        const int current_days = recording_archive_service::GetArchiveAfterDays();
        state.selected_index = 0;
        for (size_t index = 0; index < std::size(kArchiveAfterOptions); ++index) {
            state.items.push_back({.label_text = kArchiveAfterOptions[index].label});
            if (kArchiveAfterOptions[index].days == current_days) {
                state.selected_index = static_cast<int>(index);
            }
        }
        state.items.push_back({.label_text = "Close"});
        s_archive_after_modal_active = true;
        s_pending_modal = PendingModal::kAfter;
    }
    return overlay_runtime::ShowSelectModal(state);
}

esp_err_t ShowArchiveKeepModal()
{
    epaper_ui::SelectModalState state = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        state.visible = true;
        state.title_text = "Delete from Archive";
        const int current_days = recording_archive_service::GetArchiveKeepDays();
        for (size_t index = 0; index < std::size(kArchiveKeepOptions); ++index) {
            state.items.push_back({.label_text = kArchiveKeepOptions[index].label});
            if (kArchiveKeepOptions[index].days == current_days) {
                state.selected_index = static_cast<int>(index);
            }
        }
        state.items.push_back({.label_text = "Close"});
        s_archive_after_modal_active = true;
        s_pending_modal = PendingModal::kKeep;
    }
    return overlay_runtime::ShowSelectModal(state);
}

void ActivateRow(FeaturesRow row)
{
    feature_flags::Flags flags = feature_flags::Get();
    switch (row) {
        case FeaturesRow::kTodos:
            flags.todos = !flags.todos;
            break;
        case FeaturesRow::kReminders:
            if (!flags.todos) {
                return;
            }
            flags.todo_alarms = !flags.todo_alarms;
            break;
        case FeaturesRow::kShopping:
            flags.shopping = !flags.shopping;
            break;
        case FeaturesRow::kFollowUp:
            flags.follow_up = !flags.follow_up;
            break;
        case FeaturesRow::kBooks:
            flags.books = !flags.books;
            break;
        case FeaturesRow::kAutoTopics:
            if (!feature_flags::ServerConnected()) {
                ShowNeedsServerToast("AI topics need a server");
                return;
            }
            flags.auto_topics = !flags.auto_topics;
            break;
        case FeaturesRow::kSuggestTags:
            if (!feature_flags::ServerConnected()) {
                ShowNeedsServerToast("AI topics need a server");
                return;
            }
            if (!flags.auto_topics) {
                return;
            }
            flags.suggest_tags = !flags.suggest_tags;
            break;
        case FeaturesRow::kArticles:
            // Articles need a Fenlog server; this firmware has none.
            ShowNeedsServerToast("Articles need a server");
            return;
        case FeaturesRow::kArchiveAfter:
            (void)ShowArchiveAfterModal();
            return;
        case FeaturesRow::kArchiveKeep:
            (void)ShowArchiveKeepModal();
            return;
        case FeaturesRow::kNotes:
        case FeaturesRow::kCount:
        default:
            return;
    }
    (void)feature_flags::Set(flags);
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
}

bool HandleSelectModalSubmit(int selected_index)
{
    bool was_active = false;
    PendingModal pending = PendingModal::kNone;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        was_active = s_archive_after_modal_active;
        s_archive_after_modal_active = false;
        pending = s_pending_modal;
        s_pending_modal = PendingModal::kNone;
    }
    if (!was_active) {
        return false;
    }
    if (pending == PendingModal::kKeep) {
        if (selected_index >= 0 &&
            selected_index < static_cast<int>(std::size(kArchiveKeepOptions))) {
            (void)recording_archive_service::SetArchiveKeepDays(
                kArchiveKeepOptions[selected_index].days);
        }
    } else if (selected_index >= 0 &&
               selected_index < static_cast<int>(std::size(kArchiveAfterOptions))) {
        (void)recording_archive_service::SetArchiveAfterDays(
            kArchiveAfterOptions[selected_index].days);
    }
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    return true;
}

void ClearPendingSelectModal()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_archive_after_modal_active = false;
    s_pending_modal = PendingModal::kNone;
}

}  // namespace settings_todos_page_runtime
