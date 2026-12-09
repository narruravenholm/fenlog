#include "epaper_ui/qr_code_view.h"

#include <algorithm>

#include "design_tokens.h"
#include "render_utils.h"

namespace epaper_ui {

UiRect DrawQrCode(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const UiRect& bounds,
                  const QrCodeState& state)
{
    constexpr int kQuietZone = 4;
    if (framebuffer == nullptr || state.size <= 0 ||
        state.modules.size() != static_cast<size_t>(state.size) * state.size) {
        return {};
    }
    const int total = state.size + (2 * kQuietZone);
    const int module = std::min(bounds.width, bounds.height) / total;
    if (module <= 0) {
        return {};
    }
    const int side = module * total;
    const UiRect area = {bounds.x + (bounds.width - side) / 2, bounds.y + (bounds.height - side) / 2,
                         side, side};
    FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height, area,
                     design::color::kWhite);
    for (int y = 0; y < state.size; ++y) {
        for (int x = 0; x < state.size; ++x) {
            if (state.modules[static_cast<size_t>(y) * state.size + x] == 0) {
                continue;
            }
            FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                             {area.x + (kQuietZone + x) * module, area.y + (kQuietZone + y) * module,
                              module, module},
                             design::color::kBlack);
        }
    }
    return area;
}

}  // namespace epaper_ui
