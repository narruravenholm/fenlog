#include "time_page_coordinator.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "feature_flags.h"

namespace {

using page_navigation::NavigationItemRole;

// Splits "a<sep>b<sep>c" into up to 3 parts; missing parts are empty.
std::array<std::string, 3> Split3(const std::string& text, char sep)
{
    std::array<std::string, 3> parts = {};
    size_t start = 0;
    for (int i = 0; i < 3; ++i) {
        const size_t end = text.find(sep, start);
        parts[static_cast<size_t>(i)] =
            text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return parts;
}

std::string Pad2(int value)
{
    char buffer[8] = {};
    std::snprintf(buffer, sizeof(buffer), "%02d", value);
    return std::string(buffer);
}

}  // namespace

TimePageCoordinator::TimePageCoordinator() = default;

void TimePageCoordinator::LoadFromSnapshot(const timezone_service::Snapshot& snapshot)
{
    timezone_name_ = snapshot.settings.timezone_name;

    timezone_description_ = timezone_name_;
    for (const timezone_service::TimezoneInfo& info : timezones_) {
        if (info.name == timezone_name_) {
            timezone_description_ = info.description.empty() ? info.name : info.description;
            break;
        }
    }
    for (char& ch : timezone_description_) {
        if (ch == '_') {
            ch = ' ';  // "Central_Europe" -> "Central Europe"
        }
    }

    const std::array<std::string, 3> date = Split3(snapshot.runtime.current_date, '-');
    year_ = date[0];
    month_ = date[1];
    day_ = date[2];

    const std::array<std::string, 3> time = Split3(snapshot.runtime.current_time, ':');
    hour_ = Pad2(std::atoi(time[0].c_str()));
    minute_ = time[1].empty() ? std::string("00") : time[1];
}

void TimePageCoordinator::RefreshFromService(
    const timezone_service::Snapshot& snapshot,
    const std::vector<timezone_service::TimezoneInfo>& timezones)
{
    timezones_ = timezones;
    internet_enabled_ = snapshot.settings.enabled;
    last_sync_epoch_ = snapshot.runtime.last_network_sync_epoch;
    if (!user_edited_) {
        LoadFromSnapshot(snapshot);
    }
}

void TimePageCoordinator::PrepareForShow()
{
    user_edited_ = false;
    focus_.Configure(navigation_model_.item_count, 0);
}

bool TimePageCoordinator::MoveFocus(int delta)
{
    if (delta == 0) {
        return false;
    }
    return focus_.Move(delta);
}

bool TimePageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool TimePageCoordinator::IsRoleFocused(NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

NavigationItemRole TimePageCoordinator::FocusedRole() const
{
    const page_navigation::NavigationItemDescriptor* item =
        navigation_model_.ItemAt(focus_.index());
    return item != nullptr ? item->role : NavigationItemRole::kUnknown;
}

int TimePageCoordinator::SelectedTimezoneIndex() const
{
    for (size_t index = 0; index < timezones_.size(); ++index) {
        if (timezones_[index].name == timezone_name_) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void TimePageCoordinator::SetTimezoneByIndex(int index)
{
    if (index < 0 || index >= static_cast<int>(timezones_.size())) {
        return;
    }
    timezone_name_ = timezones_[static_cast<size_t>(index)].name;
    timezone_description_ = timezones_[static_cast<size_t>(index)].description.empty()
                                ? timezones_[static_cast<size_t>(index)].name
                                : timezones_[static_cast<size_t>(index)].description;
    user_edited_ = true;
}

void TimePageCoordinator::SetHour(const std::string& value)
{
    hour_ = value;
    user_edited_ = true;
}

void TimePageCoordinator::SetMinute(const std::string& value)
{
    minute_ = value;
    user_edited_ = true;
}

void TimePageCoordinator::SetMonth(const std::string& value)
{
    month_ = value;
    user_edited_ = true;
}

void TimePageCoordinator::SetDay(const std::string& value)
{
    day_ = value;
    user_edited_ = true;
}

void TimePageCoordinator::SetYear(const std::string& value)
{
    year_ = value;
    user_edited_ = true;
}

void TimePageCoordinator::MarkSaved()
{
    user_edited_ = false;
}

timezone_service::SettingsPatch TimePageCoordinator::BuildSettingsPatch() const
{
    timezone_service::SettingsPatch patch = {};
    patch.has_timezone_name = true;
    patch.timezone_name = timezone_name_;
    if (!internet_enabled_) {
        patch.has_manual_datetime = true;
        patch.manual_date = year_ + "-" + month_ + "-" + day_;
        patch.manual_time = Pad2(std::atoi(hour_.c_str()) % 24) + ":" +
                            (minute_.empty() ? std::string("00") : minute_);
    }
    return patch;
}

namespace {

// "today 06:02", "yesterday 21:40", "Dec 07 06:02"; "never" when the clock was never synced.
std::string LastSetText(uint32_t epoch, bool use_24h)
{
    if (epoch == 0) {
        return "never";
    }
    const std::time_t when = static_cast<std::time_t>(epoch);
    const std::time_t now = std::time(nullptr);
    std::tm w = {};
    std::tm n = {};
    localtime_r(&when, &w);
    localtime_r(&now, &n);
    char clock[16] = {};
    std::strftime(clock, sizeof(clock), use_24h ? "%H:%M" : "%I:%M %p", &w);
    std::string time_text = clock;
    if (!use_24h && time_text.size() > 1 && time_text[0] == '0') {
        time_text.erase(0, 1);
    }
    const int day_diff = (n.tm_year - w.tm_year) * 366 + (n.tm_yday - w.tm_yday);
    if (day_diff == 0) {
        return "today " + time_text;
    }
    if (day_diff == 1) {
        return "yesterday " + time_text;
    }
    char date[16] = {};
    std::strftime(date, sizeof(date), "%b %d", &w);
    return std::string(date) + " " + time_text;
}

}  // namespace

epaper_ui::TimePageState TimePageCoordinator::BuildState() const
{
    const bool use_24h = feature_flags::Get().clock_24h;
    epaper_ui::TimePageState state = {};
    state.navigation_focus_index = focus_.index();
    state.list.section_gap = 20;
    state.list.compact_toggles = true;
    state.list.scrollbar = true;

    using epaper_ui::SettingsCardAccessory;
    epaper_ui::SettingsCardSection clock = {.title = "Clock"};
    clock.rows.push_back({.label = "24-hour clock",
                          .accessory = SettingsCardAccessory::kToggle,
                          .toggle_on = use_24h});
    clock.rows.push_back({.label = "Time zone",
                          .value = timezone_name_.empty() ? "not set" : timezone_name_,
                          .accessory = SettingsCardAccessory::kChevron});
    state.list.sections.push_back(std::move(clock));

    epaper_ui::SettingsCardSection source = {.title = "Time source"};
    source.rows.push_back({.label = "Set from internet",
                           .accessory = SettingsCardAccessory::kToggle,
                           .toggle_on = internet_enabled_});
    source.rows.push_back({.label = "Last set", .value = LastSetText(last_sync_epoch_, use_24h)});
    state.list.sections.push_back(std::move(source));

    epaper_ui::SettingsCardSection manual = {.title = "Manual time"};
    manual.kind = epaper_ui::SettingsCardSectionKind::kCustom;
    manual.custom_height = 128;
    manual.custom_focus_count = 5;
    state.list.sections.push_back(std::move(manual));

    epaper_ui::SettingsCardSection save = {};
    save.kind = epaper_ui::SettingsCardSectionKind::kButton;
    save.button_label = "Save";
    save.note = "Manual time is only used when\n\"Set from internet\" is off.";
    state.list.sections.push_back(std::move(save));

    state.fields = {hour_, minute_, day_, month_, year_};
    const int focus = focus_.index();
    state.list.selected_index = focus < 10 ? focus : -1;
    state.focused_field = focus >= 4 && focus < 9 ? focus - 4 : -1;
    return state;
}
