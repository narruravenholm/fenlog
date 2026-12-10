#ifndef PAGE_NAVIGATION_NAVIGATION_MODEL_H_
#define PAGE_NAVIGATION_NAVIGATION_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace page_navigation {

enum class NavigationScope : uint8_t {
    kSettings = 0,
    kWifi,
    kTime,
    kDashboard,
    kTopicsBrowse,
    kTopicEntries,
    kTopicSummary,
    kNotes,
    kTodos,
    kFollowUp,
    kDetails,
    kOnboarding,
    kSettingsStorage,
    kSettingsTodos,
    kSettingsTopics,
    kSettingsAbout,
    kBookList,
    kShopping,
};

enum class NavigationItemSection : uint8_t {
    kNone = 0,
    kFooter,
    kSettingsPageMenu,
    kWifiPageControls,
    kTimePageControls,
    kDashboardPageMenu,
    kTopicsBrowsePageControls,
    kTopicEntriesPageTimelineGroups,
    kTopicEntriesPageControls,
    kTopicSummaryPageControls,
    kNotesPageTimelineGroups,
    kTodosPageControls,
    kTodosPageTimelineGroups,
    kFollowUpPageTimelineGroups,
    kDetailsPageControls,
    kOnboardingPageControls,
    kSettingsStoragePageControls,
    kSettingsTodosPageControls,
    kSettingsTopicsPageControls,
    kSettingsAboutPageControls,
    kBookListPageControls,
    kShoppingPageTimelineGroups,
};

enum class NavigationItemRole : uint8_t {
    kUnknown = 0,
    kFooterHome,
    kFooterSettings,
    kFooterWifi,
    kFooterTime,
    kFooterSticky,
    kFooterArchive,
    kFooterInfo,
    kFooterTag,
    kSettingsMenuNetwork,
    kSettingsMenuTime,
    kSettingsMenuStorage,
    kSettingsMenuTodos,
    kSettingsMenuTopics,
    kSettingsMenuAbout,
    kSettingsMenuSounds,
    kSettingsMenuFeatures,
    kSettingsMenuSync,
    kSettingsManualOnboardingButton,
    kWifiPageRow,
    kTimePageClock24,
    kTimePageTimezone,
    kTimePageInternet,
    kTimePageLastSet,
    kTimePageHour,
    kTimePageMinute,
    kTimePageMeridiem,
    kTimePageMonth,
    kTimePageDay,
    kTimePageYear,
    kTimePageSave,
    kTimePageBackButton,
    kSettingsStorageEnableOtgButton,
    kSettingsStorageFormatSdButton,
    kSettingsStorageBackButton,
    kSettingsTodosArchiveAfterInput,
    kSettingsTodosBackButton,
    // Settings > Features (design S69): one item per card row, item_index = row.
    kSettingsTodosRow,
    kSettingsTopicsTopicRow,
    kSettingsTopicsNewTopicButton,
    kSettingsTopicsBackButton,
    kSettingsAboutChangelogButton,
    kSettingsAboutBackButton,
    kDashboardMenuItem,
    kTopicsBrowseTopicRow,
    kTopicEntriesTimelineGroup,
    kTopicEntriesBackButton,
    kTopicEntriesSummarizeButton,
    kTopicSummaryPageScrollContainer,
    kTopicSummaryPageBackButton,
    kTopicSummaryPageGetSummaryButton,
    kNotesPageTimelineGroup,
    // Black "alarm due" card at the top of the Todos timeline (only while an alarm is due).
    kTodosPageDueCard,
    kTodosPageTimelineGroup,
    kFollowUpPageTimelineGroup,
    kDetailsPageScrollContainer,
    kDetailsPageEditTopicsButton,
    kDetailsPageBackButton,
    kDetailsPageTranscribeButton,
    kOnboardingPageClose,
    kOnboardingPagePrev,
    kOnboardingPageNext,
    kBookListBookRow,
    kShoppingPageTimelineGroup,
};

struct NavigationItemDescriptor {
    NavigationItemSection section = NavigationItemSection::kNone;
    NavigationItemRole role = NavigationItemRole::kUnknown;
    int item_index = -1;
};

struct NavigationModel {
    NavigationScope scope = NavigationScope::kSettings;
    std::vector<NavigationItemDescriptor> items = {};
    int item_count = 0;

    const NavigationItemDescriptor* ItemAt(int index) const;
    int IndexOfRole(NavigationItemRole role) const;
    bool IsRoleSelected(int selected_index, NavigationItemRole role) const;
};

NavigationModel BuildSettingsPageNavigationModel();
NavigationModel BuildWifiPageNavigationModel(int row_count);
NavigationModel BuildTimePageNavigationModel();
NavigationModel BuildSettingsStoragePageNavigationModel();
NavigationModel BuildSettingsTodosPageNavigationModel(int row_count);
NavigationModel BuildSettingsTopicsPageNavigationModel(int topic_count);
NavigationModel BuildSettingsAboutPageNavigationModel();
// hidden_mask: bit per dashboard menu slot that Settings > Features switched off.
NavigationModel BuildDashboardPageNavigationModel(uint8_t hidden_mask = 0);
NavigationModel BuildTopicsBrowsePageNavigationModel(int topic_count);
// with_summarize adds a focusable Summarize button (shown only once the topic has at least one
// entry), same shape as BuildDetailsPageNavigationModel's with_transcribe.
NavigationModel BuildTopicEntriesPageNavigationModel(int timeline_group_count,
                                                     bool with_summarize = false);
NavigationModel BuildTopicSummaryPageNavigationModel();
NavigationModel BuildNotesPageNavigationModel(int timeline_group_count);
NavigationModel BuildShoppingPageNavigationModel(int timeline_group_count);
NavigationModel BuildTodosPageNavigationModel(int timeline_group_count, bool has_due_card);
NavigationModel BuildFollowUpPageNavigationModel(int timeline_group_count);
// with_transcribe adds a focusable Transcribe button (shown only for audio-only recordings that
// have no transcript yet); when false the page has just the Back button.
NavigationModel BuildDetailsPageNavigationModel(bool with_transcribe = false);
NavigationModel BuildOnboardingPageNavigationModel();
NavigationModel BuildBookListPageNavigationModel(int book_count);

}  // namespace page_navigation

#endif  // PAGE_NAVIGATION_NAVIGATION_MODEL_H_
