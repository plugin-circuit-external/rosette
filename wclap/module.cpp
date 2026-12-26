/*
    rosette as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. ROSETTE_HEADLESS leaves out the editor, which
    is ui.wasm (editor.cpp).
*/

#include "PluginProcessor.h"
#include "sync.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

namespace
{
using namespace rosette_sync;

/** Runs on the main thread, while the audio thread may be processing. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& processor, std::uint8_t type, const void* payload, std::size_t size) override
    {
        const auto* bytes = static_cast<const std::uint8_t*> (payload);
        if (type == kSwitches && size == 1)
        {
            switches = *bytes;
        }
        else if (type == kPlay && size == 3 && bytes[1] < 128 && bytes[2] < 128)
        {
            const auto isOn = (bytes[0] & 0xf0) == 0x90 && bytes[2] > 0;
            if (isOn || (bytes[0] & 0xf0) == 0x80)
            {
                play (processor, juce::MidiMessage (bytes[0], bytes[1], bytes[2]));
                playedNote = isOn ? bytes[1] : -1;
            }
        }
    }

    void opened() override { justOpened = true; }

    void update (juce::AudioProcessor& p, const Sender& send) override
    {
        auto& processor = static_cast<RosetteAudioProcessor&> (p);
        const auto isFirst = std::exchange (justOpened, false);
        lastUpdate = juce::Time::getMillisecondCounter();
        if (isFirst)
        {
            endPlayedNote (processor); // of a page that is gone
            send (kSwitches, &switches, 1);
        }

        roset::MidiMessage message;
        while (processor.getMidiMessageBuffer()->pop (message))
            if (! isFirst) // what came while no editor was open isn't step input
                send (kIncoming, &message, sizeof (message));

        const auto playback = processor.getHostPlaybackState();
        if (isFirst || playback.isPlaying || ! isSame (playback, sent))
        {
            sent = playback;
            send (kPlayback, &playback, sizeof (playback));
        }
    }

    // A closed page can't end the note it plays
    bool needsMainThread (juce::AudioProcessor&) const noexcept override { return playedNote >= 0; }
    void runMainThread (juce::AudioProcessor& processor) override
    {
        if (playedNote >= 0 && juce::Time::getMillisecondCounter() - lastUpdate > 1000)
            endPlayedNote (processor);
    }

private:
    static void play (juce::AudioProcessor& processor, juce::MidiMessage message)
    {
        static_cast<RosetteAudioProcessor&> (processor).getMidiOutMessageBuffer()->push (std::move (message));
    }

    void endPlayedNote (juce::AudioProcessor& processor)
    {
        if (const auto note = playedNote.exchange (-1); note >= 0)
            play (processor, juce::MidiMessage::noteOff (1, note));
    }

    static bool isSame (const roset::HostPlaybackState& a, const roset::HostPlaybackState& b)
    {
        return a.isPlaying == b.isPlaying && a.bpm == b.bpm && a.ppq == b.ppq && a.sampleRate == b.sampleRate
               && a.bufferSize == b.bufferSize && a.hasCycle == b.hasCycle && a.cycleStart == b.cycleStart && a.cycleEnd == b.cycleEnd;
    }

    roset::HostPlaybackState sent {};
    std::uint8_t switches = getSwitches ({});
    std::atomic<int> playedNote { -1 };
    juce::uint32 lastUpdate = 0;
    bool justOpened = false;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { CLAP_PLUGIN_FEATURE_NOTE_EFFECT, nullptr };

    static const PluginInfo info {
        "art.rosemade.rosette", // the original's bundle identifier
        "rosette",
        "Roses System",
        "https://github.com/maddievision/rosette",
        JucePlugin_VersionString,
        "Tracker that sends MIDI notes",
        features,
        "/ui/index.html",
        400,
        400
    };

    return info;
}
