#ifndef WIFI_PAGE_COORDINATOR_H_
#define WIFI_PAGE_COORDINATOR_H_

#include <string>
#include <vector>

#include "epaper_ui/wifi_page.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"
#include "wifi_service.h"

// Settings > Network (design S61), its "no server" sub page (S61c) and Settings > Sync in its
// no-server state (S80b, everything greyed). Rows in focus order.
enum class NetworkRow : int {
    // S61
    kWifi = 0,
    kAutoSwitch,
    kSavedNetwork,
    kAddNetwork,
    kAccessPoint,
    kAccessPointName,
    kServer,
    // S61c
    kGeminiOnly,
    kConnectServer,
    kGeminiKey,
    kChangeKey,
    kNone,
};

enum class NetworkPage : uint8_t { kNetwork = 0, kServer, kSync };

struct NetworkValues {
    wifi_service::UiState wifi = {};
    bool auto_switch = true;
    bool gemini_key_set = false;
    std::string gemini_key_last4 = {};
};

class WifiPageCoordinator {
public:
    WifiPageCoordinator();

    void Refresh(const NetworkValues& values);
    void Show();
    bool MoveFocus(int delta);
    bool SetFocusIndex(int index);
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const;
    NetworkRow FocusedRow() const;

    // S61 <-> S61c, and the Sync page. Returns false when already there.
    bool OpenServerPage();
    bool CloseServerPage();
    bool OpenSyncPage();
    NetworkPage page() const { return page_; }

    epaper_ui::WifiPageState BuildState() const;

    const page_navigation::NavigationModel& navigation_model() const { return navigation_model_; }
    const page_navigation::RovingFocus& focus() const { return focus_; }

private:
    void RebuildRows();

    NetworkValues values_ = {};
    NetworkPage page_ = NetworkPage::kNetwork;
    std::vector<NetworkRow> rows_ = {};
    page_navigation::NavigationModel navigation_model_ =
        page_navigation::BuildWifiPageNavigationModel(0);
    page_navigation::RovingFocus focus_{navigation_model_.item_count, 0};
};

#endif  // WIFI_PAGE_COORDINATOR_H_
