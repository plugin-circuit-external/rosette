// What the plugin (module.wasm) and the editor (ui.wasm) tell each other beside states, as frames of the kit's protocol.
#pragma once

#include "rosette/playback.h"
#include "rosette/savedata.h"

#include <wclap_juce/protocol.h>

namespace rosette_sync
{
enum Type : std::uint8_t
{
    kPlayback = juce::webclap::protocol::firstPluginType, // module to page: roset::HostPlaybackState, the same in both 32-bit programs
    kIncoming, // module to page: roset::MidiMessage, a note for the step input
    kSwitches, // both ways: u8, the three switches, which no state has
    kPlay      // page to module: 3 bytes, a note the editor plays. A MIDI frame would come back as step input
};

inline std::uint8_t getSwitches (const roset::PluginEditorState& s)
{
    return (std::uint8_t) ((s.enableStepInput ? 1 : 0) | (s.enableMidiStepInput ? 2 : 0) | (s.enableMidiVelocityInput ? 4 : 0));
}

inline void setSwitches (roset::PluginEditorState& s, std::uint8_t switches)
{
    s.enableStepInput = (switches & 1) != 0;
    s.enableMidiStepInput = (switches & 2) != 0;
    s.enableMidiVelocityInput = (switches & 4) != 0;
}
} // namespace rosette_sync
