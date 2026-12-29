// BjSimpleView.h — Brisbane P4.7 (Spec S-V19): the Simple view, one editor for every synth.
// Built at run time from the processor's host parameters, no per-synth code:
//   float / int parameter -> vertical fader with a value box (host text, typed values accepted)
//   bool parameter, or one with only the values 0 and 1 -> On/Off button (S-V21)
//   choice parameter      -> choice box
// Double-click on a fader returns it to the default; the hover text gives name, range and default.
// Layers and modules (BjModules.h): parameters sort into layers ("Upper", "CH-I", "Layer A", "OP1"; boxes with a
// title over the full width) and inside them into modules by type, VCO / NOISE / MIX / VCF / VCA / ENV / LFO / FX,
// in signal-flow order, each with its title bar in the LMW unit tint (VCO red, NOISE orange, VCF yellow, VCA green,
// ENV blue, LFO purple, MIX grey, FX light yellow); other names group by their first word as before. Modules wrap
// into rows on a very light grey; the view scrolls. Placeholders (Spare, Dummy, Unused, Reserved, Withdrawn, Picture, Pad)
// are left out (host and Classic view keep them).
// Normal / Compact (S-V21): Compact has narrower columns, shorter faders and smaller boxes; names keep their sizes.
// Drawn with the bj::Palette of BjContrast.h (white, black, one grey), so it is sharp at every size.
// G40 (S-V24): a module moves by dragging its title bar inside its layer (a bar marks where it goes; Esc cancels;
// the view scrolls near its edges); modules flow into rows as before, only the order changes. Right-click: Move
// first / left / right / last (on a title), Reset layout, Factory layout, Save layout as my default, Forget my
// default. The order is kept through a layout::Store (BjLayout.h) the editor gives.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <map>
#include <utility>
#include <memory>
#include <vector>

#include "BjContrast.h"
#include "BjLayout.h"
#include "BjModules.h"
#include "BjRadio.h"

namespace bj {

// Long names (P4.7 follow-up): one line at 12 pt; else two lines split where they balance best (at a space,
// after a '-' or '/', which stay on the first line, or inside camelCase);
// then the same at 11 and 10 pt. Only a name that does not fit even then is cut, with an ellipsis (the
// hover text always has the full name); before that, common short forms (shortName). No horizontal squeezing,
// so every name stays readable.
struct NameFit
{
    juce::String line1, line2;
    float size = 12.0f;
    bool cut = false;
    int lines() const { return line2.isEmpty() ? 1 : 2; }
};

inline juce::String ellipsize(const juce::Font& f, const juce::String& t, float w)
{
    if (f.getStringWidthFloat(t) <= w)
    {
        return t;
    }
    const juce::String dots = juce::String::fromUTF8("\xe2\x80\xa6");
    auto r = t;
    while (r.isNotEmpty() && f.getStringWidthFloat(r.trimEnd() + dots) > w)
    {
        r = r.dropLastCharacters(1);
    }
    return r.trimEnd() + dots;
}

// Two-line splits of t: at each space (dropped), after each inner '-' or '/' (kept), and inside camelCase.
inline std::vector<std::pair<juce::String, juce::String>> nameSplits(const juce::String& t)
{
    std::vector<std::pair<juce::String, juce::String>> r;
    for (int i = 1; i < t.length() - 1; ++i)
    {
        const auto ch = t[i];
        if (ch == ' ')
        {
            r.push_back({t.substring(0, i).trimEnd(), t.substring(i + 1).trimStart()});
        }
        else if ((ch == '-' || ch == '/') && t[i - 1] != ' ' && t[i + 1] != ' ')
        {
            r.push_back({t.substring(0, i + 1), t.substring(i + 1)});
        }
        else if (juce::CharacterFunctions::isLowerCase(t[i - 1]) && juce::CharacterFunctions::isUpperCase(ch))
        {
            r.push_back({t.substring(0, i), t.substring(i)}); // camelCase: "PulseWidth|Mod"
        }
    }
    return r;
}

// Common short forms, used only for a name that does not fit at 10 pt on two lines (before cutting).
inline juce::String shortName(juce::String t)
{
    static const char* const forms[][2] = {
        {"Frequency", "Freq"}, {"frequency", "freq"}, {"semitones", "semi"}, {"Semitones", "Semi"},
        {"Resonance", "Res"},  {"Velocity", "Vel"},   {"Envelope", "Env"},   {"Oscillator", "Osc"},
        {"Modulation", "Mod"}, {"Amplitude", "Amp"},  {"Keyboard", "Kbd"},   {"Release", "Rel"},
        {"Amount", "Amt"},     {"Tracking", "Trk"},   {"Duration", "Dur"},   {"Scatter", "Scat"},
        {"Bandpass", "BP"},
    };
    for (auto& f : forms)
    {
        t = t.replace(f[0], f[1]);
    }
    return t;
}

inline NameFit fitName(const juce::String& rawText, float w, int maxLines = 2, bool allowShort = true)
{
    const auto text = rawText.trim();
    const auto splits = nameSplits(text);
    for (float size : {12.0f, 11.0f, 10.0f})
    {
        const juce::Font f(size);
        if (f.getStringWidthFloat(text) <= w)
        {
            return {text, {}, size, false};
        }
        if (maxLines < 2)
        {
            continue;
        }
        float best = 1.0e9f;
        NameFit fit;
        for (auto& [a, b] : splits)
        {
            const float m = juce::jmax(f.getStringWidthFloat(a), f.getStringWidthFloat(b));
            if (m < best)
            {
                best = m;
                fit = {a, b, size, false};
            }
        }
        if (best <= w)
        {
            return fit;
        }
    }
    // does not fit at 10 pt: try the short forms, else the first line takes the longest start that fits and
    // the rest is cut
    if (allowShort)
    {
        const auto shorter = shortName(text);
        if (shorter != text)
        {
            if (auto sf = fitName(shorter, w, maxLines, false); !sf.cut)
            {
                return sf;
            }
        }
    }
    const juce::Font f(10.0f);
    NameFit fit{{}, {}, 10.0f, true};
    if (maxLines < 2)
    {
        fit.line1 = ellipsize(f, text, w);
        return fit;
    }
    for (auto& [a, b] : splits) // in order: later splits give longer first lines
    {
        if (f.getStringWidthFloat(a) <= w)
        {
            fit.line1 = a;
            fit.line2 = ellipsize(f, b, w);
        }
    }
    if (fit.line1.isEmpty()) // the first word alone is too wide
    {
        fit.line1 = ellipsize(f, text, w);
        fit.line2 = {};
    }
    return fit;
}

// Draws a fitted name centred in r, its lines kept together.
inline void drawName(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r,
                     juce::Justification vertical = juce::Justification::verticallyCentred)
{
    const auto fit = fitName(text, (float) r.getWidth());
    const juce::Font f(fit.size);
    const int lh = (int) std::ceil(f.getHeight());
    auto block = r.withHeight(lh * fit.lines());
    if (vertical == juce::Justification::verticallyCentred)
    {
        block = block.withY(r.getY() + (r.getHeight() - block.getHeight()) / 2);
    }
    g.setFont(f);
    g.drawText(fit.line1, block.removeFromTop(lh), juce::Justification::centred, false);
    if (fit.lines() == 2)
    {
        g.drawText(fit.line2, block, juce::Justification::centred, false);
    }
}

// The name above a fader or choice box.
class NameLabel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit NameLabel(const juce::String& t) : text_(t) { setInterceptsMouseClicks(true, false); }
    void paint(juce::Graphics& g) override
    {
        g.setColour(findColour(juce::Label::textColourId));
        drawName(g, text_, getLocalBounds(), juce::Justification::bottom);
    }

private:
    juce::String text_;
};

// S-V21: a switch (bool, or a parameter with only 0 and 1): "On" filled in the text colour, "Off" outlined.
class OnOffButton : public juce::Button
{
public:
    OnOffButton() : juce::Button("OnOff") { setClickingTogglesState(true); }
    void paintButton(juce::Graphics& g, bool highlighted, bool) override
    {
        const auto ink = findColour(juce::ToggleButton::textColourId);
        const auto bg = findColour(juce::ResizableWindow::backgroundColourId);
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        const bool on = getToggleState();
        g.setColour(on ? ink : bg);
        g.fillRect(r);
        g.setColour(ink);
        g.drawRect(r, highlighted || hasKeyboardFocus(false) ? 2.0f : 1.0f);
        g.setColour(on ? bg : ink);
        g.setFont(juce::Font(juce::jmin(13.0f, r.getHeight() * 0.62f), juce::Font::bold));
        g.drawText(on ? "On" : "Off", r, juce::Justification::centred, false);
    }
};

// Look of the header and the Simple view: ContrastLookAndFeel colours, plus LMW-like faders (outlined track,
// filled part in the accent grey, a black cap) and toggles with the box on top and a wrapped name below.
class SimpleLookAndFeel : public ContrastLookAndFeel
{
public:
    // Dropdowns in a narrow column (radio groups, BjRadio.h: "Poly1", "Square"): a smaller arrow zone than JUCE's
    // 30 px, so the item text keeps the room.
    static juce::Rectangle<int> arrowZone(int w, int h)
    {
        const int aw = juce::jlimit(10, 18, h - 8);
        return {w - aw - 3, 0, aw, h};
    }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override
    {
        const auto box = juce::Rectangle<int>(0, 0, w, h).toFloat().reduced(0.5f);
        g.setColour(b.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(b.findColour(juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(box, 3.0f, b.hasKeyboardFocus(true) ? 2.0f : 1.0f);
        const auto a = arrowZone(w, h).toFloat();
        juce::Path p;
        p.startNewSubPath(a.getX() + 2.0f, a.getCentreY() - 2.5f);
        p.lineTo(a.getCentreX(), a.getCentreY() + 2.5f);
        p.lineTo(a.getRight() - 2.0f, a.getCentreY() - 2.5f);
        g.setColour(b.findColour(juce::ComboBox::arrowColourId).withAlpha(b.isEnabled() ? 1.0f : 0.3f));
        g.strokePath(p, juce::PathStrokeType(1.8f));
    }
    juce::Font getComboBoxFont(juce::ComboBox& b) override
    {
        return juce::Font(juce::jmin(14.0f, (float) b.getHeight() * 0.55f));
    }
    void positionComboBoxText(juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds(1, 1, arrowZone(b.getWidth(), b.getHeight()).getX() - 1, b.getHeight() - 2);
        l.setFont(getComboBoxFont(b));
        l.setMinimumHorizontalScale(0.7f);
    }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                          juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearVertical)
        {
            return ContrastLookAndFeel::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s);
        }
        const auto track = s.findColour(juce::Slider::trackColourId);
        const auto cap = s.findColour(juce::Slider::thumbColourId);
        const float tw = 8.0f, cx = (float) x + (float) w * 0.5f;
        juce::Rectangle<float> r(cx - tw * 0.5f, (float) y, tw, (float) h);
        g.setColour(track);
        g.drawRect(r, 1.0f);
        g.fillRect(r.withTop(pos));
        const float capW = juce::jmin((float) w - 4.0f, 34.0f), capH = 8.0f;
        // a background edge keeps the black cap off the grey track (every drawn pair: text/bg or accent/bg)
        const auto capR = juce::Rectangle<float>(capW, capH).withCentre({cx, pos});
        g.setColour(s.findColour(juce::Slider::backgroundColourId));
        g.fillRect(capR.expanded(1.0f));
        g.setColour(cap);
        g.fillRect(capR);
        if (s.hasKeyboardFocus(false))
        {
            g.setColour(cap);
            g.drawRect(juce::Rectangle<float>((float) x, (float) y - 2.0f, (float) w, (float) h + 4.0f), 1.0f);
        }
    }
    int getSliderThumbRadius(juce::Slider&) override { return 5; }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const auto text = b.findColour(juce::ToggleButton::textColourId);
        auto r = b.getLocalBounds();
        auto box = r.removeFromTop(20).withSizeKeepingCentre(16, 16).toFloat();
        g.setColour(text);
        g.drawRect(box, highlighted || b.hasKeyboardFocus(false) ? 2.0f : 1.0f);
        if (b.getToggleState())
        {
            g.fillRect(box.reduced(4.0f));
        }
        drawName(g, b.getButtonText(), r.reduced(1, 0), juce::Justification::top);
    }
};

class SimpleView : public juce::Component
{
public:
    static constexpr int kMaxColsPerSection = 10;
    static constexpr int kMaxSectionControls = 40;

    // Sizes (px at scale 1); S-V21 Normal and Compact
    struct Metrics
    {
        int colW, faderH, toggleH, choiceH, titleH, pad, gap, nameH, layerTitleH, valueH, choiceInset;
        float titleFont, layerFont;
    };
    static const Metrics& metrics(bool compact)
    {
        //                          colW faderH toggleH choiceH titleH pad gap nameH layerH valueH inset
        static const Metrics normal{68, 150, 26, 52, 22, 6, 5, 28, 26, 20, 12, 14.0f, 16.0f};
        static const Metrics small{58, 104, 22, 44, 20, 4, 4, 28, 22, 18, 10, 13.0f, 14.0f};
        return compact ? small : normal;
    }

    explicit SimpleView(juce::AudioProcessor& p, bool compact = false) : m_(metrics(compact)), compact_(compact)
    {
        content_.m = &m_;
        content_.owner = this;
        viewport_.setViewedComponent(&content_, false);
        viewport_.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport_);
        build(p);
    }

    struct Report
    {
        int params = 0, faders = 0, toggles = 0, choices = 0, sections = 0;
        int hidden = 0, largest = 0, layers = 0; // placeholders left out; controls in the largest module; layers
        int onoff = 0;                           // toggles that are 0/1 int or float parameters (S-V21), not bools
        int switchList = 0, switchOnOff = 0;     // BjRadio.h SwitchParams: listed; shown On/Off because listed
        int twoLine = 0, smaller = 0, cut = 0;   // names: on two lines, below 12 pt, cut with an ellipsis
        juce::StringArray cutNames;
    };
    Report report() const { return report_; }
    bool compact() const { return compact_; }

    // Width the content wants at most (all sections in one row) and the height it needs at width w.
    int preferredWidth() const
    {
        int best = 0;
        for (auto& l : layers_)
        {
            int w = m_.gap;
            for (auto* s : l.sections)
            {
                w += sectionWidth(*s) + m_.gap;
            }
            best = juce::jmax(best, w + (l.title.isEmpty() ? 0 : 2 * m_.pad));
        }
        return best + m_.gap;
    }
    int heightForWidth(int w) const { return layoutRows(w, false) + m_.gap; }

    void setPalette(const Palette& p)
    {
        palette_ = p;
        content_.palette = p;
        repaint();
        content_.repaint();
    }

    // G40: where the module order is kept; applies the saved one
    void setLayoutStore(layout::Store store)
    {
        store_ = std::move(store);
        if (store_.valid())
        {
            applyLayout(store_.load());
        }
    }

    // G40: a layer's key in the order text: its title; untitled layers "#<index>" (no synth has a layer titled so)
    std::string layerKey(size_t li) const
    {
        const auto t = layers_[li].title.toStdString();
        return t.empty() ? "#" + std::to_string(li) : t;
    }

    // G40: the current order as text ("" = the default order)
    std::string layoutText() const
    {
        layout::Order o;
        for (size_t li = 0; li < layers_.size(); ++li)
        {
            if (layers_[li].sections != defaults_[li])
            {
                std::vector<std::string> titles;
                for (auto* sec : layers_[li].sections)
                {
                    titles.push_back(sec->title.toStdString());
                }
                o.push_back({layerKey(li), titles});
            }
        }
        return layout::orderToText(o);
    }

    // P4.7 S-V20: a click in the Schematic view opens a module here: scroll to it, outline it for 2 s.
    // layer: the layer box title ("" = the global modules). False if there is no such module.
    bool showSection(const juce::String& layer, const juce::String& title)
    {
        for (auto& l : layers_)
        {
            if (l.title != layer)
            {
                continue;
            }
            for (auto* sec : l.sections)
            {
                if (sec->title == title)
                {
                    resized();
                    viewport_.setViewPosition(0, juce::jmax(0, sec->bounds.getY() - m_.gap));
                    content_.highlight = sec;
                    content_.repaint();
                    juce::Component::SafePointer<juce::Component> c(&content_);
                    juce::Timer::callAfterDelay(2000, [c, sec] {
                        if (auto* cc = dynamic_cast<Content*>(c.getComponent()); cc != nullptr && cc->highlight == sec)
                        {
                            cc->highlight = nullptr;
                            cc->repaint();
                        }
                    });
                    return true;
                }
            }
        }
        return false;
    }

    void resized() override
    {
        viewport_.setBounds(getLocalBounds());
        const int w =
            juce::jmax(m_.colW + 2 * m_.pad + 2 * m_.gap, viewport_.getWidth() - viewport_.getScrollBarThickness());
        const int h = layoutRows(w, true);
        content_.setSize(w, h + m_.gap);
        reportLayout();
    }

    void paint(juce::Graphics& g) override { g.fillAll(palette_.bg); }

    // Selftest (T-V41): set each control to both ends through the control itself, read the host
    // parameter back, restore; G30: each control wants keyboard focus, Up moves a fader. Returns the number of
    // controls that failed.
    int selftest(juce::String& log)
    {
        int bad = 0;
        for (auto& c : controls_)
        {
            if (!c->radio.empty())
            {
                bad += radioSelftest(*c, log);
                continue;
            }
            auto* prm = c->param;
            const float before = prm->getValue();
            bool ok = true;
            for (float target : {0.0f, 1.0f})
            {
                if (c->slider)
                {
                    c->slider->setValue(c->slider->proportionOfLengthToValue(target), juce::sendNotificationSync);
                }
                else if (c->toggle)
                {
                    c->toggle->setToggleState(target > 0.5f, juce::sendNotificationSync);
                }
                else if (c->choice)
                {
                    c->choice->setSelectedItemIndex(target > 0.5f ? c->choice->getNumItems() - 1 : 0,
                                                    juce::sendNotificationSync);
                }
                if (std::abs(prm->getValue() - target) > 0.02f)
                {
                    ok = false;
                }
            }
            // G30: every control takes keyboard focus; Up on a fader at its bottom raises the parameter
            if (!c->widget()->getWantsKeyboardFocus())
            {
                ok = false;
                log << "NOFOCUS " << prm->getName(64) << "\n";
            }
            if (c->slider)
            {
                c->slider->setValue(c->slider->getMinimum(), juce::sendNotificationSync);
                const float low = prm->getValue();
                if (!c->slider->keyPressed(juce::KeyPress(juce::KeyPress::upKey)) || !(prm->getValue() > low))
                {
                    ok = false;
                    log << "NOKEY " << prm->getName(64) << "\n";
                }
            }
            prm->beginChangeGesture();
            prm->setValueNotifyingHost(before);
            prm->endChangeGesture();
            if (!ok)
            {
                bad++;
                log << "BROKEN " << prm->getName(64) << "\n";
            }
        }
        return bad;
    }

private:
    struct Control
    {
        juce::RangedAudioParameter* param = nullptr;
        juce::String label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<OnOffButton> toggle;
        std::unique_ptr<juce::ComboBox> choice;
        std::unique_ptr<NameLabel> name;
        std::unique_ptr<juce::SliderParameterAttachment> sa;
        std::unique_ptr<juce::ButtonParameterAttachment> ba;
        std::unique_ptr<juce::ComboBoxParameterAttachment> ca;
        std::vector<juce::RangedAudioParameter*> radio;             // BjRadio.h: the group's members, else empty
        std::vector<std::unique_ptr<juce::ParameterAttachment>> ra; // one per member, after choice (destroyed first)
        void showRadio()                                            // the first member that is on, or none
        {
            int on = -1;
            for (size_t i = 0; i < radio.size() && on < 0; ++i)
            {
                on = radio[i]->getValue() > 0.5f ? (int) i : -1;
            }
            choice->setSelectedItemIndex(on, juce::dontSendNotification);
        }
        void pickRadio(int sel) // the others off first, then the chosen one on
        {
            if (sel < 0 || sel >= (int) radio.size())
            {
                return;
            }
            for (size_t i = 0; i < radio.size(); ++i)
            {
                if ((int) i != sel && radio[i]->getValue() > 0.5f)
                {
                    ra[i]->setValueAsCompleteGesture(0.0f);
                }
            }
            ra[(size_t) sel]->setValueAsCompleteGesture(1.0f);
        }
        juce::Component* widget() const
        {
            return slider   ? (juce::Component*) slider.get()
                   : toggle ? (juce::Component*) toggle.get()
                            : (juce::Component*) choice.get();
        }
        int height(const Metrics& m) const { return slider ? m.faderH : toggle ? m.toggleH : m.choiceH; }
    };
    struct Section // a module
    {
        juce::String title;
        modules::Unit unit = modules::Unit::Other;
        std::vector<Control*> controls;
        juce::Rectangle<int> bounds; // set by layoutRows
    };
    struct LayerBox
    {
        juce::String title; // empty: the global modules, no box
        std::vector<Section*> sections;
        juce::Rectangle<int> bounds;
    };

    static juce::Colour unitTint(modules::Unit u, const Palette& pal)
    {
        const int i = (int) u - 1; // Unit order: Other, Vco, Noise, Vcf, Vca, Env, Lfo, Mix, Effect
        return i < 0 || i >= 8 ? pal.bg : pal.tint(Palette::unitDesign()[(size_t) i]);
    }

    struct Content : public juce::Component
    {
        Palette palette{4.5};
        const Metrics* m = nullptr;
        const std::vector<std::unique_ptr<Section>>* sections = nullptr;
        const std::vector<LayerBox>* layers = nullptr;
        const Section* highlight = nullptr; // opened from the Schematic view
        SimpleView* owner = nullptr;
        juce::Rectangle<int> marker; // G40: where a dragged module goes
        const Section* dragged = nullptr;
        void mouseMove(const juce::MouseEvent& e) override
        {
            setMouseCursor(owner != nullptr && owner->titleAt(e.getPosition()) != nullptr
                               ? juce::MouseCursor::DraggingHandCursor
                               : juce::MouseCursor::NormalCursor);
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            if (owner != nullptr)
            {
                owner->dragDown(e);
            }
        }
        void mouseDrag(const juce::MouseEvent& e) override
        {
            if (owner != nullptr)
            {
                owner->dragMove(e);
            }
        }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if (owner != nullptr)
            {
                owner->dragUp(e);
            }
        }
        bool keyPressed(const juce::KeyPress& k) override
        {
            return owner != nullptr && k.getKeyCode() == juce::KeyPress::escapeKey && owner->dragCancel();
        }
        void paintOverChildren(juce::Graphics& g) override
        {
            if (dragged != nullptr)
            {
                g.setColour(palette.text);
                g.drawRect(dragged->bounds, 2);
            }
            if (!marker.isEmpty())
            {
                g.setColour(palette.text);
                g.fillRect(marker);
            }
        }
        void paint(juce::Graphics& g) override
        {
            g.fillAll(palette.gap());
            if (sections == nullptr || layers == nullptr || m == nullptr)
            {
                return;
            }
            for (auto& l : *layers)
            {
                if (l.title.isEmpty())
                {
                    continue;
                }
                g.setColour(palette.text);
                g.drawRect(l.bounds, 2);
                g.setFont(juce::Font(m->layerFont, juce::Font::bold));
                g.drawText(l.title, l.bounds.withHeight(m->layerTitleH).reduced(m->pad + 2, 0),
                           juce::Justification::centredLeft, true);
            }
            for (auto& s : *sections)
            {
                g.setColour(palette.bg);
                g.fillRect(s->bounds);
                auto bar = s->bounds.withHeight(m->titleH);
                g.setColour(unitTint(s->unit, palette));
                g.fillRect(bar);
                g.setColour(palette.accent);
                g.drawRect(s->bounds, 1);
                g.setColour(palette.text);
                g.setFont(juce::Font(m->titleFont, juce::Font::bold));
                g.drawText(s->title, bar.reduced(m->pad, 0), juce::Justification::centredLeft, true);
                g.drawHorizontalLine(s->bounds.getY() + m->titleH, (float) s->bounds.getX(),
                                     (float) s->bounds.getRight());
                if (s.get() == highlight)
                {
                    g.setColour(palette.text);
                    g.drawRect(s->bounds.expanded(2), 3);
                }
            }
        }
    };

    static juce::String rangeText(juce::RangedAudioParameter* p)
    {
        return "Range: " + p->getText(0.0f, 32) + " .. " + p->getText(1.0f, 32) +
               "\nDefault: " + p->getText(p->getDefaultValue(), 32) + "\nDouble-click: default";
    }

    void build(juce::AudioProcessor& proc)
    {
        std::vector<juce::RangedAudioParameter*> all;
        std::vector<std::string> allNames;
        for (auto* ap : proc.getParameters())
        {
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(ap))
            {
                all.push_back(rp);
                allNames.push_back(rp->getName(64).toStdString());
            }
        }
        // BjRadio.h: groups whose members all exist; member -> group
        std::vector<RadioGroup> radios;
        std::vector<std::vector<juce::RangedAudioParameter*>> radioParams;
        std::map<juce::RangedAudioParameter*, size_t> radioOf;
        if (auto* rg = dynamic_cast<const RadioGroups*>(&proc))
        {
            for (auto& grp : rg->radioGroups())
            {
                std::vector<juce::RangedAudioParameter*> ps;
                for (auto& id : grp.paramIds)
                {
                    for (auto* rp : all)
                    {
                        if (rp->paramID == id)
                        {
                            ps.push_back(rp);
                        }
                    }
                }
                if (ps.size() == (size_t) grp.paramIds.size() && ps.size() == (size_t) grp.items.size() && !ps.empty())
                {
                    for (auto* rp : ps)
                    {
                        radioOf[rp] = radios.size();
                    }
                    radios.push_back(grp);
                    radioParams.push_back(ps);
                }
            }
        }
        std::vector<bool> radioPlaced(radios.size(), false);
        if (auto* sp = dynamic_cast<const SwitchParams*>(&proc))
        {
            switches_ = sp->switchParams();
            report_.switchList = switches_.size();
        }
        const auto grouping = modules::group(allNames, (size_t) kMaxSectionControls);
        report_.hidden = (int) grouping.hidden.size();
        report_.largest = (int) grouping.largest;
        // named layers first, the global modules after them
        std::vector<const modules::Layer*> order;
        for (auto& l : grouping.layers)
        {
            if (!l.title.empty())
            {
                order.push_back(&l);
            }
        }
        for (auto& l : grouping.layers)
        {
            if (l.title.empty())
            {
                order.push_back(&l);
            }
        }
        report_.layers =
            (int) order.size() - (grouping.layers.empty() || !grouping.layers.front().title.empty() ? 0 : 1);
        for (auto* lp : order)
        {
            layers_.push_back({juce::String(lp->title), {}, {}});
            for (auto& m : lp->modules)
            {
                sections_.push_back(std::make_unique<Section>());
                auto* sec = sections_.back().get();
                sec->title = juce::String(m.title);
                sec->unit = m.unit;
                layers_.back().sections.push_back(sec);
                for (size_t mi = 0; mi < m.params.size(); ++mi)
                {
                    auto* rp = all[m.params[mi]];
                    const auto r = radioOf.find(rp);
                    if (r == radioOf.end())
                    {
                        addControl(*sec, rp, juce::String(m.labels[mi]));
                    }
                    else if (!radioPlaced[r->second])
                    {
                        radioPlaced[r->second] = true; // one dropdown where the first member is
                        addRadio(*sec, radios[r->second], radioParams[r->second]);
                    }
                }
            }
        }
        report_.params = (int) controls_.size();
        report_.sections = (int) sections_.size();
        content_.sections = &sections_;
        content_.layers = &layers_;
        for (auto& l : layers_)
        {
            defaults_.push_back(l.sections);
        }
    }

    void addControl(Section& sec, juce::RangedAudioParameter* rp, const juce::String& label)
    {
        {
            const auto full = rp->getName(64);
            auto c = std::make_unique<Control>();
            c->param = rp;
            c->label = label;
            const auto tip = full + "\n" + rangeText(rp);
            if (dynamic_cast<juce::AudioParameterBool*>(rp) != nullptr || isOnOff(rp) || isPanelSwitch(rp))
            {
                c->toggle = std::make_unique<OnOffButton>();
                c->toggle->setTooltip(tip);
                c->ba = std::make_unique<juce::ButtonParameterAttachment>(*rp, *c->toggle);
                report_.toggles++;
                report_.onoff += dynamic_cast<juce::AudioParameterBool*>(rp) == nullptr ? 1 : 0;
                report_.switchOnOff += dynamic_cast<juce::AudioParameterBool*>(rp) == nullptr && !isOnOff(rp) ? 1 : 0;
            }
            else if (auto* ch = dynamic_cast<juce::AudioParameterChoice*>(rp))
            {
                c->choice = std::make_unique<juce::ComboBox>(c->label);
                c->choice->addItemList(ch->choices, 1);
                c->choice->setTooltip(tip);
                c->ca = std::make_unique<juce::ComboBoxParameterAttachment>(*ch, *c->choice);
                report_.choices++;
            }
            else
            {
                c->slider = std::make_unique<juce::Slider>(juce::Slider::LinearVertical, juce::Slider::TextBoxBelow);
                c->slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, m_.colW - 4, m_.valueH);
                c->slider->setTooltip(tip);
                c->slider->setWantsKeyboardFocus(true); // G30: Tab reaches it, arrow keys move it (JUCE default: off)
                c->sa = std::make_unique<juce::SliderParameterAttachment>(*rp, *c->slider);
                c->slider->setDoubleClickReturnValue(true, rp->convertFrom0to1(rp->getDefaultValue()));
                // A parameter without its own text function prints 7 decimals: show 3 significant digits
                c->slider->textFromValueFunction = [rp](double v) {
                    auto t = rp->getText(rp->convertTo0to1((float) v), 0);
                    if (t.containsOnly("0123456789.-") && t.containsChar('.'))
                    {
                        const double d = t.getDoubleValue();
                        const double a = std::abs(d);
                        t = juce::String(d, a >= 100.0 ? 0 : a >= 10.0 ? 1 : a >= 1.0 ? 2 : 3);
                    }
                    return t;
                };
                c->slider->updateText();
                report_.faders++;
            }
            finishControl(sec, std::move(c), full, tip);
        }
    }

    // BjRadio.h: each item turns its member on and the others off; then the members as they were. 1 = failed.
    static int radioSelftest(Control& c, juce::String& log)
    {
        std::vector<float> before;
        for (auto* rp : c.radio)
        {
            before.push_back(rp->getValue());
        }
        bool ok = c.choice->getWantsKeyboardFocus();
        for (int sel = 0; sel < (int) c.radio.size(); ++sel)
        {
            c.choice->setSelectedItemIndex(sel, juce::sendNotificationSync);
            for (size_t i = 0; i < c.radio.size(); ++i)
            {
                ok = ok && std::abs(c.radio[i]->getValue() - ((int) i == sel ? 1.0f : 0.0f)) < 0.02f;
            }
        }
        for (size_t i = 0; i < c.radio.size(); ++i)
        {
            c.radio[i]->beginChangeGesture();
            c.radio[i]->setValueNotifyingHost(before[i]);
            c.radio[i]->endChangeGesture();
        }
        c.showRadio();
        if (!ok)
        {
            log << "BROKEN radio " << c.label << "\n";
        }
        return ok ? 0 : 1;
    }

    void addRadio(Section& sec, const RadioGroup& grp, const std::vector<juce::RangedAudioParameter*>& ps)
    {
        auto c = std::make_unique<Control>();
        c->param = ps.front();
        c->label = grp.label;
        c->radio = ps;
        c->choice = std::make_unique<juce::ComboBox>(c->label);
        c->choice->addItemList(grp.items, 1);
        const auto tip = grp.label + "\n" + grp.items.joinIntoString(" | ");
        c->choice->setTooltip(tip);
        auto* raw = c.get();
        for (auto* rp : ps)
        {
            c->ra.push_back(std::make_unique<juce::ParameterAttachment>(*rp, [raw](float) { raw->showRadio(); }));
        }
        c->choice->onChange = [raw] { raw->pickRadio(raw->choice->getSelectedItemIndex()); };
        c->showRadio();
        report_.choices++;
        finishControl(sec, std::move(c), grp.label, tip);
    }

    void finishControl(Section& sec, std::unique_ptr<Control> c, const juce::String& full, const juce::String& tip)
    {
        {
            c->name = std::make_unique<NameLabel>(c->label);
            c->name->setTooltip(tip);
            content_.addAndMakeVisible(*c->name);
            {
                // same width as placeSection: name label cell.reduced(1, 0)
                const auto fit = fitName(c->label, (float) (m_.colW - 2));
                report_.twoLine += fit.lines() == 2 ? 1 : 0;
                report_.smaller += fit.size < 12.0f ? 1 : 0;
                if (fit.cut)
                {
                    report_.cut++;
                    report_.cutNames.add(c->label);
                }
            }
            c->widget()->setTitle(full); // accessibility
            content_.addAndMakeVisible(*c->widget());
            sec.controls.push_back(c.get());
            controls_.push_back(std::move(c));
        }
    }

    // S-V21: a parameter with only the values 0 and 1 (int 0..1, or a float stepped by 1 over 0..1)
    static bool isOnOff(const juce::RangedAudioParameter* rp)
    {
        if (dynamic_cast<const juce::AudioParameterChoice*>(rp) != nullptr)
        {
            return false;
        }
        const auto& r = rp->getNormalisableRange();
        return std::abs(r.start) < 1e-6f && std::abs(r.end - 1.0f) < 1e-6f && r.interval >= 1.0f;
    }

    // BjRadio.h SwitchParams: a 0..1 parameter the synth lists as a two-state panel button
    bool isPanelSwitch(const juce::RangedAudioParameter* rp) const
    {
        if (dynamic_cast<const juce::AudioParameterChoice*>(rp) != nullptr || !switches_.contains(rp->paramID))
        {
            return false;
        }
        const auto& r = rp->getNormalisableRange();
        return std::abs(r.start) < 1e-6f && std::abs(r.end - 1.0f) < 1e-6f;
    }

    static int sectionCols(const Section& s) { return juce::jmin(kMaxColsPerSection, (int) s.controls.size()); }
    int sectionWidth(const Section& s) const { return sectionCols(s) * m_.colW + 2 * m_.pad; }
    int cellH(const Control& c) const { return m_.nameH + c.height(m_); } // name label above the widget
    int sectionHeight(const Section& s) const
    {
        const int cols = juce::jmax(1, sectionCols(s));
        int h = m_.titleH + m_.pad, rowH = 0;
        for (size_t i = 0; i < s.controls.size(); ++i)
        {
            rowH = juce::jmax(rowH, cellH(*s.controls[i]));
            if ((int) (i % (size_t) cols) == cols - 1 || i + 1 == s.controls.size())
            {
                h += rowH + m_.pad;
                rowH = 0;
            }
        }
        return h;
    }

    // Places modules left to right, wrapping at width w (from x0); returns the bottom.
    int flow(const std::vector<Section*>& secs, int x0, int y0, int w, bool place) const
    {
        int x = x0, y = y0, rowH = 0;
        for (auto* sp : secs)
        {
            auto& s = *sp;
            const int sw = sectionWidth(s), sh = sectionHeight(s);
            if (x > x0 && x + sw > x0 + w)
            {
                x = x0;
                y += rowH + m_.gap;
                rowH = 0;
            }
            if (place)
            {
                placeSection(s, {x, y, sw, sh});
            }
            x += sw + m_.gap;
            rowH = juce::jmax(rowH, sh);
        }
        return y + rowH;
    }

    // Layers as full-width boxes, one under the other, their modules flowing inside; the global modules after
    // them without a box. Returns the total height.
    int layoutRows(int w, bool place) const
    {
        const int gap = m_.gap, pad = m_.pad;
        int y = gap;
        for (auto& l : layers_)
        {
            if (l.sections.empty())
            {
                continue;
            }
            if (l.title.isEmpty())
            {
                y = flow(l.sections, gap, y, w - 2 * gap, place) + gap;
                continue;
            }
            const int inner = juce::jmax(m_.colW + 2 * pad, w - 2 * gap - 2 * pad);
            const int bottom = flow(l.sections, gap + pad, y + m_.layerTitleH, inner, place) + pad;
            if (place)
            {
                l.bounds = {gap, y, w - 2 * gap, bottom - y};
            }
            y = bottom + gap;
        }
        return y - gap;
    }

    void placeSection(Section& s, juce::Rectangle<int> r) const
    {
        s.bounds = r;
        const int cols = juce::jmax(1, sectionCols(s));
        int y = r.getY() + m_.titleH + m_.pad, rowH = 0;
        for (size_t i = 0; i < s.controls.size(); ++i)
        {
            auto& c = *s.controls[i];
            const int col = (int) (i % (size_t) cols);
            juce::Rectangle<int> cell(r.getX() + m_.pad + col * m_.colW, y, m_.colW, cellH(c));
            if (c.name)
            {
                c.name->setBounds(cell.removeFromTop(m_.nameH).reduced(1, 0));
            }
            c.widget()->setBounds(c.choice   ? cell.reduced(2, m_.choiceInset)
                                  : c.toggle ? cell.reduced(juce::jmax(2, (m_.colW - 48) / 2), 0)
                                             : cell.reduced(2, 0));
            rowH = juce::jmax(rowH, cellH(c));
            if (col == cols - 1 || i + 1 == s.controls.size())
            {
                y += rowH + m_.pad;
                rowH = 0;
            }
        }
    }

    // ---- G40: moving modules ----

    // the module whose title bar holds p (content coordinates), with its layer index
    Section* titleAt(juce::Point<int> p, size_t* layerOut = nullptr) const
    {
        for (size_t li = 0; li < layers_.size(); ++li)
        {
            for (auto* sec : layers_[li].sections)
            {
                if (sec->bounds.withHeight(m_.titleH).contains(p))
                {
                    if (layerOut != nullptr)
                    {
                        *layerOut = li;
                    }
                    return sec;
                }
            }
        }
        return nullptr;
    }

    // insert index in the dragged module's layer for p, or -1 (not over that layer's modules)
    int dropIndex(juce::Point<int> p, juce::Rectangle<int>* bar) const
    {
        auto& secs = layers_[dragLayer_].sections;
        for (size_t i = 0; i < secs.size(); ++i)
        {
            const auto r = secs[i]->bounds.expanded(m_.gap / 2 + 1, m_.gap / 2 + 1);
            if (r.contains(p))
            {
                const bool after = p.x > secs[i]->bounds.getCentreX();
                if (bar != nullptr)
                {
                    const int x = after ? secs[i]->bounds.getRight() + m_.gap / 2 : secs[i]->bounds.getX() - m_.gap / 2;
                    *bar = {x - 2, secs[i]->bounds.getY(), 4, secs[i]->bounds.getHeight()};
                }
                return (int) i + (after ? 1 : 0);
            }
        }
        // below the last row of the layer: last place
        if (!secs.empty())
        {
            int bottom = 0;
            for (auto* sec : secs)
            {
                bottom = juce::jmax(bottom, sec->bounds.getBottom());
            }
            const auto& lb = layers_[dragLayer_].bounds;
            const bool inLayer = layers_[dragLayer_].title.isEmpty() ? p.y > bottom && p.y < bottom + 4 * m_.titleH
                                                                     : lb.contains(p) && p.y > bottom;
            if (inLayer)
            {
                const auto& last = secs.back()->bounds;
                if (bar != nullptr)
                {
                    *bar = {last.getRight() + m_.gap / 2 - 2, last.getY(), 4, last.getHeight()};
                }
                return (int) secs.size();
            }
        }
        return -1;
    }

    void dragDown(const juce::MouseEvent& e)
    {
        dragSec_ = nullptr;
        if (e.mods.isPopupMenu())
        {
            size_t li = 0;
            auto* sec = titleAt(e.getPosition(), &li);
            showLayoutMenu(sec, li);
            return;
        }
        dragSec_ = titleAt(e.getPosition(), &dragLayer_);
        dragging_ = false;
    }

    void dragMove(const juce::MouseEvent& e)
    {
        if (dragSec_ == nullptr)
        {
            return;
        }
        if (!dragging_)
        {
            if (e.getDistanceFromDragStart() < 4)
            {
                return;
            }
            dragging_ = true;
            content_.dragged = dragSec_;
            content_.setWantsKeyboardFocus(true);
            content_.grabKeyboardFocus();
        }
        const auto ev = e.getEventRelativeTo(&viewport_);
        viewport_.autoScroll(ev.x, ev.y, 30, 12);
        juce::Rectangle<int> bar;
        const int at = dropIndex(e.getPosition(), &bar);
        const auto& secs = layers_[dragLayer_].sections;
        const size_t from = (size_t) (std::find(secs.begin(), secs.end(), dragSec_) - secs.begin());
        content_.marker = at < 0 || (size_t) at == from || (size_t) at == from + 1 ? juce::Rectangle<int>() : bar;
        content_.repaint();
    }

    void dragUp(const juce::MouseEvent& e)
    {
        if (dragSec_ != nullptr && dragging_)
        {
            const int at = dropIndex(e.getPosition(), nullptr);
            auto& secs = layers_[dragLayer_].sections;
            const size_t from = (size_t) (std::find(secs.begin(), secs.end(), dragSec_) - secs.begin());
            endDrag();
            if (at >= 0 && layout::moveTo(secs, from, (size_t) at))
            {
                layoutChanged();
            }
            return;
        }
        endDrag();
    }

    bool dragCancel()
    {
        if (!dragging_)
        {
            return false;
        }
        endDrag();
        return true;
    }

    void endDrag()
    {
        dragSec_ = nullptr;
        dragging_ = false;
        content_.dragged = nullptr;
        content_.marker = {};
        content_.setWantsKeyboardFocus(false);
        content_.repaint();
    }

    void layoutChanged()
    {
        if (store_.valid())
        {
            store_.save(layoutText());
        }
        resized();
        content_.repaint();
    }

    // a saved order (text) over the default one
    void applyLayout(const std::string& text)
    {
        const auto order = layout::orderFromText(text);
        for (size_t li = 0; li < layers_.size(); ++li)
        {
            layers_[li].sections = defaults_[li];
            for (auto& [layer, titles] : order)
            {
                if (layer != layerKey(li))
                {
                    continue;
                }
                std::vector<std::string> names;
                for (auto* sec : defaults_[li])
                {
                    names.push_back(sec->title.toStdString());
                }
                std::vector<Section*> secs;
                for (auto i : layout::applyOrder(names, titles))
                {
                    secs.push_back(defaults_[li][i]);
                }
                layers_[li].sections = secs;
            }
        }
        resized();
        content_.repaint();
    }

    void showLayoutMenu(Section* sec, size_t li)
    {
        juce::PopupMenu m;
        const auto& secs = layers_[li].sections;
        const size_t at = sec == nullptr ? 0 : (size_t) (std::find(secs.begin(), secs.end(), sec) - secs.begin());
        if (sec != nullptr)
        {
            m.addSectionHeader(sec->title);
            m.addItem(1, "Move first", at > 0);
            m.addItem(2, "Move left", at > 0);
            m.addItem(3, "Move right", at + 1 < secs.size());
            m.addItem(4, "Move last", at + 1 < secs.size());
            m.addSeparator();
        }
        const bool own = store_.valid() && !store_.myDefault().empty();
        m.addItem(10, own ? "Reset layout (my default)" : "Reset layout", store_.valid());
        if (own)
        {
            m.addItem(11, "Factory layout");
        }
        m.addItem(12, "Save layout as my default", store_.valid());
        m.addItem(13, "Forget my default", own);
        juce::Component::SafePointer<SimpleView> self(this);
        m.showMenuAsync(juce::PopupMenu::Options(), [self, sec, li, at](int r) {
            if (self == nullptr || r == 0)
            {
                return;
            }
            auto& v = self->layers_[li].sections;
            if (r >= 1 && r <= 4 && sec != nullptr && at < v.size() && v[at] == sec)
            {
                const size_t to = r == 1 ? 0 : r == 2 ? at - 1 : r == 3 ? at + 2 : v.size();
                if (layout::moveTo(v, at, to))
                {
                    self->layoutChanged();
                }
                return;
            }
            auto& st = self->store_;
            if (r == 10)
            {
                self->applyLayout(st.myDefault());
                st.save(self->layoutText());
            }
            else if (r == 11)
            {
                self->applyLayout({});
                st.save(self->layoutText());
            }
            else if (r == 12)
            {
                st.saveMyDefault(self->layoutText());
            }
            else if (r == 13)
            {
                st.saveMyDefault({});
            }
            self->reportLayout();
        });
    }

    // T-V60: with BRISBANE_SIMPLE_REPORT=1, once laid out on screen: the order and the screen centres of the title
    // bars, per layer index and module index ("BRISBANE_LAYOUT simple order=<text> at= 0.0=x,y 0.1=x,y ...")
    void reportLayout()
    {
        if (juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_REPORT", {}) != "1")
        {
            return;
        }
        juce::Component::SafePointer<SimpleView> self(this);
        const int gen = ++reportGen_;
        juce::Timer::callAfterDelay(300, [self, gen] {
            if (self == nullptr || gen != self->reportGen_ || !self->isShowing())
            {
                return;
            }
            juce::String at;
            for (size_t li = 0; li < self->layers_.size(); ++li)
            {
                const auto& secs = self->layers_[li].sections;
                for (size_t i = 0; i < secs.size(); ++i)
                {
                    const auto c = self->content_.localPointToGlobal(
                        secs[i]->bounds.withHeight(self->m_.titleH).reduced(self->m_.pad, 0).withWidth(12).getCentre());
                    const bool visible =
                        self->viewport_.getViewArea().contains(secs[i]->bounds.withHeight(self->m_.titleH).getCentre());
                    if (visible)
                    {
                        at << " " << (int) li << "." << (int) i << "=" << c.x << "," << c.y;
                    }
                }
            }
            std::fprintf(stderr, "BRISBANE_LAYOUT simple order=%s at=%s\n", self->layoutText().c_str(), at.toRawUTF8());
        });
    }

    layout::Store store_;
    std::vector<std::vector<Section*>> defaults_; // per layer, the default order
    Section* dragSec_ = nullptr;
    size_t dragLayer_ = 0;
    bool dragging_ = false;
    int reportGen_ = 0;

    Metrics m_;
    bool compact_ = false;
    Palette palette_{4.5};
    juce::Viewport viewport_;
    Content content_;
    std::vector<std::unique_ptr<Control>> controls_;
    juce::StringArray switches_; // BjRadio.h SwitchParams
    std::vector<std::unique_ptr<Section>> sections_;
    mutable std::vector<LayerBox> layers_; // bounds set by layoutRows
    Report report_;
};

} // namespace bj
