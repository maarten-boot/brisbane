// BjStandaloneApp.cpp — Brisbane P4.6 (Spec S-V17, S-V18): the standalone
// program of every synth (JUCE "Standalone" format with
// JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1). Based on JUCE 7.0.12's default
// StandaloneFilterApp (GPLv3); differences:
//   - plays at once: the sound server's output (preferredOutput()), also when a saved device
//     is gone (G28: JUCE's fallback otherwise takes ALSA "default", maybe the raw card), every MIDI input opened, and
//     inputs plugged in later too (JUCE's autoOpenMidiDevices, off by default on
//     desktop); settings per synth in <config>/<product name>.settings
//   - a message in the window when no audio output opens
//   - frame, Options menu and settings dialog black on white with a chosen
//     WCAG contrast (BjContrast.h); Options → Contrast changes and saves it
//   - stderr: the audio device opened and each MIDI input switched on/off
//     (one line each, for the tests T-V29, T-V30)
//   - SIGTERM/SIGINT quit like the window's close button (state saved)
// Part of Brisbane (GPLv3); see ../../CREDITS.
#include <JuceHeader.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "BjContrast.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <map>

namespace
{

std::atomic<bool> quitSignalled{false};
extern "C" void bjOnSignal(int) { quitSignalled.store(true); }

void bjSay(const juce::String& s)
{
    std::fprintf(stderr, "brisbane standalone: %s\n", s.toRawUTF8());
    std::fflush(stderr);
}

class BjWindow final : public juce::StandaloneFilterWindow
{
public:
    BjWindow(const juce::String& title, juce::PropertySet* settings, const juce::AudioDeviceManager::AudioDeviceSetup* setup,
             std::function<void(const bj::ContrastSetting&)> onContrast)
        // G28: the preferred output is also the fallback name: when the saved device does not open, JUCE's
        // initialiseFromXML() ignores the setup and opens this name (empty = ALSA "default")
        : juce::StandaloneFilterWindow(title, juce::Colours::white, settings, false, setup->outputDeviceName, setup, {}, true),
          onContrast_(std::move(onContrast))
    {
    }

    // Options menu: JUCE's items (ids 1..4) plus Contrast (ids 100..)
    void buttonClicked(juce::Button* button) override
    {
        const auto cur = bj::loadContrast();
        juce::PopupMenu contrast;
        contrast.addItem(101, "AA (4.5:1)", true, cur.name == "AA");
        contrast.addItem(102, "AAA (7:1)", true, cur.name == "AAA");
        contrast.addItem(103, "Max (21:1, black and white)", true, cur.name == "Max");
        const bool custom = cur.name != "AA" && cur.name != "AAA" && cur.name != "Max";
        contrast.addItem(104, custom ? "Custom (" + cur.name + ":1)..." : juce::String("Custom minimum ratio..."), true, custom);

        juce::PopupMenu m;
        m.addItem(1, TRANS("Audio/MIDI Settings..."));
        m.addSeparator();
        m.addItem(2, TRANS("Save current state..."));
        m.addItem(3, TRANS("Load a saved state..."));
        m.addSeparator();
        m.addItem(4, TRANS("Reset to default state"));
        m.addSeparator();
        m.addSubMenu("Contrast", contrast);

        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(button),
                        [safe = juce::Component::SafePointer<BjWindow>(this)](int r)
                        {
                            if (safe != nullptr)
                                safe->menuResult(r);
                        });
    }

private:
    void menuResult(int r)
    {
        if (r >= 1 && r <= 4)
            handleMenuResult(r);
        else if (r >= 101 && r <= 103)
            onContrast_(bj::parseContrast(r == 101 ? "AA" : r == 102 ? "AAA" : "Max"));
        else if (r == 104)
            askCustom();
    }

    void askCustom()
    {
        auto* w = new juce::AlertWindow("Contrast", "Minimum contrast ratio, 4.5 to 21:", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor("ratio", juce::String(bj::loadContrast().ratio, 2));
        w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        w->enterModalState(true,
                           juce::ModalCallbackFunction::create(
                               [w, cb = onContrast_](int r)
                               {
                                   if (r == 1)
                                       cb(bj::parseContrast(w->getTextEditorContents("ratio")));
                               }),
                           true);
    }

    std::function<void(const bj::ContrastSetting&)> onContrast_;
};

class BjStandaloneApp final : public juce::JUCEApplication, private juce::Timer
{
public:
    BjStandaloneApp()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = appName_;
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName = bj::configRoot().getFullPathName();
        appProperties_.setStorageParameters(options);
    }

    const juce::String getApplicationName() override { return appName_; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted(const juce::String&) override {}

    void initialise(const juce::String& args) override
    {
        if (args.contains("--contrast-report"))
        {
            setApplicationReturnValue(contrastReport() ? 0 : 1);
            quit();
            return;
        }
        applyContrast(bj::loadContrast(), false);
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel_); // before any window exists

        // Plays at once: the desktop's sound server (preferredOutput), 48 kHz,
        // its own buffer size. A device chosen in the settings dialog is saved
        // and wins.
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        setup.sampleRate = 48000.0;
        setup.outputDeviceName = preferredOutput();
        window_ = std::make_unique<BjWindow>(appName_, appProperties_.getUserSettings(), &setup,
                                             [this](const bj::ContrastSetting& s) { applyContrast(s, true); });
        window_->setVisible(true);
#if !JUCE_WINDOWS
        std::signal(SIGTERM, bjOnSignal);
        std::signal(SIGINT, bjOnSignal);
#endif
        startTimer(250);
        juce::Timer::callAfterDelay(2000, [this] { checkAudio(); });
    }

    void shutdown() override
    {
        stopTimer();
        window_ = nullptr;
        appProperties_.saveIfNeeded();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

    void systemRequestedQuit() override
    {
        if (window_ != nullptr)
            window_->pluginHolder->savePluginState();
        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
            juce::Timer::callAfterDelay(100,
                                        []
                                        {
                                            if (auto app = juce::JUCEApplicationBase::getInstance())
                                                app->systemRequestedQuit();
                                        });
        else
            quit();
    }

private:
    // T-V31: every colour pair of each preset (and a custom ratio) against its minimum
    static bool contrastReport()
    {
        bool ok = true;
        for (auto name : {"AA", "AAA", "Max", "10"})
        {
            const auto s = bj::parseContrast(name);
            const bj::Palette p(s.ratio);
            for (auto& pr : p.pairs())
            {
                const double r = bj::contrastRatio(pr.fg, pr.bg);
                const bool good = r + 1e-9 >= s.ratio;
                ok = ok && good;
                bjSay(juce::String("contrast-report ") + s.name + " " + pr.what + " " + pr.fg.toDisplayString(false) + " on " +
                      pr.bg.toDisplayString(false) + " " + juce::String(r, 2) + ":1 (min " + juce::String(s.ratio, 2) + ") " +
                      (good ? "ok" : "FAIL"));
            }
        }
        bjSay(juce::String("contrast-report ") + (ok ? "PASS" : "FAIL"));
        return ok;
    }

    void applyContrast(const bj::ContrastSetting& s, bool save)
    {
        lookAndFeel_.apply(s.ratio);
        if (save && !bj::saveContrast(s))
            bjSay("cannot write " + bj::contrastFile().getFullPathName());
        bjSay("contrast " + s.name + " (" + juce::String(s.ratio, 2) + ":1)");
        if (window_ != nullptr)
        {
            window_->setBackgroundColour(juce::Colours::white);
            window_->sendLookAndFeelChange();
            window_->repaint();
        }
    }

    // Linux: ALSA "default" is the raw sound card when pipewire-alsa is not
    // installed: the app would take the card from the desktop (or get the next
    // device when the card is busy). Prefer the sound server's ALSA device.
    static juce::String preferredOutput()
    {
#if JUCE_LINUX || JUCE_BSD
        std::unique_ptr<juce::AudioIODeviceType> alsa(juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
        if (alsa == nullptr)
            return {};
        alsa->scanForDevices();
        const auto names = alsa->getDeviceNames(false);
        for (auto want : {"PipeWire", "PulseAudio", "Default ALSA Output"})
            for (auto& n : names)
                if (n.containsIgnoreCase(want))
                {
                    bjSay("preferred output \"" + n + "\"");
                    return n;
                }
#endif
        return {};
    }

    juce::AudioDeviceManager* devices() const
    {
        return window_ != nullptr && window_->pluginHolder != nullptr ? &window_->pluginHolder->deviceManager : nullptr;
    }

    void checkAudio()
    {
        auto* dm = devices();
        if (dm == nullptr)
            return;
        if (auto* d = dm->getCurrentAudioDevice())
        {
            bjSay("audio " + dm->getCurrentAudioDeviceType() + " \"" + d->getName() + "\" " +
                  juce::String(d->getCurrentSampleRate(), 0) + " Hz, " + juce::String(d->getCurrentBufferSizeSamples()) +
                  " samples");
            return;
        }
        bjSay("audio: no output device opened");
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, appName_,
                                               "No audio output could be opened, so you will hear nothing.\n\n"
                                               "Choose one in Options > Audio/MIDI Settings.",
                                               "OK", window_.get());
    }

    // quit on a signal; report MIDI inputs switched on/off (the holder opens them, hot-plug included)
    void timerCallback() override
    {
        if (quitSignalled.exchange(false))
        {
            bjSay("quit (signal)");
            systemRequestedQuit();
            return;
        }
        auto* dm = devices();
        if (dm == nullptr)
            return;
        std::map<juce::String, bool> now;
        for (auto& in : juce::MidiInput::getAvailableDevices())
            now[in.identifier + "|" + in.name] = dm->isMidiInputDeviceEnabled(in.identifier);
        for (auto& [k, on] : now)
            if (auto it = midi_.find(k); it == midi_.end() || it->second != on)
                bjSay(juce::String("midi ") + (on ? "on " : "off ") + k.fromFirstOccurrenceOf("|", false, false));
        midi_ = std::move(now);
    }

    const juce::String appName_{juce::CharPointer_UTF8(JucePlugin_Name)};
    bj::ContrastLookAndFeel lookAndFeel_; // declared first: destroyed after the window
    juce::ApplicationProperties appProperties_;
    std::unique_ptr<BjWindow> window_;
    std::map<juce::String, bool> midi_;
};

} // namespace

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new BjStandaloneApp(); }
