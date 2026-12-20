// BjContrast.h — Brisbane P4.6 (Spec S-V18): colours of the standalone window
// frame, Options menu and audio/MIDI settings dialog. Black on white; every
// foreground/background pair reaches the chosen WCAG contrast ratio:
//   AA 4.5:1 (default), AAA 7:1, Max 21:1 (pure black/white), or a custom minimum.
// The choice is read from <config>/standalone.conf ("contrast = AA|AAA|Max|<ratio>"),
// shared by all synths, and written back when changed in the Options menu.
//   Linux/BSD: $XDG_CONFIG_HOME/brisbane (absolute only), else ~/.config/brisbane
//   macOS:     ~/Library/Application Support/brisbane
//   Windows:   %APPDATA%\brisbane
// The Brighton panel inside the window keeps its original look.
// P4.7: the editors' header and Simple view (BjEditorHost.h, BjSimpleView.h) use the same palette
// and file; the file also holds "view = classic|simple".
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <vector>

namespace bj
{

// WCAG 2 relative luminance of an sRGB colour
inline double luminance(juce::Colour c)
{
    auto lin = [](juce::uint8 v)
    {
        const double s = v / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.getRed()) + 0.7152 * lin(c.getGreen()) + 0.0722 * lin(c.getBlue());
}

inline double contrastRatio(juce::Colour a, juce::Colour b)
{
    const double la = luminance(a), lb = luminance(b);
    return (juce::jmax(la, lb) + 0.05) / (juce::jmin(la, lb) + 0.05);
}

// Lightest grey that still reaches `ratio` against white (and white text on it).
inline juce::Colour accentGrey(double ratio)
{
    for (int v = 255; v >= 0; --v)
    {
        const auto g = juce::Colour::fromRGB((juce::uint8) v, (juce::uint8) v, (juce::uint8) v);
        if (contrastRatio(g, juce::Colours::white) >= ratio)
            return g;
    }
    return juce::Colours::black;
}

struct ContrastSetting
{
    juce::String name; // "AA", "AAA", "Max" or the ratio as text
    double ratio = 4.5;
};

inline ContrastSetting parseContrast(const juce::String& text)
{
    const auto t = text.trim();
    if (t.equalsIgnoreCase("AAA"))
        return {"AAA", 7.0};
    if (t.equalsIgnoreCase("Max"))
        return {"Max", 21.0};
    const double r = t.getDoubleValue();
    if (!t.equalsIgnoreCase("AA") && r >= 1.0)
    {
        const double c = juce::jlimit(4.5, 21.0, r); // never below AA
        return {juce::String(c, 2), c};
    }
    return {"AA", 4.5};
}

inline juce::File configRoot()
{
#if JUCE_WINDOWS
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#elif JUCE_MAC
    auto base = juce::File("~/Library/Application Support");
#else
    auto base = juce::File("~/.config");
    auto xdg = juce::SystemStats::getEnvironmentVariable("XDG_CONFIG_HOME", {});
    if (juce::File::isAbsolutePath(xdg))
        base = juce::File(xdg);
#endif
    return base.getChildFile("brisbane");
}

inline juce::File contrastFile() { return configRoot().getChildFile("standalone.conf"); }

// P4.7: one "key = value" per line, '#' comments; shared by the apps (contrast) and the
// editors (contrast, view). Unknown keys and comments are kept when a value is written.
inline juce::String loadConfigValue(const juce::String& key)
{
    juce::StringArray lines;
    lines.addLines(contrastFile().loadFileAsString());
    for (auto& l : lines)
    {
        const auto line = l.upToFirstOccurrenceOf("#", false, false);
        if (line.upToFirstOccurrenceOf("=", false, false).trim().equalsIgnoreCase(key))
            return line.fromFirstOccurrenceOf("=", false, false).trim();
    }
    return {};
}

inline bool saveConfigValue(const juce::String& key, const juce::String& value)
{
    juce::StringArray lines;
    lines.addLines(contrastFile().loadFileAsString());
    if (lines.size() == 1 && lines[0].isEmpty())
        lines.clear();
    if (lines.isEmpty())
        lines.addArray({"# Brisbane apps and editors (P4.6, P4.7). Unknown keys are kept.",
                        "# contrast = AA (4.5:1) | AAA (7:1) | Max (21:1) | <minimum ratio, 4.5 .. 21>",
                        "# view = classic | simple   (editor view for new instances; a saved project keeps its own)"});
    bool found = false;
    for (auto& l : lines)
    {
        const auto line = l.upToFirstOccurrenceOf("#", false, false);
        if (line.upToFirstOccurrenceOf("=", false, false).trim().equalsIgnoreCase(key))
        {
            l = key + " = " + value;
            found = true;
        }
    }
    if (!found)
        lines.add(key + " = " + value);
    configRoot().createDirectory();
    return contrastFile().replaceWithText(lines.joinIntoString("\n") + "\n", false, false,
                                          "\n"); // G28: plain LF (JUCE's default is CRLF)
}

inline ContrastSetting loadContrast()
{
    const auto v = loadConfigValue("contrast");
    return parseContrast(v.isEmpty() ? juce::String("AA") : v);
}

inline bool saveContrast(const ContrastSetting& s) { return saveConfigValue("contrast", s.name); }

struct ColourPair
{
    const char* what;
    juce::Colour fg, bg;
};

// The scheme: white backgrounds, black text, one grey for outlines, fills and
// highlights (white text on it). pairs() lists every combination it draws.
struct Palette
{
    juce::Colour bg = juce::Colours::white, text = juce::Colours::black, accent, accentText = juce::Colours::white;

    explicit Palette(double ratio) : accent(accentGrey(ratio)) {}

    std::vector<ColourPair> pairs() const
    {
        // P4.7: the Simple view draws only these too (faders: track = accent, thumb = text; section
        // titles: text on bg; selected switch: accentText on accent).
        return {{"text on background", text, bg},
                {"outline/fill on background", accent, bg},
                {"highlighted text on highlight", accentText, accent}};
    }

    juce::LookAndFeel_V4::ColourScheme scheme() const
    {
        using UI = juce::LookAndFeel_V4::ColourScheme;
        return UI(bg, bg, bg, accent, text, accent, accentText, accent, text);
        // windowBackground, widgetBackground, menuBackground, outline, defaultText,
        // defaultFill, highlightedText, highlightedFill, menuText
    }
};

// Title-bar button (close, minimise, maximise) in the palette's colours: JUCE V4
// draws them in fixed red/yellow/green, the yellow is about 2:1 on white.
class TitleButton : public juce::Button
{
public:
    TitleButton(const juce::String& name, juce::Path shape, const Palette& p) : juce::Button(name), shape_(std::move(shape)), p_(p) {}

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const bool lit = highlighted || down;
        g.fillAll(lit ? p_.accent : p_.bg);
        g.setColour(lit ? p_.accentText : p_.text);
        auto r = juce::Justification(juce::Justification::centred)
                     .appliedToRectangle(juce::Rectangle<int>(getHeight(), getHeight()), getLocalBounds())
                     .toFloat()
                     .reduced((float) getHeight() * 0.3f);
        g.fillPath(shape_, shape_.getTransformToScaleToFit(r, true));
    }

private:
    juce::Path shape_;
    Palette p_;
};

// LookAndFeel for the standalone frame and dialogs
class ContrastLookAndFeel : public juce::LookAndFeel_V4
{
public:
    juce::Button* createDocumentWindowButton(int type) override
    {
        juce::Path s;
        const float w = 0.15f;
        if (type == juce::DocumentWindow::closeButton)
        {
            s.addLineSegment({0.0f, 0.0f, 1.0f, 1.0f}, w);
            s.addLineSegment({1.0f, 0.0f, 0.0f, 1.0f}, w);
            return new TitleButton("close", s, palette_);
        }
        if (type == juce::DocumentWindow::minimiseButton)
        {
            s.addLineSegment({0.0f, 0.5f, 1.0f, 0.5f}, w);
            return new TitleButton("minimise", s, palette_);
        }
        s.addLineSegment({0.5f, 0.0f, 0.5f, 1.0f}, w);
        s.addLineSegment({0.0f, 0.5f, 1.0f, 0.5f}, w);
        return new TitleButton("maximise", s, palette_);
    }

    void apply(double ratio)
    {
        const Palette p(ratio);
        palette_ = p;
        setColourScheme(p.scheme());
        // colour ids JUCE does not take from the scheme
        const std::pair<int, juce::Colour> ids[] = {
            {juce::ResizableWindow::backgroundColourId, p.bg},
            {juce::DocumentWindow::textColourId, p.text},
            {juce::TextButton::buttonColourId, p.bg},
            {juce::TextButton::buttonOnColourId, p.accent},
            {juce::TextButton::textColourOffId, p.text},
            {juce::TextButton::textColourOnId, p.accentText},
            {juce::ComboBox::backgroundColourId, p.bg},
            {juce::ComboBox::textColourId, p.text},
            {juce::ComboBox::outlineColourId, p.accent},
            {juce::ComboBox::arrowColourId, p.text},
            {juce::PopupMenu::backgroundColourId, p.bg},
            {juce::PopupMenu::textColourId, p.text},
            {juce::PopupMenu::headerTextColourId, p.text},
            {juce::PopupMenu::highlightedBackgroundColourId, p.accent},
            {juce::PopupMenu::highlightedTextColourId, p.accentText},
            {juce::ListBox::backgroundColourId, p.bg},
            {juce::ListBox::textColourId, p.text},
            {juce::ListBox::outlineColourId, p.accent},
            {juce::Label::textColourId, p.text},
            {juce::Label::backgroundColourId, juce::Colours::transparentWhite},
            {juce::ToggleButton::textColourId, p.text},
            {juce::ToggleButton::tickColourId, p.text},
            {juce::ToggleButton::tickDisabledColourId, p.accent},
            {juce::TextEditor::backgroundColourId, p.bg},
            {juce::TextEditor::textColourId, p.text},
            {juce::TextEditor::outlineColourId, p.accent},
            {juce::TextEditor::focusedOutlineColourId, p.text},
            {juce::TextEditor::highlightColourId, p.accent},
            {juce::TextEditor::highlightedTextColourId, p.accentText},
            {juce::AlertWindow::backgroundColourId, p.bg},
            {juce::AlertWindow::textColourId, p.text},
            {juce::AlertWindow::outlineColourId, p.accent},
            {juce::ScrollBar::thumbColourId, p.accent},
            // P4.7 Simple view
            {juce::Slider::backgroundColourId, p.bg},
            {juce::Slider::trackColourId, p.accent},
            {juce::Slider::thumbColourId, p.text},
            {juce::Slider::textBoxTextColourId, p.text},
            {juce::Slider::textBoxBackgroundColourId, p.bg},
            {juce::Slider::textBoxOutlineColourId, p.accent},
            {juce::Slider::textBoxHighlightColourId, p.accent},
            {juce::TooltipWindow::backgroundColourId, p.bg},
            {juce::TooltipWindow::textColourId, p.text},
            {juce::TooltipWindow::outlineColourId, p.text},
            {juce::CaretComponent::caretColourId, p.text},
        };
        for (auto& [id, c] : ids)
            setColour(id, c);
    }

private:
    Palette palette_{4.5};
};

} // namespace bj
