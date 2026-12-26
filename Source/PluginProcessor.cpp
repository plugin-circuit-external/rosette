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

#include "PluginProcessor.h"
#if ! ROSETTE_HEADLESS
#include "PluginEditor.h"
#endif
#include <cmath>

//==============================================================================
RosetteAudioProcessor::RosetteAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
: AudioProcessor (BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
                  .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
#endif
                  .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
#endif
                  )
#endif
{
    m_midiMessageBuffer = std::make_unique<RosetteMidiMessageBuffer>(512);
    m_midiOutMessageBuffer = std::make_unique<JuceMidiMessageBuffer>(512);
    setupDefaultState();
}

RosetteAudioProcessor::~RosetteAudioProcessor()
{
}

//==============================================================================
const juce::String RosetteAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool RosetteAudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool RosetteAudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool RosetteAudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double RosetteAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int RosetteAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
    // so this should be at least 1, even if you're not really implementing programs.
}

int RosetteAudioProcessor::getCurrentProgram()
{
    return 0;
}

void RosetteAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String RosetteAudioProcessor::getProgramName (int index)
{
    return {};
}

void RosetteAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void RosetteAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Use this method as the place to do any pre-playback
    // initialisation that you need..
    m_processedMidi.ensureSize(65536);
    reset();
}

void RosetteAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

void RosetteAudioProcessor::reset()
{
    // The next block ends the notes that sound and starts again
    m_pbState.endNotes = true;
}

void RosetteAudioProcessor::endNotes(int sampleNum)
{
    for (int channel = 0; channel < 16; ++channel) {
        auto &notes = m_pbState.soundingNotes[channel];
        for (int note = 0; notes.any() && note < 128; ++note) {
            if (notes[note]) m_processedMidi.addEvent(juce::MidiMessage::noteOff(channel + 1, note), sampleNum);
            notes[note] = false;
        }
    }
    // All notes off
    m_processedMidi.addEvent(juce::MidiMessage::controllerEvent(1, 123, 0), sampleNum);
}

void RosetteAudioProcessor::addEvent(const juce::MidiMessage &message, int sampleNum)
{
    m_processedMidi.addEvent(message, sampleNum);
    m_pbState.soundingNotes[message.getChannel() - 1][message.getNoteNumber()] = message.isNoteOn();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool RosetteAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
#if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
#else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    
    // This checks if the input layout matches the output layout
#if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
#endif
    
    return true;
#endif
}
#endif

void RosetteAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    farbot::RealtimeObject<roset::PlaybackEventList, farbot::RealtimeObjectOptions::nonRealtimeMutatable>::ScopedAccess<farbot::ThreadType::realtime> eventList(m_playbackEventsRT);
    if (m_pbState.eventsVersion != eventList->version) {
        m_pbState.eventsVersion = eventList->version;
        m_pbState.needsResync = true;
    }
    
    roset::HostPlaybackState newHostPlaybackState{};
    
    auto sampleCount = buffer.getNumSamples();
    auto sampleRate = getSampleRate();
    newHostPlaybackState.bufferSize = sampleCount;
    newHostPlaybackState.sampleRate = sampleRate;
    buffer.clear();
    auto &processedMidi = m_processedMidi;
    processedMidi.clear();
    if (m_pbState.endNotes.exchange(false) && m_pbState.isPlaying) {
        m_pbState.isPlaying = false;
        endNotes(0);
    }
    
    roset::PPQ beatLength{};
    roset::PPQ basePPQ{};
    
    const auto playhead = getPlayHead();
    const auto pos = playhead != nullptr ? playhead->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>{};
    auto eventCount = eventList->size;
    if (pos.hasValue()) {
        
        
        // realtime state
        newHostPlaybackState.isPlaying = pos->getIsPlaying();
        newHostPlaybackState.hasCycle = pos->getIsLooping();
        if (pos->getBpm().hasValue()) {
            newHostPlaybackState.bpm = *pos->getBpm();
        }
        if (pos->getPpqPosition().hasValue()) {
            basePPQ = *pos->getPpqPosition();
            newHostPlaybackState.ppq = basePPQ;
        }
        if (pos->getLoopPoints().hasValue()) {
            auto loopPoints = *pos->getLoopPoints();
            newHostPlaybackState.cycleStart = loopPoints.ppqStart;
            newHostPlaybackState.cycleEnd = loopPoints.ppqEnd;
        }
    }
    
    const bool canPlay = pos.hasValue() && pos->getIsPlaying() && pos->getPpqPosition().hasValue() && std::isfinite(basePPQ)
        && pos->getBpm().hasValue() && std::isfinite(newHostPlaybackState.bpm) && newHostPlaybackState.bpm > 0 && sampleRate > 0;
    
    if (!m_pbState.isPlaying && canPlay) {
        // begin playback
        m_pbState.isPlaying = true;
        m_pbState.needsResync = true;
    } else if (m_pbState.isPlaying && !canPlay) {
        m_pbState.isPlaying = false;
        m_pbState.listPos = 0;
        m_pbState.lastPPQ = 0;
        endNotes(0);
    }
    
    if (m_pbState.isPlaying) {
        const auto samplesPerBeat = 60.0 / newHostPlaybackState.bpm * sampleRate;
        beatLength = sampleCount / samplesPerBeat;
        
        // Rounds down, but not by a whole sample because of the last digits of a position that lies on a sample.
        // What lies on the end of a block belongs to the next one.
        const auto sampleAt = [samplesPerBeat](roset::PPQ t, roset::PPQ blockStart) {
            return std::floor((t - blockStart) * samplesPerBeat + 1.0e-3);
        };
        
        // attempt to detect a seek
        if (basePPQ < m_pbState.lastPPQ || basePPQ > m_pbState.lastPPQ + m_pbState.lastBeatLength * 2) {
            m_pbState.needsResync = true;
        }
        m_pbState.lastPPQ = basePPQ;
        m_pbState.lastBeatLength = beatLength;
        
        if (m_pbState.needsResync) {
            m_pbState.needsResync = false;
            endNotes(0);
            
            // skip event
            m_pbState.listPos = 0;
            while (m_pbState.listPos < eventCount && sampleAt(eventList->at(m_pbState.listPos).ppq, basePPQ) < 0) {
                ++m_pbState.listPos;
            }
        }
        
        // Plays the events before a sample of this block, which starts at blockStart
        const auto playUntil = [&](double endSample, roset::PPQ blockStart) {
            while (m_pbState.listPos < eventCount) {
                const auto &ev = eventList->at(m_pbState.listPos);
                const auto sampleNum = sampleAt(ev.ppq, blockStart);
                if (sampleNum >= endSample) break;
                addEvent(ev.midiEvent, static_cast<int>(std::max(0.0, sampleNum)));
                ++m_pbState.listPos;
            }
        };
        
        // If the cycle's end isn't in this block, the host starts the next one at the cycle's start or plays past the cycle
        const auto cycleStart = newHostPlaybackState.cycleStart;
        const auto cycleEnd = newHostPlaybackState.cycleEnd;
        const auto cycleEndSample = sampleAt(cycleEnd, basePPQ);
        if (newHostPlaybackState.hasCycle && cycleEnd > cycleStart && cycleEndSample > 0 && cycleEndSample < sampleCount) {
            playUntil(cycleEndSample, basePPQ);
            endNotes(static_cast<int>(cycleEndSample));
            
            const auto minTAfterLoop = cycleStart - (cycleEnd - basePPQ);
            m_pbState.listPos = 0;
            while (m_pbState.listPos < eventCount && sampleAt(eventList->at(m_pbState.listPos).ppq, minTAfterLoop) < cycleEndSample) {
                ++m_pbState.listPos;
            }
            playUntil(sampleCount, minTAfterLoop);
            m_pbState.lastPPQ = minTAfterLoop;
        } else {
            playUntil(sampleCount, basePPQ);
        }
    }
    
    for (const auto metadata : midiMessages) {
        // passthrough any MIDI
        auto message = metadata.getMessage();
        const auto time = metadata.samplePosition;
        processedMidi.addEvent(message, time);
        
        int statusBase = message.getChannel() - 1;
        
        roset::PPQ ts = basePPQ + (static_cast<double>(metadata.samplePosition) / static_cast<double>(sampleCount)) * beatLength;
        if (message.isNoteOn()) {
            m_midiMessageBuffer->push({ .ppq = ts, .status = 0x90 + statusBase, .byte1 = message.getNoteNumber(), .byte2 = message.getVelocity() });
        } else if (message.isNoteOff()) {
            m_midiMessageBuffer->push({ .ppq = ts, .status = 0x80 + statusBase, .byte1 = message.getNoteNumber(), .byte2 = message.getVelocity() });
        }
        
        // debug, duplicate notes an octave higher
        //        if (message.isNoteOnOrOff()) {
        //            message.setNoteNumber(message.getNoteNumber() + 12);
        //            processedMidi.addEvent(message, time);
        //        }
    }
    
    juce::MidiMessage msg{};
    while (m_midiOutMessageBuffer->pop(msg)) {
        processedMidi.addEvent(msg, 0);
    }
    
    midiMessages.swapWith(processedMidi);
    setHostPlaybackState(newHostPlaybackState);
}

//==============================================================================
bool RosetteAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* RosetteAudioProcessor::createEditor()
{
#if ROSETTE_HEADLESS
    return nullptr;
#else
    return new RosetteAudioProcessorEditor (*this);
#endif
}

//==============================================================================
void RosetteAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // You should use this method to store your parameters in the memory block.
    // You could do that either as raw data, or use the XML or ValueTree classes
    // as intermediaries to make it easy to save and load complex data.
    m_data.saveState(destData);
}

void RosetteAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // You should use this method to restore your parameters from this memory block,
    // whose contents will have been created by the getStateInformation() call.
    juce::MemoryBlock readData(data, sizeInBytes);
    m_data.readState(readData);
    makeUpdates();
}

const roset::HostPlaybackState RosetteAudioProcessor::getHostPlaybackState() {
    farbot::RealtimeObject<roset::HostPlaybackState, farbot::RealtimeObjectOptions::realtimeMutatable>::ScopedAccess<farbot::ThreadType::nonRealtime> hostPlaybackState(m_hostPlaybackStateRT);
    return *hostPlaybackState;
}

void RosetteAudioProcessor::setHostPlaybackState(const roset::HostPlaybackState &newState) {
    farbot::RealtimeObject<roset::HostPlaybackState, farbot::RealtimeObjectOptions::realtimeMutatable>::ScopedAccess<farbot::ThreadType::realtime> hostPlaybackState(m_hostPlaybackStateRT);
    *hostPlaybackState = newState;
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RosetteAudioProcessor();
}

roset::PluginData &RosetteAudioProcessor::getPluginData() {
    return m_data;
}

const roset::PluginData &RosetteAudioProcessor::getPluginData() const {
    return m_data;
}

roset::PluginCache &RosetteAudioProcessor::getPluginCache() {
    return m_cache;
}

const roset::PluginCache &RosetteAudioProcessor::getPluginCache() const {
    return m_cache;
}

void RosetteAudioProcessor::makeUpdates() {
    updateShadow();
    updatePlaybackData();
}

void RosetteAudioProcessor::updateShadow() {
    auto &sheet = getSheet();
    sheet.cacheAddresses();
    
    auto &shadow = getShadowSheet();
    
    // synchronise columns
    // remove extraneous cols
    std::set<roset::ColAddress> colAddresses{};
    for (const auto &[addr, col]: shadow.columns) {
        if (!sheet.has(addr)) {
            colAddresses.insert(addr);
        }
    }
    for (const auto &addr : colAddresses) {
        shadow.columns.erase(addr);
    }
    
    // add missing columns
    colAddresses.clear();
    for (const auto &[addr, col]: sheet.columns) {
        if (!shadow.has(addr)) {
            colAddresses.insert(addr);
        }
    }
    
    for (const auto &addr : colAddresses) {
        shadow.getOrInsert(addr);
    }
    
    getShadowSheet().cacheAddresses();
    
    for (const auto &[addr, col]: sheet.columns) {
        auto &destCol = shadow[addr];
        destCol.events.clear();
        for (const auto &[t, ev]: col.events) {
            auto modColCount = sheet.modColumnCount(addr.channelIndex, addr.noteIndex);
            roset::SheetEvent newEv = ev;
            auto &sd = newEv.shadowData;
            if (ev.type == roset::EventType::Note) {
                // we try to determine length;
                auto it = col.events.upper_bound(t);
                if (it != col.events.end()) {
                    const auto &nextT = it->first;
                    sd.length = nextT - t;
                } else {
                    sd.length = -1; // indefinite
                }
                
                // we check if there's an attached volume mod;
                float volAmt = 1.0f;
                for (int i = 0; i < modColCount; ++i) {
                    auto modAddr = addr.getMod(addr.noteIndex, i);
                    if (!sheet.has(modAddr, t)) continue;
                    const auto &modEv = sheet.at(modAddr, t);
                    if (modEv.isEffectOfType(roset::EffectType::Volume)) {
                        volAmt = modEv.param1 / 99.0f;
                    }
                }
                
                sd.volAmt = volAmt;
                
            }
            destCol.events.insert_or_assign(t, newEv);
        }
    }
}

void RosetteAudioProcessor::updatePlaybackData() {
    m_render = {};
    auto &sheet = getShadowSheet();
    auto chanCount = sheet.channelCount();
    for (int i = 0; i < chanCount; ++i) {
        m_render.chanCtrl.push_back({});
        auto &chanCtrl = m_render.chanCtrl.back();
        
        auto noteCount = sheet.noteColumnCount(i);
        for (int j = 0; j < noteCount; ++j) {
            chanCtrl.noteCtrl.push_back({});
        }
    }
    
    std::map<roset::AddrTime, roset::SheetEvent> orderedEvents{};
    
    for (const auto &[addr, col] : sheet.columns) {
        for (const auto &[t, ev] : col.events) {
            orderedEvents.insert_or_assign({ .addr = addr, .t = t }, ev);
        }
    }
    
    roset::rat cT{};
    std::vector<roset::PlaybackEvent> events{};
    
    for (const auto &[addrT, ev] : orderedEvents) {
        const auto &[addr, t] = addrT;
        roset::PPQ ppq = t.toFloat();
        auto &chanCtrl = m_render.chanCtrl.at(addr.channelIndex);
        int midiChannel = addr.channelIndex % 16 + 1; // TODO(ruby): These will be reassignable.
        if (addr.type == roset::Scope::NOTE) {
            auto &noteCtrl = chanCtrl.noteCtrl.at(addr.noteIndex);
            if (ev.type == roset::EventType::Note || ev.type == roset::EventType::Off) {
                if (noteCtrl.lastNote.hasValue()) {
                    events.push_back({.ppq = ppq, .midiEvent = juce::MidiMessage::noteOff(midiChannel, *noteCtrl.lastNote) });
                    noteCtrl.lastNote = {};
                }
            }
            
            if (ev.type == roset::EventType::Note && juce::isPositiveAndBelow(ev.noteNumber, 128)) {
                events.push_back({.ppq = ppq, .midiEvent = juce::MidiMessage::noteOn(midiChannel, ev.noteNumber, ev.shadowData.volAmt) });
                noteCtrl.lastNote = ev.noteNumber;
            }
        }
        
        
        cT = t;
    }
    
    // A note that starts must not be ended by another column's same note that ends there
    std::stable_sort(events.begin(), events.end(), [](const auto &a, const auto &b) {
        return a.ppq < b.ppq || (a.ppq == b.ppq && a.midiEvent.isNoteOff() && !b.midiEvent.isNoteOff());
    });
    
    auto pbEvents = std::make_unique<roset::PlaybackEventList>();
    for (const auto &ev : events) {
        if (!pbEvents->push(ev)) break;
    }
    
    // Moving the cursor saves a state, too: only a change of the notes may interrupt them
    auto &current = m_pbData.events;
    if (current.version > 0 && pbEvents->hasSameEvents(current)) return;
    pbEvents->version = current.version + 1;
    current = *pbEvents;
    
    farbot::RealtimeObject<roset::PlaybackEventList, farbot::RealtimeObjectOptions::nonRealtimeMutatable>::ScopedAccess<farbot::ThreadType::nonRealtime> eventList(m_playbackEventsRT);
    *eventList = *pbEvents;
}

roset::Sheet &RosetteAudioProcessor::getSheet() {
    return m_data.sheet;
}
const roset::Sheet &RosetteAudioProcessor::getSheet() const {
    return m_data.sheet;
};
roset::Sheet &RosetteAudioProcessor::getShadowSheet() {
    return m_cache.shadowSheet;
}
const roset::Sheet &RosetteAudioProcessor::getShadowSheet() const {
    return m_cache.shadowSheet;
}

void RosetteAudioProcessor::setupDefaultState() {
    m_data.reset();
    makeUpdates();
}


std::shared_ptr<RosetteMidiMessageBuffer> RosetteAudioProcessor::getMidiMessageBuffer() {
    return m_midiMessageBuffer;
}

std::shared_ptr<JuceMidiMessageBuffer> RosetteAudioProcessor::getMidiOutMessageBuffer() {
    return m_midiOutMessageBuffer;
}


