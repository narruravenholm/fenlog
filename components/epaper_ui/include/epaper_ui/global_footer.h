#ifndef EPAPER_UI_GLOBAL_FOOTER_H_
#define EPAPER_UI_GLOBAL_FOOTER_H_

#include <cstdint>
#include <string>

#include "epaper_ui/overlay_geometry.h"

struct EmbeddedImageAsset;

namespace epaper_ui {

enum class GlobalFooterItemId : uint8_t {
    kNone = 0,
    kHome,
    kSettings,
    kWifi,
    kTime,
    kFolder,
    kMic,
    kSticky,
    kArchive,
    kInfo,
    kTag,
};

struct FooterButtonState {
    bool visible = false;
    bool selected = false;
    bool disabled = false;  // drawn grey (the feature needs a server)
    const EmbeddedImageAsset* icon = nullptr;
    // Small numeric badge overlaid on this button's icon (e.g. a pending-work count).
    bool shows_badge = false;
    std::string badge_text = {};
};

struct FooterMicState {
    bool visible = true;
    bool active = false;
    bool selected = false;
    const EmbeddedImageAsset* idle_icon = nullptr;
    const EmbeddedImageAsset* active_icon = nullptr;
};

struct GlobalFooterState {
    bool visible = false;
    FooterButtonState home = {};
    FooterButtonState settings = {};
    FooterButtonState wifi = {};
    FooterButtonState time = {};
    FooterButtonState folder = {};
    FooterButtonState sticky = {};
    // Page-specific buttons next to Home (Todos: Archive + Info). Drawn in this order:
    // Home, Archive, Info, then the Home-screen set.
    FooterButtonState archive = {};
    FooterButtonState info = {};
    // Topic/tag editor of the page (Notes tags, Shopping categories). Drawn between Archive and Info.
    FooterButtonState tag = {};
    FooterMicState mic = {};
};

UiRect GlobalFooterBounds(int portrait_width, int portrait_height, const GlobalFooterState& state);
UiRect GlobalFooterItemBounds(int portrait_width,
                              int portrait_height,
                              const GlobalFooterState& state,
                              GlobalFooterItemId item);
UiRect GlobalFooterItemVisualBounds(int portrait_width,
                                    int portrait_height,
                                    const GlobalFooterState& state,
                                    GlobalFooterItemId item);
void DrawGlobalFooter(uint8_t* framebuffer,
                      int raw_width,
                      int raw_height,
                      int portrait_width,
                      int portrait_height,
                      const GlobalFooterState& state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_GLOBAL_FOOTER_H_
