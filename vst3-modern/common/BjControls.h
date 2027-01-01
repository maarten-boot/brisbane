// BjControls.h - Brisbane G43 (Spec S-V26), GPLv3+: every synth's knobs, faders, buttons, keys and wheels as
// shapes over the Brighton picture (the shared part of the SID's G42 look). Brighton keeps their values and the
// mouse; libbrighton leaves out their bitmaps and all shadows (vst3-modern/brighton/bj_controls.c). Bristol's
// proportions: a knob turns 157.5 degrees each way from the top (60 when stepped), a fader's cap is a quarter of
// its length. Colours come from Bristol's own bitmaps. One call in each editor's paint, after the framebuffer.
#pragma once
#include <JuceHeader.h>
#include "../brighton/shim/bj_controls.h"

namespace bj {

inline juce::Colour controlColour(unsigned int argb, juce::Colour fallback)
{
    return argb != 0 ? juce::Colour(argb) : fallback;
}

// WCAG contrast ratio of two colours
inline double relativeLuminance(juce::Colour c)
{
    const double v[3] = {c.getRed() / 255.0, c.getGreen() / 255.0, c.getBlue() / 255.0};
    double l[3];
    for (int i = 0; i < 3; ++i)
    {
        l[i] = v[i] <= 0.03928 ? v[i] / 12.92 : std::pow((v[i] + 0.055) / 1.055, 2.4);
    }
    return 0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2];
}

inline double contrastRatio(juce::Colour a, juce::Colour b)
{
    const double x = relativeLuminance(a), y = relativeLuminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// a lit lamp at least 3:1 against the unlit one (J8 VCO buttons looked dead with a dark red lamp, 2027-01-01; the
// float version of this ratio came out 1e29 in the build: doubles)
inline juce::Colour litColour(juce::Colour lit, juce::Colour off)
{
    lit = lit.withAlpha(1.0f);
    for (int i = 0; i < 12 && contrastRatio(lit, off) < 3.0; ++i)
    {
        lit = lit.withBrightness(juce::jmin(1.0f, lit.getBrightness() + 0.1f)); // keeps the hue
    }
    return lit;
}

inline void drawControl(juce::Graphics& g, const BjFlatControl& c, float W, float H)
{
    const juce::Rectangle<float> box(c.x * W, c.y * H, c.w * W, c.h * H);
    const juce::Colour dark(0xff181818), light(0xfff2f2f2), edge(0xff707070);
    const float unit = juce::jmax(0.5f, juce::jmin(W, H) / 400.0f); // line width at this size
    switch (c.type)
    {
        case BJ_CTL_KNOB:
        {
            const float d = juce::jmin(box.getWidth(), box.getHeight()) * 0.96f;
            const auto r = juce::Rectangle<float>(d, d).withCentre(box.getCentre());
            g.setColour(dark);
            g.fillEllipse(r);
            // a grey rim: black knobs stay visible on dark panels (Jupiter 8)
            g.setColour(edge);
            g.drawEllipse(r.reduced(0.5f * unit), unit);
            const juce::Colour cap = controlColour(c.colour, juce::Colour(0xff9a9a9a));
            g.setColour(cap);
            g.fillEllipse(r.reduced(d * 0.2f));
            const auto m = r.getCentre();
            g.setColour(cap.getPerceivedBrightness() > 0.6f ? dark : juce::Colours::white);
            g.drawLine({m.getPointOnCircumference(d * 0.14f, c.value), m.getPointOnCircumference(d * 0.47f, c.value)},
                       juce::jmax(1.0f, d * 0.08f));
            break;
        }
        case BJ_CTL_FADER:
        case BJ_CTL_LEVER:
        {
            const float v = juce::jlimit(0.0f, 1.0f, c.value);
            juce::Rectangle<float> cap;
            g.setColour(juce::Colours::black);
            if (c.horizontal)
            {
                g.fillRect(box.withSizeKeepingCentre(box.getWidth(), 2.0f * unit));
                const float cw = box.getWidth() / 4.0f;
                cap = {box.getX() + v * (box.getWidth() - cw), box.getY() + 0.5f, cw, box.getHeight() - 1.0f};
            }
            else
            {
                g.fillRect(box.withSizeKeepingCentre(2.0f * unit, box.getHeight()));
                const float ch = box.getHeight() / 4.0f;
                cap = {box.getX() + 0.5f, box.getY() + (1.0f - v) * (box.getHeight() - ch), box.getWidth() - 1.0f, ch};
            }
            const juce::Colour capColour = controlColour(c.colour, light);
            if (c.type == BJ_CTL_LEVER)
            {
                // a lever (CS-80): a stick from its centre out to the cap, as brightonLever.c stretches it
                const auto m = box.getCentre();
                const auto stick =
                    c.horizontal ? juce::Rectangle<float>::leftTopRightBottom(
                                       juce::jmin(m.x, cap.getCentreX()), cap.getY() + cap.getHeight() * 0.3f,
                                       juce::jmax(m.x, cap.getCentreX()), cap.getBottom() - cap.getHeight() * 0.3f)
                                 : juce::Rectangle<float>::leftTopRightBottom(
                                       cap.getX() + cap.getWidth() * 0.3f, juce::jmin(m.y, cap.getCentreY()),
                                       cap.getRight() - cap.getWidth() * 0.3f, juce::jmax(m.y, cap.getCentreY()));
                g.setColour(capColour.darker(0.3f));
                g.fillRect(stick);
            }
            g.setColour(capColour);
            g.fillRoundedRectangle(cap, 1.5f * unit);
            // a dark cap gets a grey edge, as the knob's rim (Jupiter 8)
            g.setColour(capColour.getPerceivedBrightness() < 0.35f ? edge : dark);
            g.drawRoundedRectangle(cap, 1.5f * unit, 0.7f * unit);
            g.fillRect(c.horizontal ? cap.withSizeKeepingCentre(1.2f * unit, cap.getHeight())
                                    : cap.withSizeKeepingCentre(cap.getWidth(), 1.2f * unit));
            break;
        }
        case BJ_CTL_WHITE_KEY:
        {
            const auto r = box.reduced(0.3f * unit, 0.0f).withTrimmedBottom(0.6f * unit);
            g.setColour(c.value > 0.5f ? juce::Colour(0xffc4c4c4) : juce::Colours::white);
            g.fillRoundedRectangle(r, 1.2f * unit);
            g.setColour(edge);
            g.drawRoundedRectangle(r, 1.2f * unit, 0.6f * unit);
            break;
        }
        case BJ_CTL_BLACK_KEY:
        {
            // Bristol's black key picture is a white key wide, the key itself about 60 % of it
            const auto r = box.withSizeKeepingCentre(box.getWidth() * 0.6f, box.getHeight());
            g.setColour(c.value > 0.5f ? juce::Colour(0xff585858) : dark);
            g.fillRoundedRectangle(r, 1.0f * unit);
            break;
        }
        case BJ_CTL_WHEEL:
        {
            const auto r = box.reduced(0.5f * unit);
            g.setColour(dark);
            g.fillRoundedRectangle(r, 2.0f * unit);
            g.setColour(juce::Colour(0xff3c3c3c));
            const float step = r.getHeight() / 14.0f, roll = std::fmod(c.value * step * 7.0f, step);
            for (float y = r.getY() + roll; y < r.getBottom(); y += step)
            {
                g.fillRect(r.getX() + 1.5f * unit, y, r.getWidth() - 3.0f * unit, 0.9f * unit);
            }
            const float my =
                r.getY() + 3.0f * unit + (1.0f - juce::jlimit(0.0f, 1.0f, c.value)) * (r.getHeight() - 6.0f * unit);
            g.setColour(juce::Colours::white);
            g.fillRect(r.getX() + unit, my - unit, r.getWidth() - 2.0f * unit, 2.0f * unit);
            break;
        }
        case BJ_CTL_SWITCH3:
        {
            // three-way toggle: dark slot with a grey edge, light bat at the top/left, middle or bottom/right
            const float thin = juce::jmin(box.getWidth(), box.getHeight());
            const auto slot = c.horizontal ? box.withSizeKeepingCentre(box.getWidth(), thin * 0.8f)
                                           : box.withSizeKeepingCentre(thin * 0.8f, box.getHeight());
            g.setColour(dark);
            g.fillRoundedRectangle(slot, 1.5f * unit);
            g.setColour(edge);
            g.drawRoundedRectangle(slot, 1.5f * unit, 0.7f * unit);
            const float inner = thin * 0.8f - 2.0f * unit,
                        len = juce::jmax(inner, (c.horizontal ? slot.getWidth() : slot.getHeight()) * 0.38f);
            const float t = juce::jlimit(0.0f, 1.0f, c.value);
            const auto bat =
                c.horizontal
                    ? juce::Rectangle<float>(len, inner)
                          .withCentre({slot.getX() + unit + len * 0.5f + t * (slot.getWidth() - 2.0f * unit - len),
                                       slot.getCentreY()})
                    : juce::Rectangle<float>(inner, len)
                          .withCentre({slot.getCentreX(),
                                       slot.getY() + unit + len * 0.5f + t * (slot.getHeight() - 2.0f * unit - len)});
            g.setColour(light);
            g.fillRoundedRectangle(bat, 1.2f * unit);
            g.setColour(dark);
            g.fillRect(c.horizontal ? bat.withSizeKeepingCentre(1.0f * unit, bat.getHeight() * 0.6f)
                                    : bat.withSizeKeepingCentre(bat.getWidth() * 0.6f, 1.0f * unit));
            break;
        }
        default:
        {
            // a button: light body (Roland/Korg ones in their own colour), a lamp in Bristol's lit colour when on
            const auto r = box.reduced(0.4f * unit, 0.6f * unit);
            const juce::Colour body = controlColour(c.body, light);
            g.setColour(body);
            g.fillRoundedRectangle(r, 1.5f * unit);
            g.setColour(edge);
            g.drawRoundedRectangle(r, 1.5f * unit, 0.8f * unit);
            const auto lamp = r.withSizeKeepingCentre(r.getWidth() * 0.46f, r.getHeight() * 0.42f);
            g.setColour(c.value <= 0.5f ? dark : litColour(controlColour(c.colour, juce::Colour(0xfff01818)), dark));
            g.fillRoundedRectangle(lamp, 0.8f * unit);
            break;
        }
    }
}

// all drawn controls of the Brighton window win, over the framebuffer drawn into bounds
inline void drawControls(juce::Graphics& g, void* win, juce::Rectangle<float> bounds)
{
    static BjFlatControl c[4096];
    const int n = bjFlatControls(win, c, 4096);
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::translation(bounds.getX(), bounds.getY()));
    for (int i = 0; i < n; ++i)
    {
        drawControl(g, c[i], bounds.getWidth(), bounds.getHeight());
    }
}

} // namespace bj
