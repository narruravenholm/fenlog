#ifndef DRAWN_ICONS_H_
#define DRAWN_ICONS_H_

#include "asset_types.h"

// Icons the Design master marks "new · drawn (stroke 2.2, round caps) until HD versions exist".
// The PNG asset generator is macOS-only, so these are rasterized once at first use from simple
// stroke primitives in the same 24-unit grid as the design SVGs, into regular 36×36 packed mono
// EmbeddedImageAssets. Any widget that draws an EmbeddedImageAsset can show them unchanged.
// Replace each with a generated HD icon once one exists.
enum class DrawnIconId : uint8_t {
    kInfo,
    kTag,
    kBell,
    kBellOff,
    kLoud,
    kQuiet,
    kArchive,
    kRestore,
    kBook,
    kLed,
    kSparkles,
    kChevronDown,
    kCount,
};

namespace drawn_icons {

inline constexpr int kSize = 36;

// Never null for a valid id; the bitmap lives for the program's lifetime.
const EmbeddedImageAsset* Get(DrawnIconId id);

}  // namespace drawn_icons

#endif  // DRAWN_ICONS_H_
