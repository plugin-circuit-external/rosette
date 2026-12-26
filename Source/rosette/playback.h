/* Copyright 2026 Maddie Lim
 *
 * rosette is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * rosette is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with rosette.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cstring>

#include "sheet.h"
#include "address.h"
#include "column.h"
#include "channel.h"
#include "event.h"
#include "common.h"
#include "template.h"

namespace roset {

struct HostPlaybackState {
    bool isPlaying{};
    roset::BPM bpm{120};
    roset::PPQ ppq{};
    roset::SampleRate sampleRate{};
    std::size_t bufferSize{};
    bool hasCycle{};
    roset::PPQ cycleStart{};
    roset::PPQ cycleEnd{};
};

struct MidiMessage {
    roset::PPQ ppq{};
    int status{};
    int byte1{};
    int byte2{};
};

struct PluginCache {
    Sheet shadowSheet{};
};

struct PlaybackEvent {
    PPQ ppq{};
    juce::MidiMessage midiEvent{};
};

constexpr int PLAYBACK_CAPACITY = 4096;

struct PlaybackEventList {
    std::size_t size{};
    std::uint32_t version{};
    std::array<PlaybackEvent, PLAYBACK_CAPACITY> data{};
    
    bool push(const PlaybackEvent& ev) {
        if (size >= PLAYBACK_CAPACITY) {
            return false;
        }
        data[size++] = ev;
        return true;
    }
    
    const PlaybackEvent &at(std::size_t index) const {
        return data[index];
    }
    
    bool hasSameEvents(const PlaybackEventList &other) const {
        return size == other.size && std::equal(data.begin(), data.begin() + size, other.data.begin(), [](const PlaybackEvent &a, const PlaybackEvent &b) {
            return a.ppq == b.ppq && a.midiEvent.getRawDataSize() == b.midiEvent.getRawDataSize()
                && std::memcmp(a.midiEvent.getRawData(), b.midiEvent.getRawData(), a.midiEvent.getRawDataSize()) == 0;
        });
    }
};

using ChannelNote = point<NoteNumber, ChannelIndex>;

struct PlaybackData {
    PlaybackEventList events;
};

struct PlaybackState {
    std::uint32_t eventsVersion{};
    std::atomic<bool> endNotes{};
    std::array<std::bitset<128>, 16> soundingNotes{};
    
    bool isPlaying{};
    bool needsResync{};
    std::size_t listPos{};
    juce::SortedSet<ChannelNote> activeNotes{};
    PPQ lastPPQ{};
    PPQ lastBeatLength{};
};

struct NoteColControl {
    juce::Optional<int> lastNote{};
    juce::Optional<int> lastInstrument{};
    juce::Optional<int> lastVelocity{};
};

struct MIDIChannelControl {
    juce::Optional<int> lastProgram;
    float pitchWheelAmount = 0;
    float noteSlideAmount = 0;
    float pitchWheelOffset = 0;
    float bendRange = 2;
    int modWheelAmount = 0;
    int rpnLSB = 0;
    int rpnMSB = 0;
    int dataLSB = 0;
    int dataMSB = 0;
    std::array<uint8_t, 128> cc{};
    int getRPN() const { return rpnMSB << 7 | rpnLSB; }
    int getData() const { return dataMSB << 7 | dataLSB; }
};

struct ChannelMIDIControl {
    int midiChannel{};
    std::vector<NoteColControl> noteCtrl{};
};

struct PlaybackMidiRenderState {
    int ticks{};
    double bpm{};
    int tickRate{};

    std::array<MIDIChannelControl, 16> midiCtrl{};
    std::vector<ChannelMIDIControl> chanCtrl{};
};

}
