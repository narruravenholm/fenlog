#ifndef EPAPER_UI_ONBOARDING_PAGE_H_
#define EPAPER_UI_ONBOARDING_PAGE_H_

#include <cstdint>
#include <string>

#include "epaper_ui/carousel.h"
#include "epaper_ui/qr_code_view.h"
#include "epaper_ui/status_bar.h"

struct EmbeddedImageAsset;

namespace epaper_ui {

// "First setup" (nothing configured yet): how to reach the setup portal from a phone. Drawn by the
// onboarding page instead of the carousel while visible, so it needs no screen of its own.
struct FirstSetupState {
    bool visible = false;
    std::string ap_ssid = {};          // "Fenlog-Setup"
    QrCodeState wifi_qr = {};          // WIFI:S:<ap_ssid>;T:nopass;;
    std::string primary_address = {};  // "fenlog.local"
    std::string fallback_address = {}; // "192.168.4.1"
    std::string status_text = {};      // "Waiting for your phone …" / "Phone connected"

    bool operator==(const FirstSetupState& other) const = default;
};

// Optional block between a slide's body and its illustration: a QR code or a black icon tile on
// the left, a bold title and a few detail lines on the right (slide 5 server, slide 6 auto-sort).
struct OnboardingAsideState {
    bool visible = false;
    QrCodeState qr = {};
    const EmbeddedImageAsset* icon = nullptr;
    std::string title = {};
    std::string subtitle = {};     // grey, right under the title
    std::string detail = {};       // black
    std::string detail_note = {};  // grey, after the detail

    bool operator==(const OnboardingAsideState& other) const = default;
};

// First-run onboarding: a carousel of slides below the status bar. This composer draws the active
// slide's title + body + illustration into the carousel's content slot and the carousel chrome
// around it.
struct OnboardingPageState {
    int navigation_focus_index = -1;
    CarouselState carousel = {};
    std::string slide_title = {};
    std::string slide_body = {};
    const EmbeddedImageAsset* slide_image = nullptr;  // illustration drawn below the body
    OnboardingAsideState aside = {};
    FirstSetupState first_setup = {};

    bool operator==(const OnboardingPageState& other) const = default;
};

enum class OnboardingControl : uint8_t {
    kNone = 0,
    kClose,
    kPrev,
    kNext,
};

void DrawOnboardingPage(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        const OnboardingPageState& state,
                        const StatusBarState& status_bar_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_ONBOARDING_PAGE_H_
