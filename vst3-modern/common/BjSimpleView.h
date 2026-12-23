// BjSimpleView.h — Brisbane P4.7 (Spec S-V19): the Simple view, one editor for every synth.
// Built at run time from the processor's host parameters, no per-synth code:
//   float / int parameter -> vertical fader with a value box (host text, typed values accepted)
//   bool parameter        -> toggle button
//   choice parameter      -> choice box
// Double-click on a fader returns it to the default; the hover text gives name, range and default.
// Layers and modules (BjModules.h): parameters sort into layers ("Upper", "CH-I", "Layer A", "OP1"; boxes with a
// title over the full width) and inside them into modules by type, VCO / NOISE / MIX / VCF / VCA / ENV / LFO / FX,
// in signal-flow order, each with its title bar in the LMW unit tint (VCO red, NOISE orange, VCF yellow, VCA green,
// ENV blue, LFO purple, MIX grey, FX light yellow); other names group by their first word as before. Modules wrap
// into rows on a very light grey; the view scrolls. Placeholders (Spare, Dummy, Unused, Withdrawn, Picture, Pad)
// are left out (host and Classic view keep them).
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
#include "BjModules.h"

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
    static constexpr int kMaxSectionControls = 40;
    static constexpr int kNameH = 28; // two lines at 12 pt
    static constexpr int kLayerTitleH = 26;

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
        int hidden = 0, largest = 0, layers = 0; // placeholders left out; controls in the largest module; layers
        int twoLine = 0, smaller = 0, cut = 0; // names: on two lines, below 12 pt, cut with an ellipsis
        juce::StringArray cutNames;
    };
    Report report() const { return report_; }

    // Width the content wants at most (all sections in one row) and the height it needs at width w.
    int preferredWidth() const
    {
        int best = 0;
        for (auto& l : layers_)
        {
            int w = kGap;
            for (auto* s : l.sections)
                w += sectionWidth(*s) + kGap;
            best = juce::jmax(best, w + (l.title.isEmpty() ? 0 : 2 * kPad));
        }
        return best + kGap;
    }
    int heightForWidth(int w) const { return layoutRows(w, false) + kGap; }

    void setPalette(const Palette& p)
    {
        palette_ = p;
        content_.palette = p;
        repaint();
        content_.repaint();
    }

    // P4.7 S-V20: a click in the Schematic view opens a module here: scroll to it, outline it for 2 s.
    // layer: the layer box title ("" = the global modules). False if there is no such module.
    bool showSection(const juce::String& layer, const juce::String& title)
    {
        for (auto& l : layers_)
        {
            if (l.title != layer)
                continue;
            for (auto* sec : l.sections)
                if (sec->title == title)
                {
                    resized();
                    viewport_.setViewPosition(0, juce::jmax(0, sec->bounds.getY() - kGap));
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
        return false;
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
        const std::vector<std::unique_ptr<Section>>* sections = nullptr;
        const std::vector<LayerBox>* layers = nullptr;
        const Section* highlight = nullptr; // opened from the Schematic view
        void paint(juce::Graphics& g) override
        {
            g.fillAll(palette.gap());
            if (sections == nullptr || layers == nullptr)
                return;
            for (auto& l : *layers)
            {
                if (l.title.isEmpty())
                    continue;
                g.setColour(palette.text);
                g.drawRect(l.bounds, 2);
                g.setFont(juce::Font(16.0f, juce::Font::bold));
                g.drawText(l.title, l.bounds.withHeight(kLayerTitleH).reduced(kPad + 2, 0),
                           juce::Justification::centredLeft, true);
            }
            for (auto& s : *sections)
            {
                g.setColour(palette.bg);
                g.fillRect(s->bounds);
                auto bar = s->bounds.withHeight(kTitleH);
                g.setColour(unitTint(s->unit, palette));
                g.fillRect(bar);
                g.setColour(palette.accent);
                g.drawRect(s->bounds, 1);
                g.setColour(palette.text);
                g.setFont(juce::Font(14.0f, juce::Font::bold));
                g.drawText(s->title, bar.reduced(kPad, 0), juce::Justification::centredLeft, true);
                g.drawHorizontalLine(s->bounds.getY() + kTitleH, (float) s->bounds.getX(), (float) s->bounds.getRight());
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
        return "Range: " + p->getText(0.0f, 32) + " .. " + p->getText(1.0f, 32) + "\nDefault: " +
               p->getText(p->getDefaultValue(), 32) + "\nDouble-click: default";
    }

    void build(juce::AudioProcessor& proc)
    {
        std::vector<juce::RangedAudioParameter*> all;
        std::vector<std::string> allNames;
        for (auto* ap : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(ap))
            {
                all.push_back(rp);
                allNames.push_back(rp->getName(64).toStdString());
            }
        const auto grouping = modules::group(allNames, (size_t) kMaxSectionControls);
        report_.hidden = (int) grouping.hidden.size();
        report_.largest = (int) grouping.largest;
        // named layers first, the global modules after them
        std::vector<const modules::Layer*> order;
        for (auto& l : grouping.layers)
            if (!l.title.empty())
                order.push_back(&l);
        for (auto& l : grouping.layers)
            if (l.title.empty())
                order.push_back(&l);
        report_.layers = (int) order.size() - (grouping.layers.empty() || !grouping.layers.front().title.empty() ? 0 : 1);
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
                    addControl(*sec, all[m.params[mi]], juce::String(m.labels[mi]));
            }
        }
        report_.params = (int) controls_.size();
        report_.sections = (int) sections_.size();
        content_.sections = &sections_;
        content_.layers = &layers_;
    }

    void addControl(Section& sec, juce::RangedAudioParameter* rp, const juce::String& label)
    {
        {
            const auto full = rp->getName(64);
            auto c = std::make_unique<Control>();
            c->param = rp;
            c->label = label;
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
            sec.controls.push_back(c.get());
            controls_.push_back(std::move(c));
        }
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

    // Layers as full-width boxes, one under the other, their modules flowing inside; the global modules after
    // them without a box. Returns the total height.
    int layoutRows(int w, bool place) const
    {
        int y = kGap;
        for (auto& l : layers_)
        {
            if (l.sections.empty())
                continue;
            if (l.title.isEmpty())
            {
                y = flow(l.sections, kGap, y, w - 2 * kGap, place) + kGap;
                continue;
            }
            const int inner = juce::jmax(kColW + 2 * kPad, w - 2 * kGap - 2 * kPad);
            const int bottom = flow(l.sections, kGap + kPad, y + kLayerTitleH, inner, place) + kPad;
            if (place)
                l.bounds = {kGap, y, w - 2 * kGap, bottom - y};
            y = bottom + kGap;
        }
        return y - kGap;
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
    mutable std::vector<LayerBox> layers_; // bounds set by layoutRows
    Report report_;
};

} // namespace bj
