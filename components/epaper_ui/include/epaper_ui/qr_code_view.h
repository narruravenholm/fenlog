#ifndef EPAPER_UI_QR_CODE_VIEW_H_
#define EPAPER_UI_QR_CODE_VIEW_H_

#include <cstdint>
#include <vector>

#include "epaper_ui/overlay_geometry.h"

namespace epaper_ui {

// An already-encoded QR matrix (see components/qr_encoder). epaper_ui only draws it, so it stays
// independent of the encoder.
struct QrCodeState {
    int size = 0;                  // modules per side; 0 = nothing to draw
    std::vector<uint8_t> modules;  // size*size, row-major, 1 = dark

    bool operator==(const QrCodeState& other) const = default;
};

// Draws the code centred in `bounds` with whole-pixel modules (crisp on e-paper) and the 4-module
// white quiet zone the spec requires. Returns the rect actually covered.
UiRect DrawQrCode(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const UiRect& bounds,
                  const QrCodeState& state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_QR_CODE_VIEW_H_
