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
//   - S-V21 (P4.7): the window fills the screen's work area in the Simple and Schematic views (Classic: the
//     panel's size); Linux uses the window manager's frame (its maximise button; XFCE resize problems with
//     JUCE's own title bar), JUCE's Options items then sit in the editor header (BjWindowHooks.h); Windows keeps
//     JUCE's title bar and gets a maximise button (fill the work area / back). LMW StandaloneApp.cpp as model.
//   - S-V23: Classic may open maximised too (first start, or maximised at the last close); the restore step goes back
//     to the editor's saved Classic size (restoreSize()); the editor asks windowMaximised() to remember the state.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#include <JuceHeader.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "BjContrast.h"
#include "BjWindowHooks.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#if JUCE_LINUX || JUCE_BSD
#include <dlfcn.h>
#endif

namespace {

std::atomic<bool> quitSignalled{false};
extern "C" void bjOnSignal(int)
{
    quitSignalled.store(true);
}

void bjSay(const juce::String& s)
{
    std::fprintf(stderr, "brisbane standalone: %s\n", s.toRawUTF8());
    std::fflush(stderr);
}

#if JUCE_LINUX || JUCE_BSD
// JUCE takes the whole monitor as the user area on Linux; the desktop's work area (without panels / task bars) is
// the root window's _NET_WORKAREA for the current desktop (XFCE, GNOME, KDE ...). libX11 opened at run time as
// JUCE does; its types spelled out (no Xlib.h macros). As LMW StandaloneApp.cpp linuxWorkArea().
std::optional<juce::Rectangle<int>> linuxWorkArea()
{
    using XDisplay = void;
    using XAtom = unsigned long;
    using XWindow = unsigned long;
    static void* const lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (lib == nullptr)
    {
        return std::nullopt;
    }
    const auto open = reinterpret_cast<XDisplay* (*) (const char*)>(dlsym(lib, "XOpenDisplay"));
    const auto close = reinterpret_cast<int (*)(XDisplay*)>(dlsym(lib, "XCloseDisplay"));
    const auto intern = reinterpret_cast<XAtom (*)(XDisplay*, const char*, int)>(dlsym(lib, "XInternAtom"));
    const auto root = reinterpret_cast<XWindow (*)(XDisplay*)>(dlsym(lib, "XDefaultRootWindow"));
    const auto getProp =
        reinterpret_cast<int (*)(XDisplay*, XWindow, XAtom, long, long, int, XAtom, XAtom*, int*, unsigned long*,
                                 unsigned long*, unsigned char**)>(dlsym(lib, "XGetWindowProperty"));
    const auto xfree = reinterpret_cast<int (*)(void*)>(dlsym(lib, "XFree"));
    if (open == nullptr || close == nullptr || intern == nullptr || root == nullptr || getProp == nullptr ||
        xfree == nullptr)
    {
        return std::nullopt;
    }
    XDisplay* d = open(nullptr);
    if (d == nullptr)
    {
        return std::nullopt;
    }
    constexpr XAtom cardinal = 6; // XA_CARDINAL
    const auto readLongs = [&](const char* name, long offset, long count, std::vector<long>& out) {
        const XAtom atom = intern(d, name, 1); // only if it exists
        if (atom == 0)
        {
            return false;
        }
        XAtom type = 0;
        int format = 0;
        unsigned long n = 0, after = 0;
        unsigned char* data = nullptr;
        if (getProp(d, root(d), atom, offset, count, 0, cardinal, &type, &format, &n, &after, &data) != 0 ||
            data == nullptr)
        {
            return false;
        }
        if (format == 32)
        {
            out.assign(reinterpret_cast<long*>(data), reinterpret_cast<long*>(data) + n); // 32-bit items as longs
        }
        xfree(data);
        return format == 32 && static_cast<long>(n) == count;
    };
    std::vector<long> desktop, area;
    const long current = readLongs("_NET_CURRENT_DESKTOP", 0, 1, desktop) ? desktop[0] : 0;
    std::optional<juce::Rectangle<int>> result;
    if ((readLongs("_NET_WORKAREA", current * 4, 4, area) || readLongs("_NET_WORKAREA", 0, 4, area)) && area[2] > 0 &&
        area[3] > 0)
    {
        result = juce::Rectangle<int>((int) area[0], (int) area[1], (int) area[2], (int) area[3]);
    }
    close(d);
    return result;
}

// Ask the window manager to add or remove _NET_WM_STATE_MAXIMIZED_HORZ/VERT on a top-level window (EWMH client
// message to the root), whatever JUCE's own full-screen flag says: that flag drops on any setBounds and never sees
// the frame's maximise button, so a window can be maximised while JUCE thinks it is not. False without libX11.
bool linuxSetMaximised(void* nativeHandle, bool on)
{
    using XDisplay = void;
    using XAtom = unsigned long;
    using XWindow = unsigned long;
    struct ClientMessage // XClientMessageEvent, padded to sizeof(XEvent)
    {
        int type;
        unsigned long serial;
        int sendEvent;
        XDisplay* display;
        XWindow window;
        XAtom messageType;
        int format;
        long l[5];
        long pad[24 - 12];
    };
    static void* const lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (lib == nullptr || nativeHandle == nullptr)
    {
        return false;
    }
    const auto open = reinterpret_cast<XDisplay* (*) (const char*)>(dlsym(lib, "XOpenDisplay"));
    const auto close = reinterpret_cast<int (*)(XDisplay*)>(dlsym(lib, "XCloseDisplay"));
    const auto intern = reinterpret_cast<XAtom (*)(XDisplay*, const char*, int)>(dlsym(lib, "XInternAtom"));
    const auto root = reinterpret_cast<XWindow (*)(XDisplay*)>(dlsym(lib, "XDefaultRootWindow"));
    const auto send = reinterpret_cast<int (*)(XDisplay*, XWindow, int, long, void*)>(dlsym(lib, "XSendEvent"));
    const auto flush = reinterpret_cast<int (*)(XDisplay*)>(dlsym(lib, "XFlush"));
    if (open == nullptr || close == nullptr || intern == nullptr || root == nullptr || send == nullptr ||
        flush == nullptr)
    {
        return false;
    }
    XDisplay* d = open(nullptr);
    if (d == nullptr)
    {
        return false;
    }
    ClientMessage ev{};
    ev.type = 33; // ClientMessage
    ev.window = static_cast<XWindow>(reinterpret_cast<std::uintptr_t>(nativeHandle));
    ev.messageType = intern(d, "_NET_WM_STATE", 0);
    ev.format = 32;
    ev.l[0] = on ? 1 : 0; // _NET_WM_STATE_ADD / _REMOVE
    ev.l[1] = static_cast<long>(intern(d, "_NET_WM_STATE_MAXIMIZED_HORZ", 0));
    ev.l[2] = static_cast<long>(intern(d, "_NET_WM_STATE_MAXIMIZED_VERT", 0));
    ev.l[3] = 1;                                                // normal application
    constexpr long substructureMasks = (1L << 19) | (1L << 20); // SubstructureNotify | SubstructureRedirect
    send(d, root(d), 0, substructureMasks, &ev);
    flush(d);
    close(d);
    return true;
}
#endif

// The work area of a display: JUCE's user area, on Linux narrowed to the desktop's work area.
juce::Rectangle<int> workArea(const juce::Displays::Display& display)
{
    auto area = display.userArea;
#if JUCE_LINUX || JUCE_BSD
    if (const auto wa = linuxWorkArea())
    {
        const auto scaled = (wa->toFloat() / (float) display.scale).toNearestInt(); // physical -> logical
        if (const auto inside = area.getIntersection(scaled); !inside.isEmpty())
        {
            area = inside;
        }
    }
#endif
    return area;
}

class BjWindow final : public juce::StandaloneFilterWindow
{
public:
    BjWindow(const juce::String& title, juce::PropertySet* settings,
             const juce::AudioDeviceManager::AudioDeviceSetup* setup,
             std::function<void(const bj::ContrastSetting&)> onContrast)
        // G28: the preferred output is also the fallback name: when the saved device does not open, JUCE's
        // initialiseFromXML() ignores the setup and opens this name (empty = ALSA "default")
        : juce::StandaloneFilterWindow(title, juce::Colours::white, settings, false, setup->outputDeviceName, setup, {},
                                       true),
          onContrast_(std::move(onContrast))
    {
        // S-V21: minimise, maximise (fill the work area / back) and close
        setTitleBarButtonsRequired(juce::DocumentWindow::allButtons, false);
#if JUCE_LINUX || JUCE_BSD
        // the window manager's frame: it resizes, maximises and stops on release (JUCE's own title bar resized
        // once per mouse move on XFCE: grey lines, freeze, went on after release)
        setUsingNativeTitleBar(true);
#endif
        wireEditor();
    }

    // S-V21: JUCE's title bar (Windows): fill the work area, or back to the size before
    void maximiseButtonPressed() override
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (display != nullptr && getBounds() == workArea(*display) && !restoreBounds_.isEmpty())
        {
            setBounds(restoreBounds_);
            return;
        }
        restoreBounds_ = getBounds();
        fillScreen();
    }

    void resized() override
    {
        const bool wrongRestore = leftMaximisedWrong();
        if (wrongRestore)
        {
            ++pending_; // the editor does not remember this size
        }
        juce::StandaloneFilterWindow::resized();
        if (wrongRestore)
        {
            fixRestoredSize();
        }
        if (isUsingNativeTitleBar()) // JUCE's Options button belongs to its own title bar: the header has it
        {
            for (auto* c : getChildren())
            {
                if (c->getName() == "Options" && dynamic_cast<juce::TextButton*>(c) != nullptr)
                {
                    c->setVisible(false);
                }
            }
        }
    }

    // S-V21: the editor's view wants the work area (Simple, Schematic) or its own size (Classic)
    void viewWantsFill(bool fill)
    {
        wantFill_ = fill;
        if (fill)
        {
            maximise();
            return;
        }
        if (isFullScreen())
        {
            setFullScreen(false);
        }
#if JUCE_LINUX || JUCE_BSD
        // JUCE's flag misses the window manager's maximised state (it drops on any setBounds, and the frame's own
        // maximise button never sets it): ask the window manager directly
        if (isUsingNativeTitleBar())
        {
            askMaximised(false);
        }
#endif
        juce::Component::SafePointer<BjWindow> safe(this);
        ++pending_;
        juce::Timer::callAfterDelay(isUsingNativeTitleBar() ? 300 : 0, [safe] {
            if (safe == nullptr)
            {
                return;
            }
            if (auto* t = safe->hooksTarget())
            {
                if (auto* ed = safe->editor())
                {
                    const auto n = safe->onScreen(t->naturalSize(), *ed);
                    if (ed->getWidth() != n.x || ed->getHeight() != n.y)
                    {
                        ed->setSize(n.x, n.y);
                    }
                    // window larger than the editor (JUCE's frame size kept after the switch to the native title
                    // bar, an editor at its maximum, RhodesBassPiano): fit it to the editor plus JUCE's
                    // notification bar above it
                    if (auto* c = safe->getContentComponent();
                        c != nullptr && (c->getWidth() != ed->getWidth() || c->getHeight() != ed->getBottom()))
                    {
                        safe->setContentComponentSize(ed->getWidth(), ed->getBottom());
                    }
                }
            }
            --safe->pending_; // S-V23: after the fit, so the editor does not remember it as a resize
        });
    }

    // the window manager ignores a request for a window not yet mapped (start-up) and a busy one may drop it: ask
    // again every 700 ms while the window does not cover the work area, at most <tries> times
    void retryMaximise(int tries)
    {
        ++pending_;
        juce::Timer::callAfterDelay(700, [safe = juce::Component::SafePointer<BjWindow>(this), tries] {
            if (safe == nullptr)
            {
                return;
            }
            --safe->pending_;
            if (!safe->wantFill_ || !safe->busy())
            {
                return;
            }
            safe->askMaximised();
            if (tries > 1)
            {
                safe->retryMaximise(tries - 1);
            }
        });
    }

    void askMaximised(bool on = true)
    {
#if JUCE_LINUX || JUCE_BSD
        if (auto* peer = getPeer())
        {
            linuxSetMaximised(peer->getNativeHandle(), on);
        }
#else
        juce::ignoreUnused(on);
#endif
    }

    // S-V23: the window covers the work area (maximised by us or by the window manager)
    bool coversWorkArea()
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (display == nullptr)
        {
            return false;
        }
        const auto wa = workArea(*display);
        return getScreenBounds().getWidth() >= wa.getWidth() - 40 &&
               getScreenBounds().getHeight() >= wa.getHeight() - 80;
    }

    // S-V23: an editor size that fits the work area with the window's frame (a size saved on a larger screen, or
    // enlarged past the screen's edge, would otherwise open looking maximised); never below the editor's minimum
    juce::Point<int> onScreen(juce::Point<int> n, juce::AudioProcessorEditor& ed)
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (display == nullptr)
        {
            return n;
        }
        const auto wa = workArea(*display);
        const int frameW = isUsingNativeTitleBar() ? 0 : getWidth() - ed.getWidth();
        const int frameH = isUsingNativeTitleBar() ? 40 : getHeight() - ed.getHeight(); // the manager's title bar
        int w = juce::jmin(n.x, wa.getWidth() - frameW - 80), h = juce::jmin(n.y, wa.getHeight() - frameH - 80);
        if (auto* c = ed.getConstrainer())
        {
            w = juce::jmax(w, c->getMinimumWidth());
            h = juce::jmax(h, c->getMinimumHeight());
        }
        return {w, h};
    }

    // S-V23: the window bounds for the view's restore size (editor size plus the window's own frame), centred, or empty
    juce::Rectangle<int> restoreBounds()
    {
        auto* t = hooksTarget();
        auto* ed = editor();
        if (t == nullptr || ed == nullptr)
        {
            return {};
        }
        if (t->restoreSize().x <= 0)
        {
            return {};
        }
        const auto n = onScreen(t->restoreSize(), *ed);
        const auto size = getBounds().withSize(n.x + getWidth() - ed->getWidth(), n.y + getHeight() - ed->getHeight());
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        return display == nullptr ? size : size.withCentre(workArea(*display).getCentre());
    }

    // S-V23: the window manager just took the window out of maximised, to another size than Classic's saved one: it
    // ignores sizes asked for while maximised (a switch from Simple to Classic) and now and then the one asked for
    // while it opens the window. Tiled (still the full width or height) is the user's choice.
    bool leftMaximisedWrong()
    {
        if (!isUsingNativeTitleBar() || !isShowing())
        {
            return false;
        }
        const bool was = covered_;
        covered_ = coversWorkArea();
        if (!was || covered_ || pending_ > 0)
        {
            return false;
        }
        const auto want = restoreBounds();
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (want.isEmpty() || display == nullptr)
        {
            return false;
        }
        const auto wa = workArea(*display);
        const bool tiled = getWidth() >= wa.getWidth() - 40 || getHeight() >= wa.getHeight() - 80;
        return !tiled && (getWidth() != want.getWidth() || getHeight() != want.getHeight());
    }

    // after leftMaximisedWrong(), once the window manager is done: the saved size, centred (under the mouse when the
    // user drags the window out of maximised)
    void fixRestoredSize()
    {
        juce::Timer::callAfterDelay(100, [safe = juce::Component::SafePointer<BjWindow>(this)] {
            if (safe == nullptr)
            {
                return;
            }
            --safe->pending_;
            const auto want = safe->restoreBounds();
            if (want.isEmpty() || safe->coversWorkArea())
            {
                return;
            }
            const bool dragging = juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown();
            safe->setBounds(dragging ? safe->getBounds().withSize(want.getWidth(), want.getHeight()) : want);
        });
    }

    // a maximise / restore step still to run, or a view that wants the work area while the window manager has not
    // yet maximised the window
    bool busy()
    {
        if (pending_ > 0)
        {
            return true;
        }
        if (!wantFill_)
        {
            return false;
        }
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (display == nullptr)
        {
            return false;
        }
        const auto wa = workArea(*display);
        return getScreenBounds().getWidth() < wa.getWidth() - 40 || getScreenBounds().getHeight() < wa.getHeight() - 80;
    }

    void fillScreen()
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (display == nullptr)
        {
            return;
        }
        auto area = workArea(*display);
        if (restoreBounds_.isEmpty())
        {
            restoreBounds_ = restoreBounds(); // S-V23: JUCE's title bar (Windows): its restore goes back to this
        }
        if (restoreBounds_.isEmpty()) // no saved size (first start, Simple, Schematic): 5 % smaller on each side
        {
            restoreBounds_ = area.reduced(area.getWidth() / 20, area.getHeight() / 20);
        }
        if (auto* ed = editor(); ed != nullptr && ed->getConstrainer() != nullptr)
        {
            const int extraW = getWidth() - ed->getWidth(), extraH = getHeight() - ed->getHeight();
            area.setSize(juce::jmax(area.getWidth(), ed->getConstrainer()->getMinimumWidth() + extraW),
                         juce::jmax(area.getHeight(), ed->getConstrainer()->getMinimumHeight() + extraH));
        }
        setBounds(area);
    }

    // With the window manager's frame: give it the size its restore button goes back to (the saved one, else 5 %
    // smaller on each side, so the frame fits), then ask it to maximise. Never the work area itself as a size: the
    // window manager could keep that as the restore size (EmsSynthiAks, now and then). Without a window manager
    // (_NET_WORKAREA unset) or with JUCE's title bar: fill the work area.
    void maximise()
    {
        const auto saved = restoreBounds();
#if JUCE_LINUX || JUCE_BSD
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        if (!isUsingNativeTitleBar() || !linuxWorkArea() || display == nullptr)
        {
            fillScreen();
            return;
        }
        const auto area = workArea(*display);
        ++pending_; // S-V23: the steps below are no user resize (the editor does not remember them)
        setBoundsConstrained(saved.isEmpty() ? area.reduced(area.getWidth() / 20, area.getHeight() / 20) : saved);
        juce::Timer::callAfterDelay(300, [safe = juce::Component::SafePointer<BjWindow>(this)] {
            if (safe == nullptr)
            {
                return;
            }
            --safe->pending_;
            if (!safe->isUsingNativeTitleBar() || !safe->wantFill_)
            {
                return;
            }
            safe->askMaximised();
            safe->setFullScreen(true);
            safe->retryMaximise(8);
        });
#else
        if (!saved.isEmpty())
        {
            restoreBounds_ = saved; // S-V23: Classic's saved size, not one left from another view
        }
        fillScreen();
#endif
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
        contrast.addItem(104, custom ? "Custom (" + cur.name + ":1)..." : juce::String("Custom minimum ratio..."), true,
                         custom);

        juce::PopupMenu m;
        addWindowItems(m);
        m.addSeparator();
        m.addSubMenu("Contrast", contrast);

        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(button),
                        [safe = juce::Component::SafePointer<BjWindow>(this)](int r) {
                            if (safe != nullptr)
                            {
                                safe->menuResult(r);
                            }
                        });
    }

private:
    static void addWindowItems(juce::PopupMenu& m)
    {
        m.addItem(1, TRANS("Audio/MIDI Settings..."));
        m.addSeparator();
        m.addItem(2, TRANS("Save current state..."));
        m.addItem(3, TRANS("Load a saved state..."));
        m.addSeparator();
        m.addItem(4, TRANS("Reset to default state"));
    }

    juce::AudioProcessorEditor* editor()
    {
        auto* holder = getPluginHolder();
        return holder != nullptr && holder->processor != nullptr ? holder->processor->getActiveEditor() : nullptr;
    }
    bj::WindowHooksTarget* hooksTarget() { return dynamic_cast<bj::WindowHooksTarget*>(editor()); }

    // hand the (new) editor the window's hooks
    void wireEditor()
    {
        auto* t = hooksTarget();
        if (t == nullptr)
        {
            return;
        }
        juce::Component::SafePointer<BjWindow> safe(this);
        bj::WindowHooks h;
        if (isUsingNativeTitleBar())
        {
            h.addWindowItems = &BjWindow::addWindowItems;
            h.windowItemChosen = [safe](int r) {
                if (safe != nullptr)
                {
                    safe->menuResult(r);
                }
            };
        }
        h.viewWantsFill = [safe](bool fill) {
            if (safe != nullptr)
            {
                safe->viewWantsFill(fill);
            }
        };
        h.windowBusy = [safe] { return safe != nullptr && safe->busy(); };
        h.windowMaximised = [safe] { return safe != nullptr && safe->coversWorkArea(); };
        h.windowPending = [safe] { return safe != nullptr && safe->pending_ > 0; };
        h.contrastChanged = [safe](const bj::ContrastSetting& c) {
            if (safe != nullptr)
            {
                safe->onContrast_(c);
            }
        };
        t->setWindowHooks(std::move(h));
    }

    void menuResult(int r)
    {
        if (r >= 1 && r <= 4)
        {
            handleMenuResult(r);
            if (r == 4) // Reset makes a new editor: wire it, follow its view
            {
                wireEditor();
            }
        }
        else if (r >= 101 && r <= 103)
        {
            onContrast_(bj::parseContrast(r == 101 ? "AA" : r == 102 ? "AAA" : "Max"));
        }
        else if (r == 104)
        {
            askCustom();
        }
    }

    void askCustom()
    {
        auto* w =
            new juce::AlertWindow("Contrast", "Minimum contrast ratio, 4.5 to 21:", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor("ratio", juce::String(bj::loadContrast().ratio, 2));
        w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        w->enterModalState(true, juce::ModalCallbackFunction::create([w, cb = onContrast_](int r) {
                               if (r == 1)
                               {
                                   cb(bj::parseContrast(w->getTextEditorContents("ratio")));
                               }
                           }),
                           true);
    }

    std::function<void(const bj::ContrastSetting&)> onContrast_;
    juce::Rectangle<int> restoreBounds_;
    bool wantFill_ = false;
    bool covered_ = false; // S-V23: the window covered the work area at the last resize
    int pending_ = 0;      // S-V21: maximise / restore steps still to run (BRISBANE_EDITOR waits for them)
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
        {
            window_->pluginHolder->savePluginState();
        }
        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay(100, [] {
                if (auto app = juce::JUCEApplicationBase::getInstance())
                {
                    app->systemRequestedQuit();
                }
            });
        }
        else
        {
            quit();
        }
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
                bjSay(juce::String("contrast-report ") + s.name + " " + pr.what + " " + pr.fg.toDisplayString(false) +
                      " on " + pr.bg.toDisplayString(false) + " " + juce::String(r, 2) + ":1 (min " +
                      juce::String(s.ratio, 2) + ") " + (good ? "ok" : "FAIL"));
            }
        }
        bjSay(juce::String("contrast-report ") + (ok ? "PASS" : "FAIL"));
        return ok;
    }

    void applyContrast(const bj::ContrastSetting& s, bool save)
    {
        lookAndFeel_.apply(s.ratio);
        if (save && !bj::saveContrast(s))
        {
            bjSay("cannot write " + bj::contrastFile().getFullPathName());
        }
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
        {
            return {};
        }
        alsa->scanForDevices();
        const auto names = alsa->getDeviceNames(false);
        for (auto want : {"PipeWire", "PulseAudio", "Default ALSA Output"})
        {
            for (auto& n : names)
            {
                if (n.containsIgnoreCase(want))
                {
                    bjSay("preferred output \"" + n + "\"");
                    return n;
                }
            }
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
        {
            return;
        }
        if (auto* d = dm->getCurrentAudioDevice())
        {
            bjSay("audio " + dm->getCurrentAudioDeviceType() + " \"" + d->getName() + "\" " +
                  juce::String(d->getCurrentSampleRate(), 0) + " Hz, " +
                  juce::String(d->getCurrentBufferSizeSamples()) + " samples");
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
        {
            return;
        }
        std::map<juce::String, bool> now;
        for (auto& in : juce::MidiInput::getAvailableDevices())
        {
            now[in.identifier + "|" + in.name] = dm->isMidiInputDeviceEnabled(in.identifier);
        }
        for (auto& [k, on] : now)
        {
            if (auto it = midi_.find(k); it == midi_.end() || it->second != on)
            {
                bjSay(juce::String("midi ") + (on ? "on " : "off ") + k.fromFirstOccurrenceOf("|", false, false));
            }
        }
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
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new BjStandaloneApp();
}
