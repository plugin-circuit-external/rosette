/*
    rosette's editor as ui.wasm.

    The original editor runs on the original's processor, which never plays here. It has no parameters: everything is in the state,
    which this file compares, because the original tells nobody about changes. The host's position and the notes for the step input
    come from the module, the notes that keys play go there. The editor reads the state when it is made, so it is made anew when the
    host loads one.

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "PluginProcessor.h"
#include "WebFonts.h"
#include "sync.h"

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send)
        host.send (HEAPU8.slice (data, data + size));
});

namespace
{
using namespace rosette_sync;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

struct App final
{
    explicit App (double ratio) : pixelRatio (ratio) {}

    void start()
    {
        processor = std::make_unique<RosetteAudioProcessor>();

        bridge = std::make_unique<juce::webclap::ProcessorBridge> (*processor, sendToHost);
        bridge->onRemoteState = [this] { stateLoaded = true; };
        bridge->onPluginFrame = [this] (auto type, const auto* payload, auto size)
        { receive (type, payload, size); };
        bridge->sendHello();
    }

    int frame (double timeMs)
    {
        if (startTime < 0)
            startTime = timeMs;

        // Without an answer from the module after a second, it shows the defaults
        if (editor == nullptr ? (bridge->getSnapshotsReceived() > 0 && switches.has_value()) || timeMs - startTime > 1000.0 : stateLoaded)
            createEditor();

        const auto changed = juce::webclap::tick (timeMs);

        if (editor != nullptr)
        {
            followSize();
            sendChanges (timeMs);
        }
        bridge->flush();
        return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
    }

    std::unique_ptr<RosetteAudioProcessor> processor;
    std::unique_ptr<juce::webclap::ProcessorBridge> bridge;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    double pixelRatio;

private:
    void createEditor()
    {
        if (editor != nullptr)
        {
            processor->editorBeingDeleted (editor.get()); // as a plugin wrapper does
            editor.reset();
        }
        else if (switches.has_value())
        {
            setSwitches (processor->getPluginData().editorState, *switches);
        }

        stateLoaded = false;
        editor.reset (processor->createEditorIfNeeded());
        editor->setTopLeftPosition (0, 0);
        lastWidth = editor->getWidth();
        lastHeight = editor->getHeight();
        juce::webclap::setDesktop (lastWidth, lastHeight, pixelRatio);

        editor->addToDesktop (0);
        editor->setVisible (true);
        bridge->sendResize (lastWidth, lastHeight);
        known = getState();
    }

    void followSize()
    {
        if (editor->getWidth() == lastWidth && editor->getHeight() == lastHeight)
            return;

        lastWidth = editor->getWidth();
        lastHeight = editor->getHeight();
        bridge->sendResize (lastWidth, lastHeight);
    }

    juce::MemoryBlock getState() const
    {
        juce::MemoryBlock state;
        processor->getStateInformation (state);
        return state;
    }

    void sendChanges (double timeMs)
    {
        juce::MidiMessage note;
        while (processor->getMidiOutMessageBuffer()->pop (note))
            bridge->sendPluginFrame (kPlay, note.getRawData(), (size_t) note.getRawDataSize());

        const auto now = getSwitches (processor->getPluginData().editorState);
        if (switches != now)
        {
            switches = now;
            bridge->sendPluginFrame (kSwitches, &now, 1);
        }

        if (timeMs - lastCompared < 50.0)
            return;
        lastCompared = timeMs;
        if (auto state = getState(); state != known)
        {
            known = std::move (state);
            processor->updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
        }
    }

    void receive (juce::uint8 type, const juce::uint8* payload, size_t size)
    {
        if (roset::HostPlaybackState playback; type == kPlayback && size == sizeof (playback))
        {
            std::memcpy (&playback, payload, sizeof (playback));
            processor->setHostPlaybackState (playback);
        }
        else if (roset::MidiMessage message; type == kIncoming && size == sizeof (message))
        {
            std::memcpy (&message, payload, sizeof (message));
            processor->getMidiMessageBuffer()->push (std::move (message));
        }
        else if (type == kSwitches && size == 1 && editor == nullptr)
        {
            switches = *payload;
        }
    }

    juce::MemoryBlock known;
    std::optional<juce::uint8> switches;
    double lastCompared = 0.0;
    bool stateLoaded = false;
    int lastWidth = 0, lastHeight = 0;
    double startTime = -1.0;
};

std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juceInitialiser;
App* app = nullptr;
} // namespace

extern "C"
{
    EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
    {
        juce::webclap::setScreenSize (width, height);
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
    {
        if (app != nullptr)
            return 1;

        juce::webclap::registerFont (WebFonts::DejaVuSans_ttf, (size_t) WebFonts::DejaVuSans_ttfSize, true);
        juce::webclap::registerFont (WebFonts::DejaVuSansBold_ttf, (size_t) WebFonts::DejaVuSansBold_ttfSize);
        juce::webclap::registerFont (WebFonts::NotoMusicAccidentals_ttf, (size_t) WebFonts::NotoMusicAccidentals_ttfSize);
        juce::webclap::setDesktop (16, 16, pixelRatio);

        juceInitialiser = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
        app = new App (pixelRatio);
        app->start();
        return 1;
    }

    /** Returns the number of dirty rectangles to copy to the canvas. */
    EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs) { return app != nullptr ? app->frame (timeMs) : 0; }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
    {
        if (app != nullptr)
            app->pixelRatio = pixelRatio;

        juce::webclap::setDesktop (width, height, pixelRatio);
    }

    EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
    EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width() { return juce::webclap::getFramebufferWidth(); }
    EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height() { return juce::webclap::getFramebufferHeight(); }

    /** x, y, width, height per rectangle, physical pixels. */
    EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
    {
        return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
    }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
    {
        juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
    {
        return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
    }

    EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
    {
        return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
    }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

    EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
    {
        juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
    }

    /** A protocol frame from the DSP side (relayed by the host). */
    EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
    {
        if (app != nullptr)
            app->bridge->receive (data, (size_t) size);
    }

    /** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
    EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
    {
        static std::string json;

        if (app == nullptr)
            return "[]";

        juce::Array<juce::var> list;

        for (auto* parameter : app->processor->juce::AudioProcessor::getParameters())
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
            object->setProperty ("name", parameter->getName (64));
            object->setProperty ("value", parameter->getValue());
            object->setProperty ("text", parameter->getCurrentValueAsText());
            list.add (juce::var (object));
        }

        json = juce::JSON::toString (juce::var (list), true).toStdString();
        return json.c_str();
    }

    /** Display text for a normalised value, for the same test hosts. */
    EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
    {
        static std::string text;

        if (app == nullptr)
            return "";

        if (auto* parameter = app->bridge->findParameter (clapId))
            text = parameter->getText ((float) value, 32).toStdString();
        else
            text.clear();

        return text.c_str();
    }
}
