// BjEditorHost.h — Brisbane P4.7 (Spec S-V19): the editor every synth returns from createEditor().
// A header (synth name, Classic | Simple, Contrast) above one of two views:
//   Classic: the synth's own Brighton editor, unchanged, as a child component (aspect kept, centred);
//   Simple:  bj::SimpleView (BjSimpleView.h), built from the host parameters.
// The view is saved in the processor state (apvts.state property "bjView"); a new instance takes the
// default from <config>/standalone.conf "view = classic|simple" (default classic). Switching to Simple
// deletes the Brighton editor, which tears the panel down like an editor close (S-V10).
// Env: BRISBANE_SIMPLE_REPORT=1 prints the Simple view's control counts to stderr (T-V39);
// BRISBANE_SIMPLE_SELFTEST=1 also moves every control and checks its parameter (T-V41).
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>

#include "BjContrast.h"
#include "BjSimpleView.h"

namespace bj
{

class EditorHost : public juce::AudioProcessorEditor
{
public:
    using ClassicFactory = std::function<std::unique_ptr<juce::AudioProcessorEditor>()>;
    static constexpr int kHeaderH = 30;

    // simpleAvailable = false: Classic only, no view buttons (Mixer: 1533 parameters, user 2026-12-20)
    EditorHost(juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& state, ClassicFactory classic,
               bool simpleAvailable = true)
        : juce::AudioProcessorEditor(p), state_(state), makeClassic_(std::move(classic)), simpleAvailable_(simpleAvailable)
    {
        setLookAndFeel(&laf_);
        applyContrast(loadContrast());
        title_.setText(p.getName(), juce::dontSendNotification);
        title_.setFont(juce::Font(15.0f, juce::Font::bold));
        addAndMakeVisible(title_);
        for (auto* b : {&classicBtn_, &simpleBtn_})
        {
            b->setClickingTogglesState(false);
            if (simpleAvailable_)
                addAndMakeVisible(*b);
        }
        classicBtn_.setTooltip("The original Bristol panel");
        simpleBtn_.setTooltip("One fader per parameter, the same look for every synth");
        classicBtn_.onClick = [this] { setView(false, true); };
        simpleBtn_.onClick = [this] { setView(true, true); };
        contrastBtn_.setTooltip("Contrast: AA 4.5:1, AAA 7:1, Max 21:1 or a custom minimum ratio");
        contrastBtn_.onClick = [this] { showContrastMenu(); };
        addAndMakeVisible(contrastBtn_);

        setResizable(true, true);
        auto v = state_.state.getProperty("bjView").toString();
        if (v.isEmpty())
            v = loadConfigValue("view");
        setView(simpleAvailable_ && v.equalsIgnoreCase("simple"), false);
    }

    ~EditorHost() override
    {
        classic_.reset(); // Brighton teardown before the look-and-feel goes
        simple_.reset();
        setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette_.bg);
        g.setColour(palette_.text);
        g.drawHorizontalLine(kHeaderH - 1, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto h = r.removeFromTop(kHeaderH - 1).reduced(6, 3);
        contrastBtn_.setBounds(h.removeFromRight(110));
        h.removeFromRight(12);
        simpleBtn_.setBounds(h.removeFromRight(72));
        classicBtn_.setBounds(h.removeFromRight(72));
        title_.setBounds(h);
        r.removeFromTop(1);
        if (simple_)
            simple_->setBounds(r);
        if (classic_)
        {
            // keep the panel's aspect ratio, centred on white
            const double ar = (double) classicW_ / (double) juce::jmax(1, classicH_);
            int w = r.getWidth(), hh = (int) std::lround(w / ar);
            if (hh > r.getHeight())
            {
                hh = r.getHeight();
                w = (int) std::lround(hh * ar);
            }
            classic_->setBounds(r.withSizeKeepingCentre(w, hh));
        }
    }

    bool isSimple() const { return simple_ != nullptr; }

private:
    void setView(bool simple, bool remember)
    {
        if (remember)
            state_.state.setProperty("bjView", simple ? "simple" : "classic", nullptr);
        if (simple == isSimple() && (simple_ || classic_))
            return;
        classic_.reset();
        simple_.reset();
        if (simple)
        {
            simple_ = std::make_unique<SimpleView>(processor);
            simple_->setPalette(palette_);
            addAndMakeVisible(*simple_);
            const int w = juce::jlimit(600, 1500, simple_->preferredWidth());
            const int h = juce::jlimit(300, 900, simple_->heightForWidth(w) + kHeaderH);
            setResizeLimits(420, 260, 4000, 3000);
            setSize(w, h);
            report();
        }
        else
        {
            classic_ = makeClassic_();
            classicW_ = classic_->getWidth();
            classicH_ = classic_->getHeight();
            classic_->setResizable(false, false); // the host window resizes, not the child
            addAndMakeVisible(*classic_);
            setResizeLimits(classicW_ / 2, classicH_ / 2 + kHeaderH, classicW_ * 3, classicH_ * 3 + kHeaderH);
            setSize(classicW_, classicH_ + kHeaderH);
        }
        // re-create the resize corner so it sits above the new view
        setResizable(false, false);
        setResizable(true, true);
        classicBtn_.setToggleState(!simple, juce::dontSendNotification);
        simpleBtn_.setToggleState(simple, juce::dontSendNotification);
        resized();
        repaint();
        announce();
    }

    static bool testEnv()
    {
        return juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_REPORT", {}) == "1" ||
               juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_SELFTEST", {}) == "1";
    }

    // T-V40: once on screen, print the view and the screen centres of the two view buttons
    void announce()
    {
        if (!testEnv())
            return;
        juce::Component::SafePointer<EditorHost> self(this);
        juce::Timer::callAfterDelay(700, [self] {
            if (self == nullptr || !self->isShowing())
                return;
            auto c = self->classicBtn_.getScreenBounds().getCentre(), s = self->simpleBtn_.getScreenBounds().getCentre();
            std::fprintf(stderr, "BRISBANE_EDITOR view=%s classic=%d,%d simple=%d,%d\n",
                         self->isSimple() ? "simple" : "classic", c.x, c.y, s.x, s.y);
        });
    }

    void report()
    {
        const bool st = juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_SELFTEST", {}) == "1";
        if (!testEnv() || !simple_)
            return;
        const auto r = simple_->report();
        std::fprintf(stderr,
                     "BRISBANE_SIMPLE %s params=%d faders=%d toggles=%d choices=%d sections=%d names-2line=%d "
                     "names-small=%d names-cut=%d\n",
                     processor.getName().toRawUTF8(), r.params, r.faders, r.toggles, r.choices, r.sections, r.twoLine,
                     r.smaller, r.cut);
        for (auto& n : r.cutNames)
            std::fprintf(stderr, "BRISBANE_SIMPLE_CUT %s \"%s\"\n", processor.getName().toRawUTF8(), n.toRawUTF8());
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
            simple_->setPalette(palette_);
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
                return;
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
        auto* w = new juce::AlertWindow("Contrast", "Minimum contrast ratio (4.5 .. 21):", juce::MessageBoxIconType::NoIcon,
                                        this);
        w->setLookAndFeel(&laf_);
        w->addTextEditor("ratio", juce::String(contrast_.ratio, 2));
        w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        juce::Component::SafePointer<EditorHost> self(this);
        w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int r) {
                               if (self != nullptr && r == 1)
                                   self->setContrast(parseContrast(w->getTextEditorContents("ratio")));
                           }),
                           true);
    }

    void setContrast(const ContrastSetting& s)
    {
        saveContrast(s);
        applyContrast(s);
    }

    juce::AudioProcessorValueTreeState& state_;
    ClassicFactory makeClassic_;
    bool simpleAvailable_ = true;
    SimpleLookAndFeel laf_; // declared before the components that use it
    Palette palette_{4.5};
    ContrastSetting contrast_;
    juce::Label title_;
    juce::TextButton classicBtn_{"Classic"}, simpleBtn_{"Simple"}, contrastBtn_{"Contrast"};
    juce::TooltipWindow tooltips_{this, 1500};
    std::unique_ptr<juce::AudioProcessorEditor> classic_;
    std::unique_ptr<SimpleView> simple_;
    int classicW_ = 700, classicH_ = 400;
};

} // namespace bj
