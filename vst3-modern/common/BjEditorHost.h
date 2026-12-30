// BjEditorHost.h — Brisbane P4.7 (Spec S-V19): the editor every synth returns from createEditor().
// A header (synth name, Classic | Simple | Schematic, Contrast) above one of three views:
//   Classic:   the synth's own Brighton editor, unchanged, as a child component (aspect kept, centred);
//   Simple:    bj::SimpleView (BjSimpleView.h), built from the host parameters;
//   Schematic: bj::SchematicView (BjSchematicView.h, S-V20), the synth's routing, live; only for synths that
//              give a diagram (a click on a block opens its module in the Simple view).
// The view is saved in the processor state (apvts.state property "bjView"); a new instance takes the
// default from <config>/standalone.conf "view = classic|simple|schematic" (default classic). Leaving Classic
// deletes the Brighton editor, which tears the panel down like an editor close (S-V10).
// S-V21: a Normal / Compact button for the Simple view (saved as "bjSize", config "size = compact|normal", default
// compact); in the standalone app (BjWindowHooks.h) an Options button with JUCE's window items (Linux, native frame)
// and the window filling the work area in the Simple and Schematic views.
// S-V23: the Classic view's size after a resize is remembered ("bjClassicSize" = "w h", editor size incl. header;
// "bjClassicMax" = 1 when the standalone window was maximised). Without a saved size the standalone opens Classic
// maximised and a plugin editor at the largest size that fits the screen's work area (aspect kept, up to 3x);
// config "classic = native" opens it at the panel's own size instead (tests).
// Env: BRISBANE_SIMPLE_REPORT=1 prints the Simple view's control counts to stderr (T-V39);
// BRISBANE_SIMPLE_SELFTEST=1 also moves every control and checks its parameter (T-V41).
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <set>

#include "BjContrast.h"
#include "BjKeyboardPanel.h"
#include "BjPresets.h"
#include "BjSchematicView.h"
#include "BjSimpleView.h"
#include "BjWindowHooks.h"

namespace bj {

class EditorHost : public juce::AudioProcessorEditor, public WindowHooksTarget
{
public:
    using ClassicFactory = std::function<std::unique_ptr<juce::AudioProcessorEditor>()>;
    using SchematicFactory = schematic::Diagram (*)();
    enum class View
    {
        Classic,
        Simple,
        Schematic
    };
    static constexpr int kHeaderH = 30;
    static constexpr int kMaxW = 4000, kMaxH = 3000; // editor limits of the Simple view, also Classic (S-V23)

    // simpleAvailable = false: Classic only, no view buttons (Mixer: 1533 parameters, user 2026-12-20)
    // keys: the processor's on-screen keyboard notes (BjUiKeys.h); the Simple view shows the keyboard(s) under it.
    // presets: the Bristol memories (BjPresets.h): a Preset box and "Save as..." in the header, all views (G45).
    // schematic: the synth's routing (Source/Schematic.cpp); null = no Schematic button.
    EditorHost(juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& state, ClassicFactory classic,
               bool simpleAvailable = true, UiKeys* keys = nullptr, Presets* presets = nullptr,
               SchematicFactory schematic = nullptr)
        : juce::AudioProcessorEditor(p), state_(state), makeClassic_(std::move(classic)),
          simpleAvailable_(simpleAvailable), keys_(keys), presets_(presets),
          makeSchematic_(simpleAvailable ? schematic : nullptr)
    {
        presetBox_.setTooltip("Bristol memories (the panel's program switchers): choose one to load it");
        presetBox_.setTitle("Preset");
        presetBox_.onChange = [this] {
            const int id = presetBox_.getSelectedId();
            if (presets_ != nullptr && id > 0)
            {
                // G45: with the Classic panel open its own Load runs (display and lights follow)
                if (!(classic_ && presets_->loadViaPanel(id - 1)))
                {
                    presets_->load(id - 1);
                }
            }
        };
        addChildComponent(presetBox_);
        saveBtn_.setTooltip("Save the current sound as a named preset");
        saveBtn_.onClick = [this] { askSaveAs(); };
        addChildComponent(saveBtn_);
        // G45: the box follows the panel's own Load buttons
        presetPoll_.onTick = [this] {
            const int slot = presets_ != nullptr ? presets_->pollPanelLoad() : -1;
            if (slot >= 0 && presetBox_.isVisible())
            {
                presetBox_.setSelectedId(slot + 1, juce::dontSendNotification);
            }
        };
        presetPoll_.startTimer(250);
        presetLabel_.setText("Preset", juce::dontSendNotification); // full contrast (the box's own empty text is faded)
        presetLabel_.setJustificationType(juce::Justification::centredRight);
        presetLabel_.attachToComponent(&presetBox_, true);
        setLookAndFeel(&laf_);
        applyContrast(loadContrast());
        title_.setText(p.getName(), juce::dontSendNotification);
        title_.setFont(juce::Font(15.0f, juce::Font::bold));
        addAndMakeVisible(title_);
        for (auto* b : {&classicBtn_, &simpleBtn_, &schematicBtn_})
        {
            b->setClickingTogglesState(false);
            if (simpleAvailable_ && (b != &schematicBtn_ || makeSchematic_ != nullptr))
            {
                addAndMakeVisible(*b);
            }
        }
        classicBtn_.setTooltip("The original Bristol panel");
        simpleBtn_.setTooltip("One fader per parameter, the same look for every synth");
        schematicBtn_.setTooltip("How the synth routes its signal, live; click a block for its controls");
        classicBtn_.onClick = [this] { setView(View::Classic, true); };
        simpleBtn_.onClick = [this] { setView(View::Simple, true); };
        schematicBtn_.onClick = [this] { setView(View::Schematic, true); };
        contrastBtn_.setTooltip("Contrast: AA 4.5:1, AAA 7:1, Max 21:1 or a custom minimum ratio");
        contrastBtn_.onClick = [this] { showContrastMenu(); };
        addAndMakeVisible(contrastBtn_);
        compactBtn_.setClickingTogglesState(false);
        compactBtn_.setTooltip("Compact: narrower columns and shorter faders in the Simple view; click for Normal");
        compactBtn_.onClick = [this] { setCompact(!compact_); };
        addChildComponent(compactBtn_);
        optionsBtn_.setTooltip("Audio/MIDI settings, save or load the state, reset");
        optionsBtn_.onClick = [this] { showOptionsMenu(); };
        addChildComponent(optionsBtn_);
        {
            auto sz = state_.state.getProperty("bjSize").toString();
            if (sz.isEmpty())
            {
                sz = loadConfigValue("size");
            }
            compact_ = !sz.equalsIgnoreCase("normal");
        }

        setResizable(true, true);
        auto v = state_.state.getProperty("bjView").toString();
        if (v.isEmpty())
        {
            v = loadConfigValue("view");
        }
        setView(!simpleAvailable_                                              ? View::Classic
                : v.equalsIgnoreCase("simple")                                 ? View::Simple
                : v.equalsIgnoreCase("schematic") && makeSchematic_ != nullptr ? View::Schematic
                                                                               : View::Classic,
                false);
    }

    ~EditorHost() override
    {
        classic_.reset(); // Brighton teardown before the look-and-feel goes
        simple_.reset();
        schematic_.reset();
        setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette_.bg);
        g.setColour(palette_.text);
        g.drawHorizontalLine(kHeaderH - 1, 0.0f, (float) getWidth());
    }

    // S-V21: the standalone app's hooks (none in a DAW)
    // S-V21: Classic is at least as wide as its header's buttons (the panel stays centred on white)
    juce::Point<int> naturalSize() const override
    {
        return {view() == View::Classic ? juce::jmax(natural_.x, headerMinWidth()) : natural_.x, natural_.y};
    }

    // S-V23: Classic goes back from maximised to its saved size
    juce::Point<int> restoreSize() const override
    {
        return view() == View::Classic ? savedClassicSize() : juce::Point<int>();
    }

    // the width the header needs for its visible buttons (resized() lays them out), plus a little title
    int headerMinWidth() const
    {
        int w = 12 + 122 + 72 + 72 + 40;
        if (optionsBtn_.isVisible())
        {
            w += 82;
        }
        if (schematicBtn_.isVisible())
        {
            w += 92;
        }
        if (compactBtn_.isVisible())
        {
            w += 88;
        }
        if (presetBox_.isVisible())
        {
            w += 218;
        }
        if (saveBtn_.isVisible())
        {
            w += 84;
        }
        return w;
    }

    void setWindowHooks(WindowHooks hooks) override
    {
        hooks_ = std::move(hooks);
        optionsBtn_.setVisible(hooks_.addWindowItems != nullptr);
        if (classic_)
        {
            applyClassicLimits(); // the Options button widens the header
        }
        resized();
        if (hooks_.viewWantsFill)
        {
            hooks_.viewWantsFill(view() != View::Classic || classicWantsFill());
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto h = r.removeFromTop(kHeaderH - 1).reduced(6, 3);
        if (optionsBtn_.isVisible())
        {
            optionsBtn_.setBounds(h.removeFromRight(76));
            h.removeFromRight(6);
        }
        contrastBtn_.setBounds(h.removeFromRight(110));
        h.removeFromRight(12);
        if (schematicBtn_.isVisible())
        {
            schematicBtn_.setBounds(h.removeFromRight(92));
        }
        simpleBtn_.setBounds(h.removeFromRight(72));
        classicBtn_.setBounds(h.removeFromRight(72));
        if (compactBtn_.isVisible())
        {
            h.removeFromRight(8);
            compactBtn_.setBounds(h.removeFromRight(80));
        }
        if (saveBtn_.isVisible())
        {
            h.removeFromRight(8);
            saveBtn_.setBounds(h.removeFromRight(76));
        }
        if (presetBox_.isVisible())
        {
            h.removeFromRight(saveBtn_.isVisible() ? 4 : 12);
            presetBox_.setBounds(h.removeFromRight(150));
            h.removeFromRight(56); // the attached "Preset" label
        }
        title_.setBounds(h);
        r.removeFromTop(1);
        if (keyboard_)
        {
            keyboard_->setBounds(r.removeFromBottom(keyboard_->preferredHeight()));
        }
        if (simple_)
        {
            simple_->setBounds(r);
        }
        if (schematic_)
        {
            schematic_->setBounds(r);
        }
        if (classic_)
        {
            // keep the panel's aspect ratio, centred on white
            const double ar = (double) classicW_ / (double) juce::jmax(1, classicH_);
            int w = juce::jmin(r.getWidth(), classicW_ * 3), hh = (int) std::lround(w / ar);
            if (hh > juce::jmin(r.getHeight(), classicH_ * 3))
            {
                hh = juce::jmin(r.getHeight(), classicH_ * 3);
                w = (int) std::lround(hh * ar);
            }
            classic_->setBounds(r.withSizeKeepingCentre(w, hh));
            rememberClassicSize();
        }
    }

    bool isSimple() const { return simple_ != nullptr; }
    View view() const { return simple_ ? View::Simple : schematic_ ? View::Schematic : View::Classic; }

private:
    // G40 (S-V24): a view's moved modules, per instance in the processor state (prop), else the own default from
    // standalone.conf "<what> <synth name> = <text>". After "Factory layout" with an own default the state holds
    // "factory" (no '|' or ':', so it parses as no layout) to keep the own default from coming back.
    layout::Store layoutStore(const char* prop, const char* what)
    {
        layout::Store st;
        const juce::Identifier id(prop);
        const auto key = juce::String(what) + " " + processor.getName();
        st.myDefault = [key] { return loadConfigValue(key).toStdString(); };
        st.load = [this, id, key] {
            const auto v = state_.state.getProperty(id).toString();
            return (v.isEmpty() ? loadConfigValue(key) : v).toStdString();
        };
        st.save = [this, id, key](const std::string& text) {
            if (text.empty() && loadConfigValue(key).isEmpty())
            {
                state_.state.removeProperty(id, nullptr);
            }
            else
            {
                state_.state.setProperty(id, text.empty() ? juce::String("factory") : juce::String(text), nullptr);
            }
        };
        st.saveMyDefault = [key](const std::string& text) { saveConfigValue(key, juce::String(text)); };
        return st;
    }

    // Classic: native/2..3x the panel, never narrower than the header's buttons (G39: the maximum too, else a panel
    // narrower than its header at 3x, RhodesBassPiano, cannot reach the width naturalSize() asks for)
    // S-V23: no maximum of its own beyond the Simple view's (a maximised window or a large screen); the panel inside
    // stays at most 3x and centred on white (resized())
    void applyClassicLimits()
    {
        const int minW = juce::jmin(headerMinWidth(), classicW_ * 3);
        setResizeLimits(juce::jmax(classicW_ / 2, minW), classicH_ / 2 + kHeaderH, kMaxW, kMaxH);
    }

    // S-V23: the saved Classic size (editor incl. header), or {0, 0}
    juce::Point<int> savedClassicSize() const
    {
        const auto t = juce::StringArray::fromTokens(state_.state.getProperty("bjClassicSize").toString(), " ", "");
        if (t.size() != 2 || t[0].getIntValue() <= 0 || t[1].getIntValue() <= 0)
        {
            return {};
        }
        return {t[0].getIntValue(), t[1].getIntValue()};
    }

    // S-V23: open Classic maximised: it was maximised last time, or no size is saved yet (unless "classic = native")
    bool classicWantsFill() const
    {
        if (state_.state.getProperty("bjClassicMax").toString() == "1")
        {
            return true;
        }
        return savedClassicSize().x <= 0 && !loadConfigValue("classic").equalsIgnoreCase("native");
    }

    // S-V23: a resize of the shown Classic view (by the user, the host or the window manager) is remembered; our own
    // sizeTo() and the app's maximise steps are not. Maximised keeps the size to go back to.
    void rememberClassicSize()
    {
        if (sizing_ || !isShowing() || (hooks_.windowPending && hooks_.windowPending()))
        {
            return;
        }
        const bool max = hooks_.windowMaximised && hooks_.windowMaximised();
        if (state_.state.getProperty("bjClassicMax").toString() != (max ? "1" : "0"))
        {
            state_.state.setProperty("bjClassicMax", max ? "1" : "0", nullptr);
        }
        const auto sz = juce::String(getWidth()) + " " + juce::String(getHeight());
        if (!max && state_.state.getProperty("bjClassicSize").toString() != sz)
        {
            state_.state.setProperty("bjClassicSize", sz, nullptr);
        }
    }

    static const char* viewName(View v)
    {
        return v == View::Simple ? "simple" : v == View::Schematic ? "schematic" : "classic";
    }

    void setCompact(bool c)
    {
        compact_ = c;
        state_.state.setProperty("bjSize", c ? "compact" : "normal", nullptr);
        setView(view(), false, true);
    }

    void setView(View v, bool remember, bool force = false)
    {
        const juce::ScopedValueSetter<bool> guard(sizing_, true); // S-V23: a view change is no resize to remember
        if (remember)
        {
            state_.state.setProperty("bjView", viewName(v), nullptr);
        }
        if (!force && v == view() && (simple_ || classic_ || schematic_))
        {
            return;
        }
        const bool simple = v == View::Simple;
        // header buttons of the new view first: Classic's minimum width depends on them (G39: the Simple view's
        // preset box made Classic 798 px wide after a switch, not on a fresh start)
        fillPresets(v == View::Simple);
        compactBtn_.setVisible(v != View::Classic);
        classic_.reset();
        simple_.reset();
        schematic_.reset();
        keyboard_.reset();
        if (v == View::Schematic)
        {
            schematic_ = std::make_unique<SchematicView>(state_, makeSchematic_());
            schematic_->setPalette(palette_);
            schematic_->onOpen = [this](const std::string& layer, const std::string& section) {
                openSection(layer, section);
            };
            schematic_->onLayer = [this] { announce(); };
            schematic_->setLayoutStore(layoutStore("bjSchPos", "schematic layout"));
            addAndMakeVisible(*schematic_);
            if (keys_ != nullptr)
            {
                makeKeyboard();
            }
            const int kh = keyboard_ ? keyboard_->preferredHeight() : 0;
            setResizeLimits(420, 260, kMaxW, kMaxH);
            // S-V21: the drawing scales to the window; Compact only starts smaller (in a DAW)
            sizeTo(compact_ ? 900 : 1200, (compact_ ? 470 : 620) + kHeaderH + kh);
            schematicReport();
        }
        else if (simple)
        {
            simple_ = std::make_unique<SimpleView>(processor, compact_);
            simple_->setPalette(palette_);
            simple_->setLayoutStore(layoutStore("bjSimpleOrder", "simple layout"));
            addAndMakeVisible(*simple_);
            if (keys_ != nullptr)
            {
                makeKeyboard();
            }
            const int kh = keyboard_ ? keyboard_->preferredHeight() : 0;
            const int w = juce::jlimit(600, 1500, simple_->preferredWidth());
            const int h = juce::jlimit(300 + kh, 900 + kh, simple_->heightForWidth(w) + kHeaderH + kh);
            setResizeLimits(420, 260, kMaxW, kMaxH);
            sizeTo(w, h);
            report();
        }
        else
        {
            classic_ = makeClassic_();
            classicW_ = classic_->getWidth();
            classicH_ = classic_->getHeight();
            classic_->setResizable(false, false); // the host window resizes, not the child
            addAndMakeVisible(*classic_);
            const int minW = juce::jmin(headerMinWidth(), classicW_ * 3);
            applyClassicLimits();
            const auto saved = savedClassicSize();
            if (saved.x > 0)
            {
                sizeTo(juce::jlimit(juce::jmax(classicW_ / 2, minW), kMaxW, saved.x),
                       juce::jlimit(classicH_ / 2 + kHeaderH, kMaxH, saved.y));
            }
            else if (processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone && classicWantsFill())
            {
                // S-V23: a plugin's first open: the largest size that fits the work area (the host adds its frame)
                const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                double k = 1.0;
                if (d != nullptr)
                {
                    const double aw = d->userArea.getWidth() * 0.9, ah = d->userArea.getHeight() * 0.85 - kHeaderH;
                    k = juce::jlimit(0.5, 3.0, juce::jmin(aw / classicW_, ah / classicH_));
                }
                sizeTo(juce::jmax((int) std::lround(classicW_ * k), minW), (int) std::lround(classicH_ * k) + kHeaderH);
            }
            else
            {
                sizeTo(juce::jmax(classicW_, minW), classicH_ + kHeaderH);
            }
            if (presets_ != nullptr && juce::SystemStats::getEnvironmentVariable("BRISBANE_PRESET_SELFTEST", {}) == "1")
            {
                presetSelftest();
            }
        }
        // re-create the resize corner so it sits above the new view
        setResizable(false, false);
        setResizable(true, true);
        compactBtn_.setButtonText(compact_ ? "Compact" : "Normal");
        compactBtn_.setToggleState(compact_, juce::dontSendNotification);
        classicBtn_.setToggleState(v == View::Classic, juce::dontSendNotification);
        simpleBtn_.setToggleState(simple, juce::dontSendNotification);
        schematicBtn_.setToggleState(v == View::Schematic, juce::dontSendNotification);
        resized();
        repaint();
        if (hooks_.viewWantsFill)
        {
            hooks_.viewWantsFill(v != View::Classic || classicWantsFill());
        }
        announce();
    }

    // The view's own size. In the standalone the app sizes the window (viewWantsFill): a filling view keeps the
    // maximised window, Classic gets its natural size once the window manager has let go of the maximised state.
    void sizeTo(int w, int h)
    {
        natural_ = {w, h};
        if (!hooks_.viewWantsFill)
        {
            const juce::ScopedValueSetter<bool> guard(sizing_, true);
            setSize(w, h);
        }
    }

    // S-V21: JUCE's window items (Linux standalone, native frame)
    void showOptionsMenu()
    {
        if (!hooks_.addWindowItems)
        {
            return;
        }
        juce::PopupMenu m;
        hooks_.addWindowItems(m);
        juce::Component::SafePointer<EditorHost> self(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&optionsBtn_), [self](int id) {
            if (self != nullptr && id > 0 && self->hooks_.windowItemChosen)
            {
                self->hooks_.windowItemChosen(id); // may delete this editor (Reset)
            }
        });
    }

    // Schematic click: the Simple view, scrolled to the module
    void openSection(const std::string& layer, const std::string& section)
    {
        juce::Component::SafePointer<EditorHost> self(this);
        const juce::String l(layer), sct(section);
        // not from inside the schematic's own mouse handler: setView deletes it
        juce::MessageManager::callAsync([self, l, sct] {
            if (self == nullptr)
            {
                return;
            }
            self->setView(View::Simple, true);
            // a layer's edge may name a shared module (no layer)
            const bool ok = self->simple_ != nullptr && (self->simple_->showSection(l, sct) ||
                                                         (l.isNotEmpty() && self->simple_->showSection({}, sct)));
            if (testEnv())
            {
                std::fprintf(stderr, "BRISBANE_SCHEMATIC_OPEN %s \"%s\" %s\n", self->processor.getName().toRawUTF8(),
                             sct.toRawUTF8(), ok ? "PASS" : "FAIL");
            }
        });
    }

    // T-V47: problems of the diagram against the parameters and the Simple view modules; with the selftest, every
    // condition parameter is moved to both ends and the live state must follow
    void schematicReport()
    {
        if (!testEnv() || !schematic_)
        {
            return;
        }
        const auto& d = schematic_->diagram();
        std::set<std::string> ids;
        std::vector<std::string> names;
        std::vector<juce::String> idOf;
        for (auto* ap : processor.getParameters())
        {
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(ap))
            {
                ids.insert(rp->getParameterID().toStdString());
                names.push_back(rp->getName(64).toStdString());
            }
        }
        std::set<std::pair<std::string, std::string>> sections;
        for (auto& l : modules::group(names, (size_t) SimpleView::kMaxSectionControls).layers)
        {
            for (auto& m : l.modules)
            {
                sections.insert({l.title, m.title});
            }
        }
        const auto problems = schematic::check(d, ids, sections);
        int solid = 0, used = 0;
        for (bool b : schematic_->state().edgeSolid)
        {
            solid += b ? 1 : 0;
        }
        for (bool b : schematic_->state().blockUsed)
        {
            used += b ? 1 : 0;
        }
        const auto name = processor.getName();
        for (auto& p : problems)
        {
            std::fprintf(stderr, "BRISBANE_SCHEMATIC_PROBLEM %s %s\n", name.toRawUTF8(), p.c_str());
        }
        // the switches: per edge and condition, with the edge's other conditions made to hold, the condition's
        // parameter at both ends or at its own value (3-way switches) must turn the edge on and off
        int conds = 0, dead = 0;
        if (juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_SELFTEST", {}) == "1")
        {
            auto holdValue = [this](const schematic::Cond& c) {
                auto* prm = state_.getParameter(juce::String(c.param));
                const float lo = prm->convertFrom0to1(0.0f), hi = prm->convertFrom0to1(1.0f);
                switch (c.op)
                {
                    case '=':
                        return prm->convertTo0to1(c.value);
                    case '<':
                        return 0.0f;
                    case '!':
                        return std::abs(lo - c.value) < 1e-3f ? 1.0f : 0.0f;
                    default:
                        break;
                }
                return hi > c.value ? 1.0f : 0.0f;
            };
            for (size_t ei = 0; ei < d.edges.size(); ++ei)
            {
                auto& e = d.edges[ei];
                bool known = true;
                for (auto& c : e.when)
                {
                    known = known && state_.getParameter(juce::String(c.param)) != nullptr;
                }
                if (!known)
                {
                    continue;
                }
                std::vector<std::pair<juce::RangedAudioParameter*, float>> saved;
                for (auto& c : e.when)
                {
                    auto* prm = state_.getParameter(juce::String(c.param));
                    saved.push_back({prm, prm->getValue()});
                }
                for (size_t ci = 0; ci < e.when.size(); ++ci)
                {
                    conds++;
                    for (size_t cj = 0; cj < e.when.size(); ++cj)
                    {
                        if (cj != ci)
                        {
                            state_.getParameter(juce::String(e.when[cj].param))
                                ->setValueNotifyingHost(holdValue(e.when[cj]));
                        }
                    }
                    auto* prm = state_.getParameter(juce::String(e.when[ci].param));
                    // both ends, the condition's own value (a middle position of a 3-way switch)
                    // and the middle of the range (a window such as > 0 and < 1)
                    bool on[4];
                    const float probe[4] = {0.0f, 1.0f, prm->convertTo0to1(e.when[ci].value), 0.5f};
                    for (int k = 0; k < 4; ++k)
                    {
                        prm->setValueNotifyingHost(probe[k]);
                        on[k] = schematic::evaluate(d, schematic_->lookup()).edgeOn[ei];
                    }
                    if (on[0] == on[1] && on[1] == on[2] && on[2] == on[3])
                    {
                        dead++;
                        std::fprintf(stderr, "BRISBANE_SCHEMATIC_PROBLEM %s edge %s->%s: %s changes nothing\n",
                                     name.toRawUTF8(), e.from.c_str(), e.to.c_str(), e.when[ci].param.c_str());
                    }
                }
                for (auto& sv : saved)
                {
                    sv.first->setValueNotifyingHost(sv.second);
                }
            }
            schematic_->refresh();
        }
        std::fprintf(stderr, "BRISBANE_SCHEMATIC %s blocks=%d edges=%d solid=%d used=%d problems=%d conds=%d dead=%d\n",
                     name.toRawUTF8(), (int) d.blocks.size(), (int) d.edges.size(), solid, used,
                     (int) problems.size() + dead, conds, dead);
    }

    // keyboard open or closed: saved with the state ("bjKeys"), default from the config ("keyboard = shown|hidden")
    void makeKeyboard()
    {
        keyboard_ = std::make_unique<KeyboardPanel>(*keys_);
        keyboard_->setPalette(palette_);
        auto v = state_.state.getProperty("bjKeys").toString();
        if (v.isEmpty())
        {
            v = loadConfigValue("keyboard");
        }
        keyboard_->setOpen(!v.equalsIgnoreCase("hidden"));
        keyboard_->onToggle = [this](bool open) {
            state_.state.setProperty("bjKeys", open ? "shown" : "hidden", nullptr);
            resized();
        };
        addAndMakeVisible(*keyboard_);
        resized();
    }

    // T-V45: play one note per manual through the keyboard state, as a click does; after 1.5 s the processor must
    // have seen them in processBlock (needs a running audio device)
    void keyboardSelftest()
    {
        const int before = keys_->noteOns.load();
        const int n = (int) keys_->manuals.size();
        for (int i = 0; i < n; ++i)
        {
            keys_->state.noteOn(juce::jlimit(1, 16, keys_->manuals[(size_t) i].channel()), 60 + i, 0.8f);
        }
        juce::Component::SafePointer<EditorHost> self(this);
        const auto name = processor.getName();
        juce::Timer::callAfterDelay(1500, [self, before, n, name] {
            if (self == nullptr || self->keys_ == nullptr)
            {
                return;
            }
            for (int i = 0; i < n; ++i)
            {
                self->keys_->state.noteOff(juce::jlimit(1, 16, self->keys_->manuals[(size_t) i].channel()), 60 + i,
                                           0.0f);
            }
            const int got = self->keys_->noteOns.load() - before;
            std::fprintf(stderr, "BRISBANE_KEYS %s %s manuals=%d notes=%d\n", name.toRawUTF8(),
                         got >= n ? "PASS" : "FAIL", n, got);
        });
    }

    // Preset box and Save as: all views (G45; the Classic panel keeps its own memory buttons too)
    void fillPresets(bool simple)
    {
        presetBox_.clear(juce::dontSendNotification);
        const auto list = presets_ != nullptr ? presets_->list() : std::vector<int>{};
        for (int slot : list)
        {
            presetBox_.addItem(presets_->label(slot), slot + 1);
        }
        if (presets_ != nullptr && presets_->current() >= 0)
        {
            presetBox_.setSelectedId(presets_->current() + 1, juce::dontSendNotification);
        }
        presetBox_.setVisible(!list.empty());
        saveBtn_.setVisible(!list.empty() && presets_->canSave());
        if (testEnv())
        {
            std::fprintf(stderr, "BRISBANE_PRESETS_LIST %s count=%d view=%s save=%d\n", processor.getName().toRawUTF8(),
                         (int) list.size(), simple ? "simple" : "other", saveBtn_.isVisible() ? 1 : 0);
            // G44 (T-V67): the first preset's label, "Memory nnn" when the synth has no auto names
            std::fprintf(stderr, "BRISBANE_PRESET_LABEL %s\n",
                         list.empty() ? "-" : presets_->label(list.front()).toRawUTF8());
        }
    }

    // G45: name dialog; a named (user) preset in the box can be overwritten, else a new slot
    void askSaveAs()
    {
        if (presets_ == nullptr || !presets_->canSave())
        {
            return;
        }
        const int cur = presets_->current();
        const auto curName = cur >= 0 ? presets_->userName(cur) : juce::String();
        auto* w = new juce::AlertWindow("Save as", "Name of the new preset:", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor("name", curName, {});
        w->addButton("Save new", 1, juce::KeyPress(juce::KeyPress::returnKey));
        if (curName.isNotEmpty())
        {
            w->addButton("Overwrite " + curName, 2);
        }
        w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        juce::Component::SafePointer<EditorHost> self(this);
        w->enterModalState(true, juce::ModalCallbackFunction::create([self, w, cur](int r) {
                               const std::unique_ptr<juce::AlertWindow> owned(w);
                               const auto nm = w->getTextEditorContents("name").trim();
                               if (self == nullptr || r == 0 || nm.isEmpty())
                               {
                                   return;
                               }
                               const int slot = self->presets_->saveAs(nm, r == 2 ? cur : -1);
                               if (slot < 0)
                               {
                                   juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                                          "Save as", "No free memory slot left.");
                                   return;
                               }
                               self->fillPresets(self->view() == View::Simple);
                           }),
                           false);
    }

    // T-V46: BRISBANE_PRESET_SELFTEST=1 with the Classic view open: every factory memory loaded through the panel and
    // through the preset list must give the same parameters
    void presetSelftest()
    {
        juce::Component::SafePointer<EditorHost> self(this);
        juce::Timer::callAfterDelay(1500, [self] {
            if (self == nullptr || self->presets_ == nullptr || !self->classic_)
            {
                return;
            }
            juce::String log;
            const int bad = self->presets_->selftest(log);
            std::fprintf(stderr, "%sBRISBANE_PRESETS %s %s (%d memories differ)\n", log.toRawUTF8(),
                         self->processor.getName().toRawUTF8(), bad ? "FAIL" : "PASS", bad);
        });
    }

    static bool testEnv()
    {
        return juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_REPORT", {}) == "1" ||
               juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_SELFTEST", {}) == "1";
    }

    // T-V40: once on screen, print the view and the screen centres of the two view buttons
    // S-V21: the window may still be maximising (the app asks 300 ms after a view change, then the window
    // manager): print once the window's bounds held still for 300 ms and the window has no step left (at most ~10 s)
    void announce()
    {
        if (!testEnv())
        {
            return;
        }
        const int gen = ++announceGen_;
        juce::Component::SafePointer<EditorHost> self(this);
        juce::Timer::callAfterDelay(700, [self, gen] {
            if (self != nullptr)
            {
                self->announceWhenSettled(gen, {}, 0);
            }
        });
    }

    void announceWhenSettled(int gen, juce::Rectangle<int> before, int tries)
    {
        if (gen != announceGen_) // a newer view change announces itself
        {
            return;
        }
        const auto now = getTopLevelComponent()->getScreenBounds();
        const bool busy = hooks_.windowBusy && hooks_.windowBusy();
        if ((now != before || !isShowing() || busy) && tries < 30)
        {
            juce::Component::SafePointer<EditorHost> self(this);
            juce::Timer::callAfterDelay(300, [self, gen, now, tries] {
                if (self != nullptr)
                {
                    self->announceWhenSettled(gen, now, tries + 1);
                }
            });
            return;
        }
        printAnnounce();
    }

    void printAnnounce()
    {
        juce::Component::SafePointer<EditorHost> self(this);
        {
            if (self == nullptr || !self->isShowing())
            {
                return;
            }
            auto centreOf = [](juce::Component& b) {
                return b.isVisible() ? b.getScreenBounds().getCentre() : juce::Point<int>(-1, -1);
            };
            auto c = centreOf(self->classicBtn_), s = centreOf(self->simpleBtn_), m = centreOf(self->schematicBtn_);
            auto o = centreOf(self->optionsBtn_), kc = centreOf(self->contrastBtn_), z = centreOf(self->compactBtn_);
            const auto w = self->getTopLevelComponent()->getScreenBounds();
            std::fprintf(
                stderr,
                "BRISBANE_EDITOR view=%s classic=%d,%d simple=%d,%d schematic=%d,%d options=%d,%d contrast=%d,%d "
                "size=%d,%d %s window=%d,%d,%d,%d\n",
                viewName(self->view()), c.x, c.y, s.x, s.y, m.x, m.y, o.x, o.y, kc.x, kc.y, z.x, z.y,
                self->compact_ ? "compact" : "normal", w.getX(), w.getY(), w.getWidth(), w.getHeight());
            if (self->schematic_) // T-V47: screen centres of the layer buttons and of the shown blocks that open a module
            {
                juce::String at;
                const auto& d = self->schematic_->diagram();
                const auto& layers = self->schematic_->layers();
                if (!layers.empty())
                {
                    juce::String ls;
                    for (size_t k = 0; k < layers.size(); ++k)
                    {
                        const auto p = self->schematic_->layerButtonCentre((int) k);
                        ls << " " << juce::String(layers[k]).replaceCharacter(' ', '_') << "=" << p.x << "," << p.y;
                    }
                    std::fprintf(
                        stderr, "BRISBANE_SCHEMATIC_LAYERS shown=%s%s\n",
                        juce::String(layers[(size_t) self->schematic_->layer()]).replaceCharacter(' ', '_').toRawUTF8(),
                        ls.toRawUTF8());
                }
                for (size_t i = 0; i < d.blocks.size(); ++i)
                {
                    if (!d.blocks[i].section.empty() && self->schematic_->blockShown(i))
                    {
                        const auto p = self->schematic_->blockCentre(i);
                        at << " " << juce::String(d.blocks[i].id) << "=" << p.x << "," << p.y;
                    }
                }
                std::fprintf(stderr, "BRISBANE_SCHEMATIC_AT%s\n", at.toRawUTF8());
            }
        }
    }

    void report()
    {
        const bool st = juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_SELFTEST", {}) == "1";
        if (!testEnv() || !simple_)
        {
            return;
        }
        const auto r = simple_->report();
        std::fprintf(
            stderr,
            "BRISBANE_SIMPLE %s params=%d faders=%d toggles=%d choices=%d sections=%d names-2line=%d "
            "names-small=%d names-cut=%d hidden=%d largest=%d layers=%d keyboards=%d onoff=%d switches=%d/%d size=%s width=%d\n",
            processor.getName().toRawUTF8(), r.params, r.faders, r.toggles, r.choices, r.sections, r.twoLine, r.smaller,
            r.cut, r.hidden, r.largest, r.layers, keyboard_ ? keyboard_->manuals() : 0, r.onoff, r.switchOnOff,
            r.switchList, simple_->compact() ? "compact" : "normal", simple_->preferredWidth());
        for (auto& n : r.cutNames)
        {
            std::fprintf(stderr, "BRISBANE_SIMPLE_CUT %s \"%s\"\n", processor.getName().toRawUTF8(), n.toRawUTF8());
        }
        if (st && keyboard_ && keys_)
        {
            keyboardSelftest();
        }
        if (st)
        {
            juce::String log;
            const int bad = simple_->selftest(log);
            std::fprintf(stderr, "%sBRISBANE_SIMPLE_SELFTEST %s %s (%d of %d controls broken)\n", log.toRawUTF8(),
                         processor.getName().toRawUTF8(), bad ? "FAIL" : "PASS", bad, r.params);
        }
    }

    void applyContrast(const ContrastSetting& s)
    {
        contrast_ = s;
        palette_ = Palette(s.ratio);
        laf_.apply(s.ratio);
        contrastBtn_.setButtonText("Contrast " + s.name);
        if (simple_)
        {
            simple_->setPalette(palette_);
        }
        if (schematic_)
        {
            schematic_->setPalette(palette_);
        }
        if (keyboard_)
        {
            keyboard_->setPalette(palette_);
        }
        sendLookAndFeelChange();
        repaint();
    }

    void showContrastMenu()
    {
        juce::PopupMenu m;
        m.addItem(1, "AA 4.5:1", true, contrast_.name == "AA");
        m.addItem(2, "AAA 7:1", true, contrast_.name == "AAA");
        m.addItem(3, "Max 21:1", true, contrast_.name == "Max");
        const bool custom = contrast_.name != "AA" && contrast_.name != "AAA" && contrast_.name != "Max";
        m.addItem(4, custom ? "Custom " + contrast_.name + ":1..." : juce::String("Custom..."), true, custom);
        juce::Component::SafePointer<EditorHost> self(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&contrastBtn_), [self](int id) {
            if (self == nullptr || id == 0)
            {
                return;
            }
            if (id == 4)
            {
                self->askCustomRatio();
                return;
            }
            self->setContrast(parseContrast(id == 1 ? "AA" : id == 2 ? "AAA" : "Max"));
        });
    }

    void askCustomRatio()
    {
        auto* w = new juce::AlertWindow("Contrast",
                                        "Minimum contrast ratio (4.5 .. 21):", juce::MessageBoxIconType::NoIcon, this);
        w->setLookAndFeel(&laf_);
        w->addTextEditor("ratio", juce::String(contrast_.ratio, 2));
        w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        juce::Component::SafePointer<EditorHost> self(this);
        w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int r) {
                               if (self != nullptr && r == 1)
                               {
                                   self->setContrast(parseContrast(w->getTextEditorContents("ratio")));
                               }
                           }),
                           true);
    }

    void setContrast(const ContrastSetting& s)
    {
        saveContrast(s);
        applyContrast(s);
        if (hooks_.contrastChanged)
        {
            hooks_.contrastChanged(s);
        }
    }

    juce::AudioProcessorValueTreeState& state_;
    ClassicFactory makeClassic_;
    bool simpleAvailable_ = true;
    UiKeys* keys_ = nullptr;
    Presets* presets_ = nullptr;
    SchematicFactory makeSchematic_ = nullptr;
    SimpleLookAndFeel laf_; // declared before the components that use it
    Palette palette_{4.5};
    ContrastSetting contrast_;
    juce::Label title_;
    juce::TextButton classicBtn_{"Classic"}, simpleBtn_{"Simple"}, schematicBtn_{"Schematic"}, contrastBtn_{"Contrast"};
    juce::TextButton compactBtn_{"Compact"}, optionsBtn_{"Options"};
    WindowHooks hooks_;
    bool compact_ = true;
    juce::Point<int> natural_{700, 430};
    int announceGen_ = 0;
    juce::ComboBox presetBox_;
    juce::Label presetLabel_;
    juce::TextButton saveBtn_{"Save as..."};
    struct Tick : juce::Timer
    {
        std::function<void()> onTick;
        void timerCallback() override
        {
            if (onTick)
            {
                onTick();
            }
        }
    } presetPoll_;
    juce::TooltipWindow tooltips_{this, 1500};
    std::unique_ptr<juce::AudioProcessorEditor> classic_;
    std::unique_ptr<SimpleView> simple_;
    std::unique_ptr<SchematicView> schematic_;
    std::unique_ptr<KeyboardPanel> keyboard_;
    int classicW_ = 700, classicH_ = 400;
    bool sizing_ = false; // S-V23: our own setSize, not remembered
};

} // namespace bj
