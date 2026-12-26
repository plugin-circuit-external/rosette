// What the plugin (module.wasm) and the editor (ui.wasm) tell each other beside states, as frames of the kit's protocol.
#pragma once

#include "rosette/playback.h"

#include <wclap_juce/protocol.h>

namespace rosette_sync
{
enum Type : std::uint8_t
{
    kPlayback = juce::webclap::protocol::firstPluginType, // module to page: roset::HostPlaybackState, the same in both 32-bit programs
    kIncoming, // module to page: roset::MidiMessage, a note for the step input
    kPlay      // page to module: 3 bytes, a note the editor plays. A MIDI frame would come back as step input
};
} // namespace rosette_sync
