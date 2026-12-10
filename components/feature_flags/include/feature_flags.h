#ifndef FEATURE_FLAGS_H_
#define FEATURE_FLAGS_H_

#include "esp_err.h"

// Settings > Features (and the inline Sounds toggle), persisted in NVS namespace "features".
// Switched-off sections disappear from Home; Todos off also hides the lock screen TO-DO list.
// Notes is always on and has no flag.
namespace feature_flags {

struct Flags {
    bool todos = true;
    bool todo_alarms = true;
    bool shopping = true;
    bool follow_up = true;
    bool books = true;
    // AI files every recording under a topic / tag / category of its section (design S69 "Auto
    // topics + tags"). Off: entries stay unsorted.
    bool auto_topics = true;
    // AI may propose new tags (shown as "suggested" in the tag lists).
    bool suggest_tags = true;
    // Settings > Time > 24-hour clock (status bar, lock screen, todo times). Off = 12h AM/PM.
    bool clock_24h = false;
    // Settings > Network > Switch automatically: reconnect to the saved network on its own.
    bool wifi_auto_switch = true;
    // UI sounds (clicks, lock, popups). Off by default (Battery board: no lock sound).
    bool sounds = false;

    bool operator==(const Flags& other) const = default;
};

// Loads the flags from NVS (defaults when nothing is stored). Call after nvs_flash_init.
esp_err_t Init();
Flags Get();
// Persists and applies the flags; the change handler (if any) runs afterwards.
esp_err_t Set(const Flags& flags);

// True once a Fenlog server is connected. There is no server support yet, so the device runs
// in "Gemini key only" mode: Gemini transcribes, and every recording stays in the list it was
// recorded in (Todos land in Unsorted, Shopping items uncategorized) -- no AI sorting, no day
// read from the text, no tags. The server adds those.
inline bool ServerConnected()
{
    return false;
}

using ChangeHandler = void (*)(const Flags& flags);
void SetChangeHandler(ChangeHandler handler);

}  // namespace feature_flags

#endif  // FEATURE_FLAGS_H_
