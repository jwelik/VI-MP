// Writes the values the map screen's documents follow (map_layout.h). Script thread, each frame.
#pragma once
#include "map_layout.h"

namespace map_screen {  // vimp.cpp includes this inside its own namespace

inline void tick() {
    using namespace ::map_layout;
    static int source = 0, entries[kValueCount]{};
    static bool tried = false, said = false;
    static State written;
    const State now = state();
    if (!tried) {
        tried = true;
        source = static_cast<int>(::gta::invoke<uint32_t>(0x8717141B28246B54ull, "", ::modsdk::pause_menu::name_hash(kSource)));  // DATABINDING_ADD_DATA_CONTAINER_FROM_PATH
        bool all = source != 0;
        for (size_t i = 0; source && i < kValueCount; ++i) {
            entries[i] = static_cast<int>(::gta::invoke<uint32_t>(0xD1358F29436A2C51ull, source, ::modsdk::pause_menu::name_hash(kValues[i]), value(now, i) ? 1 : 0));  // DATABINDING_ADD_DATA_BOOL
            all = all && entries[i] != 0;
        }
        written = now;
        logf("[map-screen] values %s", all ? "ready" : "unavailable: what a resource hides is fixed when the map first opens");
        if (!all) source = 0;
    }
    if (!source || now == written) return;
    for (size_t i = 0; i < kValueCount; ++i)
        if (value(now, i) != value(written, i)) ::gta::invoke<void>(0x6EFB988F547774B4ull, entries[i], value(now, i) ? 1 : 0);  // DATABINDING_WRITE_DATA_BOOL
    if (!said) logf("[map-screen] first change written (hidden %u)", now.hidden);
    said = true;
    written = now;
}

}  // namespace map_screen
