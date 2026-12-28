/* SidLabels.h - Brisbane G42 (Spec S-V25), GPLv3+: the controls and texts of the SID's Classic panel as shapes and a real font.
 * Bristol has them as pixels in its bitmaps; ours (tools/make-sidflat.py) have none, and the editor draws them here
 * over the Brighton picture, with the arrows, wave shapes and the memory display; the knobs, faders, buttons, piano keys and wheel too:
 * Brighton keeps their values and the mouse, its bitmaps for them are empty. Coordinates are native pixels
 * (BJ_WIDTH x BJ_HEIGHT) and scale with the editor, so they are sharp at every size. */
#pragma once
#include <JuceHeader.h>
#include "BrightonBridge.h"

namespace bj::sid {

// the synth panel's origin: 25/1000 of the width, 29/1000 of the height
constexpr float kX = 25.0f, kY = 9.6f;

struct Label
{
    const char* text;
    float x, y;   // centre, in the synth panel
    float width;  // room
    float height; // font height
};

// rows of the upper panels (under buttons, under knobs, under the lower buttons, under faders) and of the lower ones
constexpr float kR1 = 41.3f, kR2 = 79.5f, kR3 = 102.6f, kTitle = 13.5f;
constexpr float kL0 = 122.8f, kL1 = 169.8f, kL2 = 193.8f, kM1 = 157.0f;
constexpr float kText = 9.5f, kBig = 13.0f;

inline const Label kLabels[] = {
    {"FILTER", 879.0f, kTitle, 100.0f, kBig},  {"HP", 843.6f, kR1, 33.0f, kText},
    {"BP", 877.8f, kR1, 33.0f, kText},         {"LP", 912.0f, kR1, 33.0f, kText},
    {"FREQ", 843.6f, kR2, 33.0f, kText},       {"RES", 877.8f, kR2, 33.0f, kText},
    {"MIX", 912.0f, kR2, 33.0f, kText},        {"MULTI", 843.6f, kR3, 33.0f, kText},
    {"LP24", 912.0f, kR3, 33.0f, kText},       {"MODE", 44.0f, kL0, 62.0f, kBig},
    {"MONO", 60.5f, 137.2f, 32.0f, kText},     {"POLY 1", 60.5f, 149.4f, 32.0f, kText},
    {"POLY 2", 60.5f, 161.7f, 32.0f, kText},   {"ARP 1", 60.5f, 173.9f, 32.0f, kText},
    {"ARP 2", 60.5f, 186.2f, 32.0f, kText},    {"LFO", 156.7f, kL0, 40.0f, kBig},
    {"TOUCH", 122.5f, 133.0f, 34.0f, kText},   {"TOUCH", 190.9f, 133.0f, 34.0f, kText},
    {"RATE", 122.5f, kL1, 40.0f, kText},       {"DEPTH", 190.9f, kL1, 40.0f, kText},
    {"NOISE", 105.4f, kL2, 33.0f, kText},      {"MODULATION", 331.5f, kL0, 120.0f, kBig},
    {"VOICE 1", 331.5f, 137.2f, 40.0f, kText}, {"VOICE 2", 331.5f, 152.5f, 40.0f, kText},
    {"VOICE 3", 331.5f, 167.8f, 40.0f, kText}, {"FILTER", 331.5f, 183.1f, 40.0f, kText},
    {"PW", 263.1f, kL2, 33.0f, kText},         {"FREQ", 297.3f, kL2, 33.0f, kText},
    {"FREQ", 365.8f, kL2, 33.0f, kText},       {"PW", 399.9f, kL2, 33.0f, kText},
    {"ENV", 458.0f, kL0, 40.0f, kBig},         {"TOUCH", 499.0f, kL0, 32.0f, kText},
    {"A", 446.5f, 195.2f, 18.0f, kText},       {"D", 467.4f, 195.2f, 18.0f, kText},
    {"S", 488.3f, 195.2f, 18.0f, kText},       {"R", 509.2f, 195.2f, 18.0f, kText},
    {"G", 530.1f, 195.2f, 18.0f, kText},       {"ARPEG", 600.0f, kL0, 78.0f, kBig},
    {"RATE", 598.0f, kL1, 40.0f, kText},       {"TRIG", 582.4f, kL2, 33.0f, kText},
    {"SCAN", 616.5f, kL2, 33.0f, kText},       {"MEMORY", 775.5f, kL0, 120.0f, kBig},
    {"LOAD", 671.6f, kM1, 33.0f, kText},       {"1", 705.9f, kM1, 33.0f, kText},
    {"2", 740.0f, kM1, 33.0f, kText},          {"3", 774.2f, kM1, 33.0f, kText},
    {"4", 808.4f, kM1, 33.0f, kText},          {"BANK", 842.6f, kM1, 33.0f, kText},
    {"UP", 876.8f, kM1, 33.0f, kText},         {"SAVE", 671.6f, kL2, 33.0f, kText},
    {"5", 705.9f, kL2, 33.0f, kText},          {"6", 740.0f, kL2, 33.0f, kText},
    {"7", 774.2f, kL2, 33.0f, kText},          {"8", 808.4f, kL2, 33.0f, kText},
    {"FIND", 842.6f, kL2, 33.0f, kText},       {"DOWN", 876.8f, kL2, 33.0f, kText},
    {"VOLUME", 916.5f, 149.6f, 36.0f, 8.5f},   {"MIDI", 916.5f, 158.4f, 36.0f, 8.5f},
};

inline void drawText(juce::Graphics& g, const juce::String& text, float x, float y, float width, float height)
{
    g.setFont(juce::Font(height, juce::Font::bold));
    // narrower letters before an ellipsis: every text fits at 70 %
    const float w = g.getCurrentFont().getStringWidthFloat(text);
    if (w > width)
    {
        g.setFont(g.getCurrentFont().withHorizontalScale(juce::jmax(0.7f, width / w)));
    }
    g.drawText(text, juce::Rectangle<float>(width + 2.0f, height * 1.2f).withCentre({x, y}),
               juce::Justification::centred, false);
}

// wave shapes under the buttons, 16 x 7: 0 triangle, 1 ramp, 2 square
inline void drawWave(juce::Graphics& g, int shape, float x, float y)
{
    juce::Path p;
    const float l = x - 8.0f, r = x + 8.0f, t = y - 3.5f, b = y + 3.5f;
    p.startNewSubPath(l, b);
    if (shape == 0)
    {
        p.lineTo(x, t);
        p.lineTo(r, b);
    }
    else if (shape == 1)
    {
        p.lineTo(l, t);
        p.lineTo(r, b);
    }
    else
    {
        p.lineTo(l, t);
        p.lineTo(x, t);
        p.lineTo(x, b);
        p.lineTo(r, b);
    }
    g.strokePath(p, juce::PathStrokeType(1.3f));
}

// Knobs, faders and buttons in Bristol's proportions: a knob turns 157.5 degrees each way from the top
// (brightonRotary.c), a fader's cap is a quarter of its height (brightonScale.c).
inline void drawControl(juce::Graphics& g, const BjControl& c)
{
    const juce::String image(c.image != nullptr ? c.image : "");
    const juce::Colour dark(0xff181818), light(0xfff2f2f2), edge(0xff707070);
    if (c.type == 0)
    {
        const float d = juce::jmin(c.w, c.h) - 0.8f;
        const juce::Rectangle<float> r(c.x + 0.4f, c.y + 0.4f, d, d);
        g.setColour(dark);
        g.fillEllipse(r);
        g.setColour(juce::Colour(image.contains("green")    ? 0xff4caf3f
                                 : image.contains("blue")   ? 0xff4a93ad
                                 : image.contains("yellow") ? 0xffcdb62f
                                                            : 0xffd0585f));
        g.fillEllipse(r.reduced(d * 0.2f));
        const float a = juce::degreesToRadians((2.0f * juce::jlimit(0.0f, 1.0f, c.value) - 1.0f) * 157.5f);
        const auto m = r.getCentre();
        g.setColour(juce::Colours::white);
        g.drawLine({m.getPointOnCircumference(d * 0.14f, a), m.getPointOnCircumference(d * 0.47f, a)}, 1.8f);
    }
    else if (c.type == 1)
    {
        g.setColour(juce::Colours::black);
        g.fillRoundedRectangle(c.x + c.w / 2.0f - 1.0f, c.y, 2.0f, c.h, 1.0f);
        const float ch = c.h / 4.0f;
        const juce::Rectangle<float> cap(c.x + 0.5f, c.y + (1.0f - juce::jlimit(0.0f, 1.0f, c.value)) * (c.h - ch),
                                         c.w - 1.0f, ch);
        g.setColour(light);
        g.fillRoundedRectangle(cap, 1.5f);
        g.setColour(dark);
        g.drawRoundedRectangle(cap, 1.5f, 0.7f);
        g.fillRect(cap.withSizeKeepingCentre(cap.getWidth(), 1.2f));
    }
    else if (c.type == 3)
    {
        const juce::Rectangle<float> r(c.x + 0.3f, c.y, c.w - 0.6f, c.h - 0.6f);
        g.setColour(c.value > 0.5f ? juce::Colour(0xffc4c4c4) : juce::Colours::white);
        g.fillRoundedRectangle(r, 1.2f);
        g.setColour(edge);
        g.drawRoundedRectangle(r, 1.2f, 0.6f);
    }
    else if (c.type == 4)
    {
        // Bristol's black key picture is a white key wide, the key itself about 60 % of it
        const juce::Rectangle<float> r(c.x + c.w * 0.2f, c.y, c.w * 0.6f, c.h);
        g.setColour(c.value > 0.5f ? juce::Colour(0xff585858) : dark);
        g.fillRoundedRectangle(r, 1.0f);
        g.setColour(juce::Colour(0xff4a4a4a));
        g.fillRect(r.reduced(r.getWidth() * 0.22f, 0.0f).withTrimmedBottom(r.getHeight() * 0.12f).withHeight(1.0f));
    }
    else if (c.type == 5)
    {
        // the wheel: ribs that roll with its value, a white mark at the value
        const juce::Rectangle<float> r(c.x + 0.5f, c.y + 0.5f, c.w - 1.0f, c.h - 1.0f);
        g.setColour(dark);
        g.fillRoundedRectangle(r, 2.0f);
        g.setColour(juce::Colour(0xff3c3c3c));
        const float step = r.getHeight() / 14.0f, roll = std::fmod(c.value * step * 7.0f, step);
        for (float y = r.getY() + roll; y < r.getBottom(); y += step)
        {
            g.fillRect(r.getX() + 1.5f, y, r.getWidth() - 3.0f, 0.9f);
        }
        const float my = r.getY() + 3.0f + (1.0f - juce::jlimit(0.0f, 1.0f, c.value)) * (r.getHeight() - 6.0f);
        g.setColour(juce::Colours::white);
        g.fillRect(r.getX() + 1.0f, my - 1.0f, r.getWidth() - 2.0f, 2.0f);
    }
    else
    {
        const juce::Rectangle<float> r(c.x + 0.4f, c.y + 0.6f, c.w - 0.8f, c.h - 1.2f);
        g.setColour(light);
        g.fillRoundedRectangle(r, 1.5f);
        g.setColour(edge);
        g.drawRoundedRectangle(r, 1.5f, 0.8f);
        const auto lamp = r.withSizeKeepingCentre(r.getWidth() * 0.46f, r.getHeight() * 0.42f);
        g.setColour(c.value <= 0.5f           ? dark
                    : image.contains("green") ? juce::Colour(0xff10c020)
                                              : juce::Colour(0xfff01818));
        g.fillRoundedRectangle(lamp, 0.8f);
    }
}

inline void drawControls(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(
        juce::AffineTransform::scale(bounds.getWidth() / (float) BJ_WIDTH, bounds.getHeight() / (float) BJ_HEIGHT)
            .translated(bounds.getX(), bounds.getY()));
    BjControl c[240];
    const int n = bjControls(c, 240);
    for (int i = 0; i < n; ++i)
    {
        drawControl(g, c[i]);
    }
}

inline void drawLabels(juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& display)
{
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(
        juce::AffineTransform::scale(bounds.getWidth() / (float) BJ_WIDTH, bounds.getHeight() / (float) BJ_HEIGHT)
            .translated(bounds.getX(), bounds.getY()));

    // the mods panel, on the grey body
    g.setColour(juce::Colours::black);
    drawText(g, "PITCH", 71.0f, 247.0f, 31.0f, 8.5f);
    drawText(g, "LFO", 71.0f, 265.6f, 31.0f, 8.5f);
    drawText(g, "ENV", 71.0f, 284.3f, 31.0f, 8.5f);
    drawText(g, "CENTRE", 73.0f, 303.0f, 29.0f, 8.5f);

    g.addTransform(juce::AffineTransform::translation(kX, kY));
    // memory display: Bristol's is a dot matrix
    const juce::Rectangle<float> lcd(692.0f, 137.7f, 167.0f, 13.4f);
    g.setColour(juce::Colour(0xff8fe04a));
    g.fillRect(lcd);
    g.setColour(juce::Colours::black);
    g.drawRect(lcd, 0.7f);
    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
    g.drawText(display.trim(), lcd.reduced(4.0f, 0.0f), juce::Justification::centredLeft, false);

    g.setColour(juce::Colours::white);
    for (const auto& l : kLabels)
    {
        drawText(g, l.text, l.x, l.y, l.width, l.height);
    }
    static const char* const ring[] = {"RM 3\xe2\x86\x92\x31", "RM 1\xe2\x86\x92\x32",
                                       "RM 2\xe2\x86\x92\x33"}; // "RM 3→1"
    static const char* const adsr[] = {"A", "D", "S", "R"};
    for (int v = 0; v < 3; ++v)
    {
        const float x = 268.9f * (float) v;
        drawText(g, "VOICE " + juce::String(v + 1), x + 135.0f, kTitle, 120.0f, kBig);
        drawText(g, "NOISE", x + 37.0f, kR1, 33.0f, kText);
        for (int w = 0; w < 3; ++w)
        {
            drawWave(g, w, x + 71.2f + 34.2f * (float) w, kR1);
        }
        drawText(g, "PW", x + 37.0f, kR2, 33.0f, kText);
        drawText(g, "TUNE", x + 71.2f, kR2, 33.0f, kText);
        drawText(g, "TRANSP", x + 105.4f, kR2, 33.0f, kText);
        drawText(g, "GLIDE", x + 139.7f, kR2, 33.0f, kText);
        drawText(g, juce::String::fromUTF8(ring[v]), x + 37.0f, kR3, 33.0f, kText);
        drawText(g, "SYNC", x + 71.2f, kR3, 33.0f, kText);
        drawText(g, "MUTE", x + 105.4f, kR3, 33.0f, kText);
        drawText(g, "FILT", x + 139.7f, kR3, 33.0f, kText);
        for (int s = 0; s < 4; ++s)
        {
            drawText(g, adsr[s], x + 179.5f + 20.9f * (float) s, 104.7f, 18.0f, 8.5f);
        }
    }
    for (int w = 0; w < 3; ++w)
    {
        drawWave(g, w, 139.7f + 34.2f * (float) w, kL2);
    }
    // LFO and envelope into the modulation matrix; which column is pulse width
    g.drawArrow({222.0f, 160.0f, 243.0f, 160.0f}, 3.0f, 12.0f, 9.0f);
    g.drawArrow({438.0f, 160.0f, 419.0f, 160.0f}, 3.0f, 12.0f, 9.0f);
    g.drawArrow({263.1f, 188.0f, 263.1f, 176.0f}, 1.2f, 5.0f, 5.0f);
    g.drawArrow({399.9f, 188.0f, 399.9f, 176.0f}, 1.2f, 5.0f, 5.0f);
}

} // namespace bj::sid
