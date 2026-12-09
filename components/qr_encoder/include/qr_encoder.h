#ifndef QR_ENCODER_H_
#define QR_ENCODER_H_

#include <cstdint>
#include <string>
#include <vector>

// Minimal QR Code (Model 2) encoder: byte mode, error correction level M, versions 1-10
// (up to 213 bytes) -- enough for setup URLs, Wi-Fi join strings and pairing codes. Pure C++, no
// ESP-IDF dependency, so it also builds on the host. Follows ISO/IEC 18004 (same structure as
// Project Nayuki's reference encoder).
namespace qr_encoder {

struct QrMatrix {
    int size = 0;                  // modules per side (21 for version 1), 0 = encoding failed
    std::vector<uint8_t> modules;  // size*size, row-major, 1 = dark

    bool Dark(int x, int y) const
    {
        return x >= 0 && y >= 0 && x < size && y < size &&
               modules[static_cast<size_t>(y) * size + x] != 0;
    }
};

QrMatrix Encode(const std::string& text);

// "WIFI:S:<ssid>;T:nopass;;" (or WPA with a password), escaping \ ; , : " as the format requires.
std::string WifiJoinPayload(const std::string& ssid, const std::string& password);

}  // namespace qr_encoder

#endif  // QR_ENCODER_H_
