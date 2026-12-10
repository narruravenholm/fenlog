#ifndef SETTINGS_TOPICS_PAGE_COORDINATOR_H_
#define SETTINGS_TOPICS_PAGE_COORDINATOR_H_

#include <map>
#include <string>
#include <vector>

#include "epaper_ui/settings_topics_page.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"
#include "topic_service.h"

// Design S67 "Topics" (hub: Notes tags / Todo topics / Shopping categories) and S96/S97 (one
// section's topics). Every row is a top-level roving-focus item, then "+ Add by voice".
class SettingsTopicsPageCoordinator {
public:
    static constexpr int kHub = -1;
    static constexpr int kHubRowCount = 3;

    SettingsTopicsPageCoordinator();

    // kHub or a topic_service::Section value.
    void SetSection(int section) { section_ = section; }
    int section() const { return section_; }

    // (Re)builds the navigation model for `row_count` rows and focuses the first row.
    void Show(int row_count);
    // Rebuilds for a changed row count, keeping the focus position where possible.
    void Sync(int row_count);
    bool MoveFocus(int delta);
    bool SetFocusIndex(int index);
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const;
    // Focused row (hub: section index; section page: index into SectionTopics()), else -1.
    int FocusedTopicIndex() const;
    // The section's topics in display order: used (incl. pending delete) first, then suggested.
    std::vector<topic_service::Topic> SectionTopics(const topic_service::Snapshot& snapshot) const;
    int RowCount(const topic_service::Snapshot& snapshot) const;
    // A voice-added topic of this section failed: the list carries a focusable Retry row.
    bool HasFailedVoiceTopic() const;

    epaper_ui::SettingsTopicsPageState BuildState(const topic_service::Snapshot& snapshot) const;
    const page_navigation::NavigationModel& navigation_model() const { return navigation_model_; }
    const page_navigation::RovingFocus& focus() const { return focus_; }
    // Entries per topic id, shown next to each topic.
    void SetEntryCounts(std::map<std::string, int> counts) { entry_counts_ = std::move(counts); }

private:
    void RebuildNavigationModel(int row_count);

    int section_ = kHub;
    std::map<std::string, int> entry_counts_ = {};
    page_navigation::NavigationModel navigation_model_ =
        page_navigation::BuildSettingsTopicsPageNavigationModel(0);
    page_navigation::RovingFocus focus_{navigation_model_.item_count, 0};
};

#endif  // SETTINGS_TOPICS_PAGE_COORDINATOR_H_
