// BjSimpleView.h — Brisbane P4.7 (Spec S-V19): the Simple view, one editor for every synth.
// Built at run time from the processor's host parameters, no per-synth code:
//   float / int parameter -> vertical fader with a value box (host text, typed values accepted)
//   bool parameter        -> toggle button
//   choice parameter      -> choice box
// Double-click on a fader returns it to the default; the hover text gives name, range and default.
// Sections: parameters whose names share a first word ("Osc1 Mix", "Osc1 Wave", "Reverb-Mix") form a section with that
// title, the rest go to "General"; sections keep the parameters' order, wrap into rows and the view scrolls.
// Drawn with the bj::Palette of BjContrast.h (white, black, one grey), so it is sharp at every size.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <map>
#include <utility>
#include <memory>
#include <vector>

#include "BjContrast.h"

namespace bj
{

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
        return t;
    const juce::String dots = juce::String::fromUTF8("\xe2\x80\xa6");
    auto r = t;
    while (r.isNotEmpty() && f.getStringWidthFloat(r.trimEnd() + dots) > w)
        r = r.dropLastCharacters(1);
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
            r.push_back({t.substring(0, i).trimEnd(), t.substring(i + 1).trimStart()});
        else if ((ch == '-' || ch == '/') && t[i - 1] != ' ' && t[i + 1] != ' ')
            r.push_back({t.substring(0, i + 1), t.substring(i + 1)});
        else if (juce::CharacterFunctions::isLowerCase(t[i - 1]) && juce::CharacterFunctions::isUpperCase(ch))
            r.push_back({t.substring(0, i), t.substring(i)}); // camelCase: "PulseWidth|Mod"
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
    };
    for (auto& f : forms)
        t = t.replace(f[0], f[1]);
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
            return {text, {}, size, false};
        if (maxLines < 2)
            continue;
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
            return fit;
    }
    // does not fit at 10 pt: try the short forms, else the first line takes the longest start that fits and
    // the rest is cut
    if (allowShort)
    {
        const auto shorter = shortName(text);
        if (shorter != text)
            if (auto sf = fitName(shorter, w, maxLines, false); !sf.cut)
                return sf;
    }
    const juce::Font f(10.0f);
    NameFit fit{{}, {}, 10.0f, true};
    if (maxLines < 2)
    {
        fit.line1 = ellipsize(f, text, w);
        return fit;
    }
    for (auto& [a, b] : splits) // in order: later splits give longer first lines
        if (f.getStringWidthFloat(a) <= w)
        {
            fit.line1 = a;
            fit.line2 = ellipsize(f, b, w);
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
        block = block.withY(r.getY() + (r.getHeight() - block.getHeight()) / 2);
    g.setFont(f);
    g.drawText(fit.line1, block.removeFromTop(lh), juce::Justification::centred, false);
    if (fit.lines() == 2)
        g.drawText(fit.line2, block, juce::Justification::centred, false);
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

// Look of the header and the Simple view: ContrastLookAndFeel colours, plus LMW-like faders (outlined track,
// filled part in the accent grey, a black cap) and toggles with the box on top and a wrapped name below.
class SimpleLookAndFeel : public ContrastLookAndFeel
{
public:
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                          juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearVertical)
            return ContrastLookAndFeel::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s);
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
            g.fillRect(box.reduced(4.0f));
        drawName(g, b.getButtonText(), r.reduced(1, 0), juce::Justification::top);
    }
};

class SimpleView : public juce::Component
{
public:
    // Sizes (px at scale 1)
    static constexpr int kColW = 68, kFaderH = 150, kToggleH = 52, kChoiceH = 52, kTitleH = 22, kPad = 6, kGap = 5;
    static constexpr int kMaxColsPerSection = 10;
    static constexpr int kNameH = 28; // two lines at 12 pt

    explicit SimpleView(juce::AudioProcessor& p)
    {
        viewport_.setViewedComponent(&content_, false);
        viewport_.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport_);
        build(p);
    }

    struct Report
    {
        int params = 0, faders = 0, toggles = 0, choices = 0, sections = 0;
        int twoLine = 0, smaller = 0, cut = 0; // names: on two lines, below 12 pt, cut with an ellipsis
        juce::StringArray cutNames;
    };
    Report report() const { return report_; }

    // Width the content wants at most (all sections in one row) and the height it needs at width w.
    int preferredWidth() const
    {
        int w = kGap;
        for (auto& s : sections_)
            w += sectionWidth(*s) + kGap;
        return w;
    }
    int heightForWidth(int w) const { return layoutRows(w, false) + kGap; }

    void setPalette(const Palette& p)
    {
        palette_ = p;
        content_.palette = p;
        repaint();
        content_.repaint();
    }

    void resized() override
    {
        viewport_.setBounds(getLocalBounds());
        const int w = juce::jmax(kColW + 2 * kPad + 2 * kGap, viewport_.getWidth() - viewport_.getScrollBarThickness());
        const int h = layoutRows(w, true);
        content_.setSize(w, h + kGap);
    }

    void paint(juce::Graphics& g) override { g.fillAll(palette_.bg); }

    // Selftest (T-V41): set each control to both ends through the control itself, read the host
    // parameter back, restore. Returns the number of controls whose parameter did not follow.
    int selftest(juce::String& log)
    {
        int bad = 0;
        for (auto& c : controls_)
        {
            auto* prm = c->param;
            const float before = prm->getValue();
            bool ok = true;
            for (float target : {0.0f, 1.0f})
            {
                if (c->slider)
                    c->slider->setValue(c->slider->proportionOfLengthToValue(target), juce::sendNotificationSync);
                else if (c->toggle)
                    c->toggle->setToggleState(target > 0.5f, juce::sendNotificationSync);
                else if (c->choice)
                    c->choice->setSelectedItemIndex(target > 0.5f ? c->choice->getNumItems() - 1 : 0,
                                                    juce::sendNotificationSync);
                if (std::abs(prm->getValue() - target) > 0.02f)
                    ok = false;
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
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::ComboBox> choice;
        std::unique_ptr<NameLabel> name;
        std::unique_ptr<juce::SliderParameterAttachment> sa;
        std::unique_ptr<juce::ButtonParameterAttachment> ba;
        std::unique_ptr<juce::ComboBoxParameterAttachment> ca;
        juce::Component* widget() const
        {
            return slider ? (juce::Component*) slider.get()
                          : toggle ? (juce::Component*) toggle.get() : (juce::Component*) choice.get();
        }
        int height() const { return slider ? kFaderH : toggle ? kToggleH : kChoiceH; }
    };
    struct Section
    {
        juce::String title;
        std::vector<Control*> controls;
        juce::Rectangle<int> bounds; // set by layoutRows
    };

    struct Content : public juce::Component
    {
        Palette palette{4.5};
        const std::vector<std::unique_ptr<Section>>* sections = nullptr;
        void paint(juce::Graphics& g) override
        {
            g.fillAll(palette.bg);
            if (sections == nullptr)
                return;
            for (auto& s : *sections)
            {
                g.setColour(palette.accent);
                g.drawRect(s->bounds, 1);
                g.setColour(palette.text);
                g.setFont(juce::Font(14.0f, juce::Font::bold));
                g.drawText(s->title, s->bounds.withHeight(kTitleH).reduced(kPad, 0), juce::Justification::centredLeft,
                           true);
                g.drawHorizontalLine(s->bounds.getY() + kTitleH, (float) s->bounds.getX(), (float) s->bounds.getRight());
            }
        }
    };

    // first word: up to the first space or '-' ("Osc1 Mix" -> "Osc1", "Reverb-Feedback" -> "Reverb")
    static int firstSep(const juce::String& n)
    {
        const int a = n.indexOfChar(' '), b = n.indexOfChar('-');
        return a < 0 ? b : b < 0 ? a : juce::jmin(a, b);
    }
    static juce::String firstWord(const juce::String& n)
    {
        const int i = firstSep(n);
        return i <= 0 ? n : n.substring(0, i);
    }
    static juce::String afterFirstWord(const juce::String& n)
    {
        const int i = firstSep(n);
        return i <= 0 ? n : n.substring(i + 1).trim();
    }

    static juce::String rangeText(juce::RangedAudioParameter* p)
    {
        return "Range: " + p->getText(0.0f, 32) + " .. " + p->getText(1.0f, 32) + "\nDefault: " +
               p->getText(p->getDefaultValue(), 32) + "\nDouble-click: default";
    }

    void build(juce::AudioProcessor& proc)
    {
        // section key: first word when two or more names share it
        std::map<juce::String, int> count;
        std::vector<juce::RangedAudioParameter*> params;
        for (auto* ap : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(ap))
            {
                params.push_back(rp);
                count[firstWord(rp->getName(64))]++;
            }
        std::map<juce::String, Section*> byKey;
        for (auto* rp : params)
        {
            const auto full = rp->getName(64);
            const auto w = firstWord(full);
            const bool grouped = count[w] >= 2 && w != full;
            const auto key = grouped ? w : juce::String("General");
            auto it = byKey.find(key);
            if (it == byKey.end())
            {
                sections_.push_back(std::make_unique<Section>());
                sections_.back()->title = key;
                it = byKey.emplace(key, sections_.back().get()).first;
            }
            auto c = std::make_unique<Control>();
            c->param = rp;
            c->label = grouped ? afterFirstWord(full) : full;
            const auto tip = full + "\n" + rangeText(rp);
            if (auto* b = dynamic_cast<juce::AudioParameterBool*>(rp))
            {
                c->toggle = std::make_unique<juce::ToggleButton>(c->label);
                c->toggle->setTooltip(tip);
                c->ba = std::make_unique<juce::ButtonParameterAttachment>(*b, *c->toggle);
                report_.toggles++;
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
                c->slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, kColW - 4, 20);
                c->slider->setTooltip(tip);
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
            if (!c->toggle)
            {
                c->name = std::make_unique<NameLabel>(c->label);
                c->name->setTooltip(tip);
                content_.addAndMakeVisible(*c->name);
            }
            {
                // same widths as placeSection: name label cell.reduced(1, 0); toggle text cell.reduced(2+1, 0)
                const auto fit = fitName(c->label, (float) (kColW - (c->toggle ? 6 : 2)));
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
            it->second->controls.push_back(c.get());
            controls_.push_back(std::move(c));
        }
        report_.params = (int) controls_.size();
        report_.sections = (int) sections_.size();
        content_.sections = &sections_;
    }

    static int sectionCols(const Section& s) { return juce::jmin(kMaxColsPerSection, (int) s.controls.size()); }
    static int sectionWidth(const Section& s) { return sectionCols(s) * kColW + 2 * kPad; }
    static int cellH(const Control& c) { return (c.toggle ? 0 : kNameH) + c.height(); } // + name label
    static int sectionHeight(const Section& s)
    {
        const int cols = juce::jmax(1, sectionCols(s));
        int h = kTitleH + kPad, rowH = 0;
        for (size_t i = 0; i < s.controls.size(); ++i)
        {
            rowH = juce::jmax(rowH, cellH(*s.controls[i]));
            if ((int) (i % (size_t) cols) == cols - 1 || i + 1 == s.controls.size())
            {
                h += rowH + kPad;
                rowH = 0;
            }
        }
        return h;
    }

    // Places sections left to right, wrapping at width w; returns the total height.
    int layoutRows(int w, bool place) const
    {
        int x = kGap, y = kGap, rowH = 0;
        for (auto& sp : sections_)
        {
            auto& s = *sp;
            const int sw = sectionWidth(s), sh = sectionHeight(s);
            if (x > kGap && x + sw > w)
            {
                x = kGap;
                y += rowH + kGap;
                rowH = 0;
            }
            if (place)
                placeSection(s, {x, y, sw, sh});
            x += sw + kGap;
            rowH = juce::jmax(rowH, sh);
        }
        return y + rowH;
    }

    void placeSection(Section& s, juce::Rectangle<int> r) const
    {
        s.bounds = r;
        const int cols = juce::jmax(1, sectionCols(s));
        int y = r.getY() + kTitleH + kPad, rowH = 0;
        for (size_t i = 0; i < s.controls.size(); ++i)
        {
            auto& c = *s.controls[i];
            const int col = (int) (i % (size_t) cols);
            juce::Rectangle<int> cell(r.getX() + kPad + col * kColW, y, kColW, cellH(c));
            if (c.name)
                c.name->setBounds(cell.removeFromTop(kNameH).reduced(1, 0));
            c.widget()->setBounds(c.choice ? cell.reduced(2, 12) : cell.reduced(2, 0));
            rowH = juce::jmax(rowH, cellH(c));
            if (col == cols - 1 || i + 1 == s.controls.size())
            {
                y += rowH + kPad;
                rowH = 0;
            }
        }
    }

    Palette palette_{4.5};
    juce::Viewport viewport_;
    Content content_;
    std::vector<std::unique_ptr<Control>> controls_;
    std::vector<std::unique_ptr<Section>> sections_;
    Report report_;
};

} // namespace bj
