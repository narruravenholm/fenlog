#include "footer_runtime.h"
#include "feature_flags.h"

#include <string>

#include "esp_check.h"
#include "esp_log.h"
#include "drawn_icons.h"
#include "project_assets.h"
#include "recording_service.h"
#include "ui_refresh_runtime.h"

namespace footer_runtime {
namespace {

constexpr const char* kTag = "FooterRuntime";

std::mutex s_state_mutex;
LayoutState s_layout_state = {};
ProjectionState s_projection_state = {};
int32_t s_interaction_generation = 1;
ActivateHandler s_activate_handler = nullptr;
void* s_activate_context = nullptr;

const EmbeddedImageAsset* FooterIcon(FooterFocusItem item)
{
    switch (item) {
        case FooterFocusItem::kHome:
            return project_assets::GetIcon(EmbeddedIconId::kHome);
        case FooterFocusItem::kSettings:
            return project_assets::GetIcon(EmbeddedIconId::kSettings);
        case FooterFocusItem::kWifi:
            return project_assets::GetIcon(EmbeddedIconId::kWifiConfig);
        case FooterFocusItem::kTime:
            return project_assets::GetIcon(EmbeddedIconId::kTime);
        case FooterFocusItem::kFolder:
            return project_assets::GetIcon(EmbeddedIconId::kFolder);
        case FooterFocusItem::kSticky:
            // This slot is the Home "Refresh" (Sync now) button.
            return project_assets::GetIcon(EmbeddedIconId::kRefresh);
        case FooterFocusItem::kArchive:
            return drawn_icons::Get(DrawnIconId::kArchive);
        case FooterFocusItem::kInfo:
            return drawn_icons::Get(DrawnIconId::kInfo);
        case FooterFocusItem::kTag:
            return drawn_icons::Get(DrawnIconId::kTag);
        case FooterFocusItem::kMic:
        case FooterFocusItem::kNone:
        default:
            return nullptr;
    }
}

void ApplyProjectedSelection(epaper_ui::GlobalFooterState* state, FooterFocusItem focused_item)
{
    if (state == nullptr) {
        return;
    }

    state->home.selected = focused_item == FooterFocusItem::kHome;
    state->settings.selected = focused_item == FooterFocusItem::kSettings;
    state->wifi.selected = focused_item == FooterFocusItem::kWifi;
    state->time.selected = focused_item == FooterFocusItem::kTime;
    state->folder.selected = focused_item == FooterFocusItem::kFolder;
    state->sticky.selected = focused_item == FooterFocusItem::kSticky;
    state->archive.selected = state->archive.selected || focused_item == FooterFocusItem::kArchive;
    state->info.selected = focused_item == FooterFocusItem::kInfo;
    state->tag.selected = focused_item == FooterFocusItem::kTag;
    state->mic.selected = focused_item == FooterFocusItem::kMic;
}

bool IsMicActive()
{
    // The mic indicator reflects recording (and the brief pre-record preview),
    // NOT the armed state: arming happens on press-down, so keying off it made the
    // mic flash on every quick tap/single-click. The preview lights a little
    // before recording engages so it still feels responsive (see the recorder's
    // kMicPreviewArmDelayUs). Post-capture phases (saving/transcribing) are
    // surfaced by their own overlays/toasts, not the mic.
    if (!recording_service::IsInitialized()) {
        return false;
    }
    const recording_service::UiState recording_state = recording_service::GetUiState();
    return recording_state.preview || recording_state.recording;
}

bool LayoutStateEquals(const LayoutState& lhs, const LayoutState& rhs)
{
    return lhs.visible == rhs.visible && lhs.show_home == rhs.show_home &&
           lhs.show_settings == rhs.show_settings && lhs.show_wifi == rhs.show_wifi &&
           lhs.show_time == rhs.show_time && lhs.show_folder == rhs.show_folder &&
           lhs.show_mic == rhs.show_mic && lhs.show_sticky == rhs.show_sticky &&
           lhs.show_archive == rhs.show_archive && lhs.show_info == rhs.show_info &&
           lhs.show_tag == rhs.show_tag && lhs.tag_disabled == rhs.tag_disabled &&
           lhs.archive_active == rhs.archive_active;
}

void AdvanceInteractionGenerationLocked()
{
    if (s_interaction_generation == INT32_MAX) {
        s_interaction_generation = 1;
        return;
    }
    ++s_interaction_generation;
}

}  // namespace

void SetActivateHandler(ActivateHandler handler, void* context)
{
    std::lock_guard<std::mutex> lock(s_state_mutex);
    s_activate_handler = handler;
    s_activate_context = context;
}

void SetLayoutState(const LayoutState& state)
{
    std::lock_guard<std::mutex> lock(s_state_mutex);
    if (!LayoutStateEquals(s_layout_state, state)) {
        AdvanceInteractionGenerationLocked();
    }
    s_layout_state = state;
}

void SetProjectionState(const ProjectionState& state)
{
    std::lock_guard<std::mutex> lock(s_state_mutex);
    s_projection_state = state;
}

LayoutState GetLayoutState()
{
    std::lock_guard<std::mutex> lock(s_state_mutex);
    return s_layout_state;
}

ProjectionState GetProjectionState()
{
    std::lock_guard<std::mutex> lock(s_state_mutex);
    return s_projection_state;
}

LayoutState LayoutForScreen(display_service::ScreenId screen, bool todos_archive_view)
{
    LayoutState layout = {};
    layout.visible = true;
    // Context-dependent, not a fixed set: on Home there's no point showing a "go Home" icon, so
    // it shows everything else instead; everywhere else, Settings/Sticky aren't needed mid-task
    // and just get in the way of the one icon that matters -- the way back to Home. Mic
    // (press-and-hold-to-record) stays visible everywhere either way, since it's the core action
    // and was never part of this visibility split. Each page's NavigationModel mirrors this same
    // split (see AddFooterItems in components/page_navigation/navigation_model.cpp) so roving
    // focus can't land on an icon the user can't see.
    //
    // WiFi and Time no longer have footer icons of their own -- they're reached from the
    // Settings hub instead, so show_wifi/show_time are permanently false now. Each page's own
    // NavigationModel (AddFooterItems) no longer places a kFooterWifi/kFooterTime item either,
    // so those two roles are unreachable app-wide; left defined rather than removed outright to
    // avoid a wide mechanical sweep of every page runtime's footer-index mapping for no behavior
    // change.
    const bool is_home = screen == display_service::ScreenId::kHome;
    layout.show_settings = is_home;
    layout.show_wifi = false;
    layout.show_time = false;
    layout.show_sticky = is_home;
    layout.show_home = !is_home;
    layout.show_mic = true;
    // Todos adds Archive + Info next to Home (design: "Home · Archive · Info").
    const bool is_todos = screen == display_service::ScreenId::kTodos;
    layout.show_archive = is_todos;
    layout.show_info = is_todos;
    layout.archive_active = is_todos && todos_archive_view;
    // Notes adds Tag + Info next to Home (design: "Home - Tag - Info").
    const bool is_notes = screen == display_service::ScreenId::kNotes;
    layout.show_tag = is_notes;
    // Shopping: Home, Tag (Shopping topics), Info.
    const bool is_shopping = screen == display_service::ScreenId::kShopping;
    layout.show_tag = is_notes || is_shopping;
    // Categories are set by the AI on a server; with Gemini only they stay unsorted.
    layout.tag_disabled = is_shopping && !feature_flags::ServerConnected();
    // Topic lists: Home + Info (how topics work).
    const bool is_topics = screen == display_service::ScreenId::kSettingsTopics;
    layout.show_info = is_todos || is_notes || is_shopping || is_topics;
    return layout;
}

epaper_ui::GlobalFooterState BuildState()
{
    LayoutState layout = {};
    ProjectionState projection = {};
    {
        std::lock_guard<std::mutex> lock(s_state_mutex);
        layout = s_layout_state;
        projection = s_projection_state;
    }

    epaper_ui::GlobalFooterState state = {};
    state.visible = layout.visible;

    state.home.visible = layout.show_home;
    state.home.icon = FooterIcon(FooterFocusItem::kHome);

    state.settings.visible = layout.show_settings;
    state.settings.icon = FooterIcon(FooterFocusItem::kSettings);

    state.wifi.visible = layout.show_wifi;
    state.wifi.icon = FooterIcon(FooterFocusItem::kWifi);

    state.time.visible = layout.show_time;
    state.time.icon = FooterIcon(FooterFocusItem::kTime);

    // Toggles the Todos screen's Active/Archived view -- no badge (a pending-transcription count
    // was wired here previously but was never actually shown, since show_folder was always
    // false; that meaning is gone now that the icon has a real, unrelated destination. Pending
    // transcriptions still surface via the status bar's kFile icon instead).
    state.folder.visible = layout.show_folder;
    state.folder.icon = FooterIcon(FooterFocusItem::kFolder);

    state.sticky.visible = layout.show_sticky;
    state.sticky.icon = FooterIcon(FooterFocusItem::kSticky);

    state.archive.visible = layout.show_archive;
    state.archive.icon = FooterIcon(FooterFocusItem::kArchive);
    state.archive.selected = layout.archive_active;

    state.info.visible = layout.show_info;
    state.info.icon = FooterIcon(FooterFocusItem::kInfo);

    state.tag.visible = layout.show_tag;
    state.tag.icon = FooterIcon(FooterFocusItem::kTag);
    state.tag.disabled = layout.tag_disabled;

    state.mic.visible = layout.show_mic;
    state.mic.idle_icon = project_assets::GetIcon(EmbeddedIconId::kMicOff);
    state.mic.active_icon = project_assets::GetIcon(EmbeddedIconId::kMicOn);
    state.mic.active = IsMicActive();

    ApplyProjectedSelection(&state, projection.focused_item);
    return state;
}

esp_err_t UpdateDisplayState()
{
    return display_service::SetGlobalFooterState(BuildState());
}

esp_err_t UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode refresh_mode)
{
    return ui_refresh_runtime::Schedule(
        ui_refresh_runtime::SurfaceKey::kFooter, &UpdateDisplayState, refresh_mode);
}

esp_err_t UpdateDisplayStateAndRefreshNow(display_service::RefreshMode refresh_mode)
{
    ESP_RETURN_ON_ERROR(UpdateDisplayState(), "FooterRuntime", "set footer state failed");
    return display_service::RefreshCurrentScreen(refresh_mode);
}

}  // namespace footer_runtime
