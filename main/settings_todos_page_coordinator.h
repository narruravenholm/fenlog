#ifndef SETTINGS_TODOS_PAGE_COORDINATOR_H_
#define SETTINGS_TODOS_PAGE_COORDINATOR_H_

#include <string>

#include "epaper_ui/settings_todos_page.h"
#include "feature_flags.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"

// Settings > Features (design S69). Rows in focus order.
enum class FeaturesRow : int {
    kNotes = 0,
    kTodos,
    kReminders,
    kShopping,
    kFollowUp,
    kArticles,
    kBooks,
    kAutoTopics,
    kSuggestTags,
    kArchiveAfter,
    kArchiveKeep,
    kCount,
};

struct FeaturesValues {
    feature_flags::Flags flags = {};
    int archive_after_days = 1;
    int archive_keep_days = 14;
};

class SettingsTodosPageCoordinator {
public:
    SettingsTodosPageCoordinator();

    void Show();
    bool MoveFocus(int delta);
    bool SetFocusIndex(int index);
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const;
    // Focused row, or kCount when the focus is on the footer.
    FeaturesRow FocusedRow() const;

    epaper_ui::SettingsTodosPageState BuildState(const FeaturesValues& values) const;

    const page_navigation::NavigationModel& navigation_model() const { return navigation_model_; }
    const page_navigation::RovingFocus& focus() const { return focus_; }

private:
    page_navigation::NavigationModel navigation_model_ =
        page_navigation::BuildSettingsTodosPageNavigationModel(
            static_cast<int>(FeaturesRow::kCount));
    page_navigation::RovingFocus focus_{navigation_model_.item_count, 0};
};

// "after 1 day" / "after 3 days" / "never"; "14 days" / "forever".
std::string FeaturesDaysText(int days, bool after);

#endif  // SETTINGS_TODOS_PAGE_COORDINATOR_H_
