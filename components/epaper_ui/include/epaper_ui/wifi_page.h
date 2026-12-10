#ifndef EPAPER_UI_WIFI_PAGE_H_
#define EPAPER_UI_WIFI_PAGE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/qr_code_view.h"
#include "epaper_ui/settings_card_list.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// Settings > Network. Design S61 (WI-FI, SAVED, ACCESS POINT, SERVER cards) and its sub page
// S61c "Network – no server" (AI features, Gemini key, what works with the key only, and a QR to
// the server guide). `list` holds the cards; the two custom blocks of S61c are drawn here.
struct WifiFeatureLine {
    std::string text = {};
    bool available = false;  // check mark; otherwise a dash, grey and struck through

    bool operator==(const WifiFeatureLine& other) const = default;
};

struct WifiPageState {
    int navigation_focus_index = -1;
    std::string title_text = "Network";
    SettingsCardListState list = {};
    bool server_page = false;
    std::vector<WifiFeatureLine> key_only_features = {};
    QrCodeState guide_qr = {};
    std::string guide_text = {};

    bool operator==(const WifiPageState& other) const = default;
};

void DrawWifiPage(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const WifiPageState& state,
                  const StatusBarState& status_bar_state,
                  const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_WIFI_PAGE_H_
