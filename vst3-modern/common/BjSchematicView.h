// BjSchematicView.h — Brisbane P4.7 (Spec S-V20): draws a bj::schematic::Diagram (BjSchematic.h), live from the
// host parameters: signal left to right, blocks in the LMW unit tints (as the Simple view's module titles), lines
// solid when the path carries signal, dashed when a switch or a level turns it off (or nothing after it is used).
// Own drawing code (LMW's schematic was the model for the look only). Scales to the component, aspect kept.
// Mouse: hover shows what a block or line is; click opens its module in the Simple view (onOpen).
// Keys: Tab / Shift+Tab or the arrow keys move between blocks, Return opens the focused one.
// Layered synths (blocks with a layer name): one button per layer at the top; the drawing shows that layer's blocks
// plus the shared ones (no layer). The choice is kept in the state ("bjSchLayer").
// G40 (S-V24): a block moves by dragging it (0.1 grid unit steps; an outline shows where, solid when it fits, dashed
// when it would cover another block, which a drop refuses; lines follow on the drop; Esc cancels); Shift+arrows nudge
// the focused block by half a unit. A click without a drag (< 3 px) still opens its module. Right-click: Reset
// layout, Factory layout, Save layout as my default, Forget my default. Positions kept through a layout::Store.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <functional>

#include "BjContrast.h"
#include "BjLayout.h"
#include "BjSchematic.h"

namespace bj {

class SchematicView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    // onOpen(layer, module title): show that module in the Simple view
    std::function<void(const std::string& layer, const std::string& section)> onOpen;
    // the shown layer changed (layer buttons)
    std::function<void()> onLayer;

    SchematicView(juce::AudioProcessorValueTreeState& state, schematic::Diagram diagram)
        : state_(state), d_(std::move(diagram))
    {
        for (auto& b : d_.blocks)
        {
            defaults_.push_back({b.x, b.y});
        }
        setWantsKeyboardFocus(true);
        setTitle("Schematic");
        for (auto& b : d_.blocks)
        {
            if (!b.layer.empty() && std::find(layers_.begin(), layers_.end(), b.layer) == layers_.end())
            {
                layers_.push_back(b.layer);
            }
        }
        const auto saved = state_.state.getProperty("bjSchLayer").toString().toStdString();
        for (size_t k = 0; k < layers_.size(); ++k)
        {
            if (layers_[k] == saved)
            {
                layer_ = (int) k;
            }
            auto* btn = layerBtns_.add(new juce::TextButton(layers_[k]));
            btn->setClickingTogglesState(false);
            btn->setTooltip("Show the " + juce::String(layers_[k]) + " layer");
            btn->onClick = [this, k] { setLayer((int) k); };
            addAndMakeVisible(btn);
        }
        updateLayerButtons();
        refresh();
        startTimerHz(10);
    }

    void setPalette(const Palette& p)
    {
        palette_ = p;
        repaint();
    }

    const schematic::Diagram& diagram() const { return d_; }

    // G40: where the block positions are kept; applies the saved ones
    void setLayoutStore(layout::Store store)
    {
        store_ = std::move(store);
        if (store_.valid())
        {
            applyLayout(store_.load());
        }
    }

    // G40: moved blocks as text ("" = all at their default place)
    std::string layoutText() const
    {
        layout::Positions p;
        for (size_t i = 0; i < d_.blocks.size(); ++i)
        {
            if (std::abs(d_.blocks[i].x - defaults_[i].first) > 0.01f ||
                std::abs(d_.blocks[i].y - defaults_[i].second) > 0.01f)
            {
                p[d_.blocks[i].id] = {d_.blocks[i].x, d_.blocks[i].y};
            }
        }
        return layout::positionsToText(p);
    }

    // layers (empty: not layered), the shown one, and its buttons' screen centres (T-V47)
    const std::vector<std::string>& layers() const { return layers_; }
    int layer() const { return layer_; }
    juce::Point<int> layerButtonCentre(int k) const
    {
        return k >= 0 && k < layerBtns_.size() ? layerBtns_[k]->getScreenBounds().getCentre()
                                               : juce::Point<int>(-1, -1);
    }
    void setLayer(int k)
    {
        if (k < 0 || k >= (int) layers_.size())
        {
            return;
        }
        layer_ = k;
        state_.state.setProperty("bjSchLayer", juce::String(layers_[(size_t) k]), nullptr);
        hoverBlock_ = hoverEdge_ = focus_ = -1;
        setTooltip({});
        updateLayerButtons();
        repaint();
        if (onLayer)
        {
            onLayer();
        }
    }
    // a block is drawn: no layers, a shared block, or one of the shown layer
    bool blockShown(size_t i) const
    {
        const auto& l = d_.blocks[i].layer;
        return layers_.empty() || l.empty() || l == layers_[(size_t) layer_];
    }
    bool edgeShown(size_t i) const
    {
        const int f = schematic::blockIndex(d_, d_.edges[i].from), t = schematic::blockIndex(d_, d_.edges[i].to);
        const bool live = !d_.edges[i].onlyWhenOn || (i < s_.edgeOn.size() && s_.edgeOn[i]);
        return live && f >= 0 && t >= 0 && blockShown((size_t) f) && blockShown((size_t) t);
    }
    const schematic::State& state() const { return s_; }

    schematic::Lookup lookup() const
    {
        return [this](const std::string& id, float& v) {
            auto* raw = state_.getRawParameterValue(juce::String(id));
            if (raw == nullptr)
            {
                return false;
            }
            v = raw->load();
            return true;
        };
    }

    // re-read the parameters; true if the drawing changed
    bool refresh()
    {
        auto n = schematic::evaluate(d_, lookup());
        if (n.edgeOn == s_.edgeOn && n.edgeSolid == s_.edgeSolid && n.blockUsed == s_.blockUsed)
        {
            return false;
        }
        s_ = std::move(n);
        repaint();
        return true;
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette_.bg);
        if (!dragging_) // the drawing does not rescale under a dragged block
        {
            computeTransform();
        }
        // dashed (switched off) first, so a solid edge on the same path (other switch position) stays on top
        for (int pass = 0; pass < 2; ++pass)
        {
            for (size_t i = 0; i < d_.edges.size(); ++i)
            {
                if (edgeShown(i) && (i < s_.edgeSolid.size() && s_.edgeSolid[i]) == (pass == 1))
                {
                    drawEdge(g, i);
                }
            }
        }
        for (size_t i = 0; i < d_.blocks.size(); ++i)
        {
            if (blockShown(i))
            {
                drawBlock(g, i);
            }
        }
        drawLegend(g);
        if (dragging_) // G40: where the dragged block would go
        {
            const auto& b = d_.blocks[(size_t) dragBlock_];
            const juce::Rectangle<float> r(ox_ + dragPos_.x * scale_, oy_ + dragPos_.y * scale_, b.width() * scale_,
                                           b.height() * scale_);
            g.setColour(palette_.text);
            if (dragFits_)
            {
                g.drawRect(r, 2.0f);
            }
            else
            {
                juce::Path p;
                p.addRectangle(r);
                juce::Path dashed;
                const float dash[] = {6.0f, 4.0f};
                juce::PathStrokeType(2.0f).createDashedStroke(dashed, p, dash, 2);
                g.fillPath(dashed);
            }
        }
    }

    void resized() override
    {
        computeTransform();
        int x = 8;
        for (auto* b : layerBtns_)
        {
            const int w = juce::jmax(70, b->getBestWidthForHeight(kLayerH - 6) + 16);
            b->setBounds(x, 4, w, kLayerH - 6);
            x += w + 6;
        }
    }

    void mouseMove(const juce::MouseEvent& e) override { setHover(e.position); }
    void mouseExit(const juce::MouseEvent&) override { setHover({-1000, -1000}); }

    // G40: right-click menu; a press on a block may start a move
    void mouseDown(const juce::MouseEvent& e) override
    {
        dragBlock_ = -1;
        dragging_ = false;
        if (e.mods.isPopupMenu())
        {
            showLayoutMenu();
            return;
        }
        setHover(e.position);
        if (hoverBlock_ >= 0)
        {
            computeTransform();
            dragBlock_ = hoverBlock_;
            const auto& b = d_.blocks[(size_t) dragBlock_];
            grab_ = {(e.position.x - ox_) / scale_ - b.x, (e.position.y - oy_) / scale_ - b.y};
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragBlock_ < 0)
        {
            return;
        }
        if (!dragging_)
        {
            if (e.getDistanceFromDragStart() < 3)
            {
                return;
            }
            dragging_ = true;
            setWantsKeyboardFocus(true);
            grabKeyboardFocus();
        }
        dragPos_ = {std::max(0.0f, layout::snap((e.position.x - ox_) / scale_ - grab_.x)),
                    std::max(0.0f, layout::snap((e.position.y - oy_) / scale_ - grab_.y))};
        dragFits_ = fits((size_t) dragBlock_, dragPos_.x, dragPos_.y);
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (dragging_)
        {
            const auto i = (size_t) dragBlock_;
            const bool ok = dragFits_;
            dragging_ = false;
            dragBlock_ = -1;
            if (ok)
            {
                moveBlock(i, dragPos_.x, dragPos_.y);
            }
            repaint();
            return;
        }
        dragBlock_ = -1;
        if (!e.mouseWasClicked())
        {
            return;
        }
        setHover(e.position);
        if (hoverBlock_ >= 0)
        {
            open((size_t) hoverBlock_);
        }
        else if (hoverEdge_ >= 0)
        {
            openEdge((size_t) hoverEdge_);
        }
    }

    bool keyPressed(const juce::KeyPress& k) override
    {
        const int n = (int) d_.blocks.size();
        if (n == 0)
        {
            return false;
        }
        const int kc = k.getKeyCode();
        if (k.getKeyCode() == juce::KeyPress::escapeKey && dragging_) // G40: cancel a move
        {
            dragging_ = false;
            dragBlock_ = -1;
            repaint();
            return true;
        }
        if (k.getModifiers().isShiftDown() && focus_ >= 0 &&
            (kc == juce::KeyPress::leftKey || kc == juce::KeyPress::rightKey || kc == juce::KeyPress::upKey ||
             kc == juce::KeyPress::downKey)) // G40: nudge the focused block
        {
            const auto i = (size_t) focus_;
            const float dx = kc == juce::KeyPress::leftKey ? -0.5f : kc == juce::KeyPress::rightKey ? 0.5f : 0.0f;
            const float dy = kc == juce::KeyPress::upKey ? -0.5f : kc == juce::KeyPress::downKey ? 0.5f : 0.0f;
            const float x = std::max(0.0f, layout::snap(d_.blocks[i].x + dx)),
                        y = std::max(0.0f, layout::snap(d_.blocks[i].y + dy));
            if (fits(i, x, y))
            {
                moveBlock(i, x, y);
            }
            return true;
        }
        const bool back = k.getModifiers().isShiftDown() || k.getKeyCode() == juce::KeyPress::leftKey ||
                          k.getKeyCode() == juce::KeyPress::upKey;
        if (k.getKeyCode() == juce::KeyPress::tabKey || k.getKeyCode() == juce::KeyPress::leftKey ||
            k.getKeyCode() == juce::KeyPress::rightKey || k.getKeyCode() == juce::KeyPress::upKey ||
            k.getKeyCode() == juce::KeyPress::downKey)
        {
            int f = focus_;
            for (int tries = 0; tries < n; ++tries)
            {
                f = f < 0 ? (back ? n - 1 : 0) : (f + (back ? n - 1 : 1)) % n;
                if (blockShown((size_t) f))
                {
                    break;
                }
            }
            focus_ = f;
            setTooltip(blockText((size_t) focus_));
            repaint();
            return true;
        }
        if (k.getKeyCode() == juce::KeyPress::returnKey && focus_ >= 0)
        {
            open((size_t) focus_);
            return true;
        }
        return false;
    }

    // screen centre of a block (T-V47 clicks it)
    juce::Point<int> blockCentre(size_t i)
    {
        computeTransform();
        return localPointToGlobal(blockRect(i).getCentre().toInt());
    }

private:
    static constexpr float kLegendH = 28.0f;
    static constexpr int kLayerH = 30;

    void updateLayerButtons()
    {
        for (int k = 0; k < layerBtns_.size(); ++k)
        {
            layerBtns_[k]->setToggleState(k == layer_, juce::dontSendNotification);
        }
    }

    void timerCallback() override { refresh(); }

    static juce::Colour unitTint(modules::Unit u, const Palette& pal)
    {
        const int i = (int) u - 1; // Unit order: Other, Vco, Noise, Vcf, Vca, Env, Lfo, Mix, Effect
        return i < 0 || i >= 8 ? pal.bg : pal.tint(Palette::unitDesign()[(size_t) i]);
    }

    void computeTransform()
    {
        float maxX = 1, maxY = 1;
        for (size_t i = 0; i < d_.blocks.size(); ++i)
        {
            if (blockShown(i))
            {
                auto& b = d_.blocks[i];
                maxX = std::max(maxX, b.x + b.width());
                maxY = std::max(maxY, b.y + b.height());
            }
        }
        const float margin = 0.6f;
        const float top = layers_.empty() ? 0.0f : (float) kLayerH;
        const float aw = (float) getWidth(),
                    ah = (float) getHeight() - kLegendH - (d_.notes.empty() ? 0.0f : 20.0f) - top;
        scale_ = std::max(4.0f, std::min(aw / (maxX + 2 * margin), ah / (maxY + 2 * margin)));
        ox_ = (aw - (maxX + 2 * margin) * scale_) * 0.5f + margin * scale_;
        oy_ = top + std::max(0.0f, (ah - (maxY + 2 * margin) * scale_) * 0.5f) + margin * scale_;
    }

    juce::Rectangle<float> blockRect(size_t i) const
    {
        auto& b = d_.blocks[i];
        return {ox_ + b.x * scale_, oy_ + b.y * scale_, b.width() * scale_, b.height() * scale_};
    }

    // port position: inputs on the left edge, outputs on the right (a triangle's outputs at its tip)
    juce::Point<float> portPos(size_t bi, const std::string& port, bool out) const
    {
        auto& b = d_.blocks[bi];
        auto r = blockRect(bi);
        auto& list = out ? b.outs : b.ins;
        const auto it = std::find(list.begin(), list.end(), port);
        const int k = it == list.end() ? 0 : (int) (it - list.begin());
        const int n = std::max<int>(1, (int) list.size());
        if (out && b.shape == schematic::Shape::Triangle && n == 1)
        {
            return {r.getRight(), r.getCentreY()};
        }
        // boxes: below the title line; triangles: the middle 60 %
        const bool tri = b.shape == schematic::Shape::Triangle;
        const float top =
            tri ? r.getY() + r.getHeight() * 0.2f : r.getY() + std::max(r.getHeight() * 0.15f, titleSize() * 2.1f);
        const float span = tri ? r.getHeight() * 0.6f : std::max(0.0f, r.getBottom() - r.getHeight() * 0.12f - top);
        const float y = n == 1 ? r.getCentreY() : top + span * (float) k / (float) (n - 1);
        if (!out)
        {
            return {r.getX(), y};
        }
        float x = r.getRight();
        if (b.shape == schematic::Shape::Triangle) // on the slanted edge
        {
            x = r.getX() + r.getWidth() * (1.0f - std::abs(y - r.getCentreY()) / (r.getHeight() * 0.5f));
        }
        return {x, y};
    }

    juce::Path edgePath(size_t i) const
    {
        juce::Path p;
        auto& e = d_.edges[i];
        const int f = schematic::blockIndex(d_, e.from), t = schematic::blockIndex(d_, e.to);
        if (f < 0 || t < 0)
        {
            return p;
        }
        const auto a = portPos((size_t) f, e.fromPort, true), b = portPos((size_t) t, e.toPort, false);
        const float dx = std::max(1.2f * scale_, std::abs(b.x - a.x) * 0.45f);
        p.startNewSubPath(a);
        p.cubicTo(a.x + dx, a.y, b.x - dx, b.y, b.x, b.y);
        return p;
    }

    void drawEdge(juce::Graphics& g, size_t i)
    {
        const auto p = edgePath(i);
        const bool solid = s_.edgeSolid.empty() ? false : s_.edgeSolid[i];
        const float w = (int) i == hoverEdge_ ? 3.0f : 1.6f;
        g.setColour(palette_.text);
        if (solid)
        {
            g.strokePath(p, juce::PathStrokeType(w));
        }
        else
        {
            juce::Path dashed;
            const float dl[] = {6.0f, 5.0f};
            juce::PathStrokeType(w).createDashedStroke(dashed, p, dl, 2);
            g.fillPath(dashed);
        }
    }

    void drawBlock(juce::Graphics& g, size_t i)
    {
        auto& b = d_.blocks[i];
        const auto r = blockRect(i);
        const bool used = s_.blockUsed.empty() ? true : s_.blockUsed[i];
        juce::Path outline;
        switch (b.shape)
        {
            case schematic::Shape::Triangle:
                outline.addTriangle(r.getTopLeft(), {r.getRight(), r.getCentreY()}, r.getBottomLeft());
                break;
            case schematic::Shape::Out:
                outline.addEllipse(r);
                break;
            case schematic::Shape::Env:
            case schematic::Shape::Keys:
            case schematic::Shape::Noise:
            case schematic::Shape::Box:
                outline.addRectangle(r);
                break;
        }
        g.setColour(unitTint(b.unit, palette_));
        g.fillPath(outline);
        g.setColour(palette_.text);
        const float w = ((int) i == hoverBlock_ || (int) i == focus_) ? 3.0f : 1.6f;
        if (used)
        {
            g.strokePath(outline, juce::PathStrokeType(w));
        }
        else
        {
            juce::Path dashed;
            const float dl[] = {7.0f, 5.0f};
            juce::PathStrokeType(w).createDashedStroke(dashed, outline, dl, 2);
            g.fillPath(dashed);
        }
        if ((int) i == focus_ && hasKeyboardFocus(false))
        {
            g.setColour(palette_.accent);
            g.drawRect(r.expanded(4.0f), 2.0f);
            g.setColour(palette_.text);
        }
        drawSymbol(g, b, r);
        // ports and their names
        const float fs = portFontSize();
        const float pr = juce::jlimit(3.0f, 6.0f, scale_ * 0.09f);
        // a triangle's output names sit between two wires: no taller than that gap
        float tfs = fs;
        if (b.shape == schematic::Shape::Triangle && b.outs.size() > 2)
        {
            tfs = juce::jlimit(8.0f, fs, r.getHeight() * 0.6f / (float) (b.outs.size() - 1) * 0.85f);
        }
        g.setFont(juce::Font(fs));
        for (int side = 0; side < 2; ++side)
        {
            const bool out = side == 1;
            for (auto& port : out ? b.outs : b.ins)
            {
                const auto pp = portPos(i, port, out);
                g.setColour(palette_.bg);
                g.fillEllipse(pp.x - pr, pp.y - pr, 2 * pr, 2 * pr);
                g.setColour(palette_.text);
                g.drawEllipse(pp.x - pr, pp.y - pr, 2 * pr, 2 * pr, 1.4f);
                if (b.shape == schematic::Shape::Out ||
                    (out && b.outs.size() == 1 && b.shape != schematic::Shape::Keys))
                {
                    continue;
                }
                const float tw = scale_ * 1.1f;
                if (out && b.shape == schematic::Shape::Triangle)
                {
                    // outside the slanted edge: above the wire in the upper half, below it in the lower
                    // half (the edge leans away there), so neither the edge nor the title is crossed
                    const bool below = pp.y > r.getCentreY() + 0.5f;
                    const float ly = below ? pp.y + tfs * 0.1f : pp.y - tfs * 1.15f;
                    g.setFont(juce::Font(tfs));
                    g.drawText(juce::String(port), juce::Rectangle<float>(pp.x + pr + 1, ly, tw, tfs * 1.1f),
                               juce::Justification::centredLeft, false);
                    g.setFont(juce::Font(fs));
                    continue;
                }
                const auto box = out ? juce::Rectangle<float>(pp.x - pr - 2 - tw, pp.y - fs * 0.6f, tw, fs * 1.2f)
                                     : juce::Rectangle<float>(pp.x + pr + 2, pp.y - fs * 0.6f, tw, fs * 1.2f);
                g.drawText(juce::String(port), box,
                           out ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
            }
        }
    }

    float titleSize() const { return juce::jlimit(11.0f, 18.0f, scale_ * 0.36f); }
    float portFontSize() const { return juce::jlimit(10.0f, 14.0f, scale_ * 0.26f); }

    // the title split into n lines (1 or 2) at the space that gives the narrowest widest line;
    // words are never broken
    static juce::StringArray titleLines(const juce::String& title, int n, const juce::Font& f)
    {
        juce::StringArray out;
        if (n <= 1 || !title.containsChar(' '))
        {
            out.add(title);
            return out;
        }
        int best = -1;
        float bestW = 1e9f;
        for (int k = title.indexOfChar(' '); k >= 0; k = title.indexOfChar(k + 1, ' '))
        {
            const float w = std::max(f.getStringWidthFloat(title.substring(0, k).trim()),
                                     f.getStringWidthFloat(title.substring(k + 1).trim()));
            if (w < bestW)
            {
                bestW = w, best = k;
            }
        }
        out.add(title.substring(0, best).trim());
        out.add(title.substring(best + 1).trim());
        return out;
    }

    // fit a title: largest font first, then 1 line before 2; each line may be squeezed to 70 %.
    // areaFor(lines, size) gives the room for that many lines (a triangle is wider for one line).
    template <typename AreaFn>
    void drawTitleFit(juce::Graphics& g, const juce::String& title, AreaFn areaFor, juce::Justification just,
                      int maxLines)
    {
        constexpr float minScale = 0.7f;
        float size = titleSize();
        juce::StringArray lines;
        juce::Rectangle<float> area;
        float scale = minScale;
        bool fitted = false;
        for (; size >= 9.0f && !fitted; size -= 0.5f)
        {
            const juce::Font f(size, juce::Font::bold);
            for (int n = 1; n <= maxLines && !fitted; ++n)
            {
                if (n > 1 && !title.containsChar(' '))
                {
                    break;
                }
                lines = titleLines(title, n, f);
                area = areaFor(n, size);
                float w = 0;
                for (auto& l : lines)
                {
                    w = std::max(w, f.getStringWidthFloat(l));
                }
                fitted = (float) n * size * 1.15f <= area.getHeight() + 0.5f && w * minScale <= area.getWidth();
            }
        }
        if (fitted)
        {
            size += 0.5f; // undo the loop's last step
        }
        else // floor: 9 pt, squeezed further, in as many lines as allowed
        {
            size = 9.0f;
            const int n = title.containsChar(' ') ? maxLines : 1;
            lines = titleLines(title, n, juce::Font(size, juce::Font::bold));
            area = areaFor(n, size);
            scale = 0.5f;
        }
        g.setFont(juce::Font(size, juce::Font::bold));
        const float lh = size * 1.15f;
        auto y = area.getCentreY() - lh * (float) lines.size() * 0.5f;
        for (auto& l : lines)
        {
            g.drawFittedText(l, juce::Rectangle<float>(area.getX(), y, area.getWidth(), lh).toNearestInt(), just, 1,
                             scale);
            y += lh;
        }
        g.setFont(juce::Font(titleSize(), juce::Font::bold));
    }

    void drawTitle(juce::Graphics& g, const juce::String& title, juce::Rectangle<float> area, juce::Justification just,
                   int lines)
    {
        drawTitleFit(g, title, [area](int, float) { return area; }, just, lines);
    }

    void drawSymbol(juce::Graphics& g, const schematic::Block& b, juce::Rectangle<float> r)
    {
        const float ts = titleSize();
        g.setColour(palette_.text);
        g.setFont(juce::Font(ts, juce::Font::bold));
        const juce::String title(b.title);
        switch (b.shape)
        {
            case schematic::Shape::Triangle:
            {
                // title right of the input names, where the triangle is still tall enough
                float lw = 0;
                const juce::Font pf(portFontSize());
                for (auto& in : b.ins)
                {
                    lw = std::max(lw, pf.getStringWidthFloat(juce::String(in)));
                }
                const float left = r.getX() + std::max(r.getWidth() * 0.18f, lw + 12.0f);
                // right edge: where the triangle is still as tall as the text lines plus a margin
                auto areaFor = [r, left](int n, float size) {
                    const float hb = (float) n * size * 1.15f;
                    const float right = std::min(r.getRight() - r.getWidth() * 0.08f,
                                                 r.getX() + r.getWidth() * (1.0f - (hb + 4.0f) / r.getHeight()));
                    return juce::Rectangle<float>(left, r.getCentreY() - hb * 0.5f, std::max(0.0f, right - left), hb);
                };
                drawTitleFit(g, title, areaFor, juce::Justification::centredLeft, 2);
                break;
            }
            case schematic::Shape::Out:
                g.drawFittedText(title, r.reduced(2).toNearestInt(), juce::Justification::centred, 1, 0.7f);
                break;
            case schematic::Shape::Env:
            {
                drawTitle(g, title, r.reduced(scale_ * 0.12f).withHeight(ts * 1.3f), juce::Justification::centredLeft,
                          1);
                auto a =
                    juce::Rectangle<float>(r.getX() + r.getWidth() * 0.4f, r.getY() + ts * 1.5f, r.getWidth() * 0.45f,
                                           r.getHeight() - ts * 1.5f - r.getHeight() * 0.15f);
                juce::Path adsr;
                adsr.startNewSubPath(a.getBottomLeft());
                adsr.lineTo(a.getX() + a.getWidth() * 0.2f, a.getY());
                adsr.lineTo(a.getX() + a.getWidth() * 0.4f, a.getY() + a.getHeight() * 0.45f);
                adsr.lineTo(a.getX() + a.getWidth() * 0.75f, a.getY() + a.getHeight() * 0.45f);
                adsr.lineTo(a.getBottomRight());
                g.strokePath(adsr, juce::PathStrokeType(1.5f));
                break;
            }
            case schematic::Shape::Noise:
            {
                drawTitle(g, title, r.reduced(scale_ * 0.12f).withHeight(ts * 1.3f), juce::Justification::centredLeft,
                          1);
                auto a = r.reduced(r.getWidth() * 0.15f, r.getHeight() * 0.2f)
                             .withTrimmedTop(ts * 0.8f)
                             .withTrimmedRight(r.getWidth() * 0.2f);
                juce::Path n;
                juce::Random rnd(7);
                n.startNewSubPath(a.getX(), a.getCentreY());
                for (int k = 1; k <= 24; ++k)
                {
                    n.lineTo(a.getX() + a.getWidth() * (float) k / 24.0f, a.getY() + a.getHeight() * rnd.nextFloat());
                }
                g.strokePath(n, juce::PathStrokeType(1.0f));
                break;
            }
            case schematic::Shape::Keys:
            {
                drawTitle(g, title, r.reduced(scale_ * 0.12f).withHeight(ts * 1.3f), juce::Justification::centredLeft,
                          1);
                auto a = r.reduced(r.getWidth() * 0.1f, r.getHeight() * 0.15f)
                             .withTrimmedTop(ts)
                             .withWidth(r.getWidth() * 0.4f);
                g.drawRect(a, 1.2f);
                for (int k = 1; k < 5; ++k)
                {
                    g.drawVerticalLine((int) (a.getX() + a.getWidth() * (float) k / 5.0f), a.getY(), a.getBottom());
                }
                for (int k : {1, 2, 4})
                {
                    g.fillRect(a.getX() + a.getWidth() * ((float) k / 5.0f - 0.07f), a.getY(), a.getWidth() * 0.14f,
                               a.getHeight() * 0.6f);
                }
                break;
            }
            case schematic::Shape::Box:
                if (b.ins.empty() && b.outs.size() <= 1) // no port names: the whole box
                {
                    drawTitle(g, title, r.reduced(4), juce::Justification::centred, 2);
                }
                else // above the ports (portPos starts them below this band)
                {
                    const float band = std::max(r.getHeight() * 0.15f, ts * 2.1f) - ts * 0.55f;
                    drawTitle(g, title, r.reduced(4, 0).withTrimmedTop(2).withHeight(band - 2),
                              juce::Justification::centred, 1);
                }
                break;
        }
    }

    void drawLegend(juce::Graphics& g)
    {
        const float fs = 13.0f;
        g.setFont(juce::Font(fs));
        g.setColour(palette_.text);
        float y = (float) getHeight() - kLegendH - (d_.notes.empty() ? 0.0f : 20.0f);
        auto row = juce::Rectangle<float>(10, y, (float) getWidth() - 20, kLegendH);
        auto item = [&](bool solid, const juce::String& text) {
            auto line = row.removeFromLeft(40).withSizeKeepingCentre(36, 2);
            juce::Path p;
            p.startNewSubPath(line.getX(), line.getCentreY());
            p.lineTo(line.getRight(), line.getCentreY());
            if (solid)
            {
                g.strokePath(p, juce::PathStrokeType(1.6f));
            }
            else
            {
                juce::Path dashed;
                const float dl[] = {6.0f, 5.0f};
                juce::PathStrokeType(1.6f).createDashedStroke(dashed, p, dl, 2);
                g.fillPath(dashed);
            }
            g.drawText(text, row.removeFromLeft(300), juce::Justification::centredLeft, false);
        };
        item(true, "signal flows (switch on, level above 0)");
        item(false, "off: a switch or level, or nothing after it is used");
        g.drawText("click a block: its controls", row, juce::Justification::centredRight, false);
        if (!d_.notes.empty())
        {
            juce::StringArray notes;
            for (auto& n : d_.notes)
            {
                notes.add(juce::String(n));
            }
            g.drawText(notes.joinIntoString("  |  "),
                       juce::Rectangle<float>(10, y + kLegendH, (float) getWidth() - 20, 20),
                       juce::Justification::centredLeft, true);
        }
    }

    juce::String blockText(size_t i) const
    {
        auto& b = d_.blocks[i];
        juce::String t(b.title);
        if (!s_.blockUsed.empty() && !s_.blockUsed[i])
        {
            t << " (not used: nothing after it is on)";
        }
        if (!b.section.empty())
        {
            t << "\nClick: its controls (" << juce::String(b.section) << ")";
        }
        return t;
    }

    juce::String edgeText(size_t i)
    {
        auto& e = d_.edges[i];
        juce::String t = juce::String(e.from) + " " + e.fromPort + " -> " + e.to + " " + e.toPort;
        if (!e.label.empty())
        {
            t << "\n" << juce::String(e.label);
        }
        auto look = lookup();
        for (auto& c : e.when)
        {
            float v = 0;
            juce::String now = "?";
            if (auto* p = state_.getParameter(juce::String(c.param)))
            {
                now = p->getName(64) + " = " + p->getCurrentValueAsText();
            }
            look(c.param, v);
            t << "\n" << now << (c.holds(v) ? "" : "  (path off)");
        }
        if (!s_.edgeSolid.empty() && s_.edgeOn[i] && !s_.edgeSolid[i])
        {
            t << "\nThe block it feeds is not used";
        }
        const auto& sec = e.section.empty() ? sectionOfBlock(e.to) : e.section;
        if (!sec.empty())
        {
            t << "\nClick: its controls (" << juce::String(sec) << ")";
        }
        return t;
    }

    std::string sectionOfBlock(const std::string& id) const
    {
        const int b = schematic::blockIndex(d_, id);
        return b < 0 ? std::string() : d_.blocks[(size_t) b].section;
    }

    void setHover(juce::Point<float> pos)
    {
        int hb = -1, he = -1;
        for (size_t i = d_.blocks.size(); i-- > 0;)
        {
            if (blockShown(i) && blockRect(i).contains(pos))
            {
                hb = (int) i;
                break;
            }
        }
        if (hb < 0)
        {
            float best = 6.0f;
            for (size_t i = 0; i < d_.edges.size(); ++i)
            {
                if (!edgeShown(i))
                {
                    continue;
                }
                juce::Point<float> np;
                edgePath(i).getNearestPoint(pos, np);
                const float dist = np.getDistanceFrom(pos);
                if (dist < best)
                {
                    best = dist;
                    he = (int) i;
                }
            }
        }
        if (hb != hoverBlock_ || he != hoverEdge_)
        {
            hoverBlock_ = hb;
            hoverEdge_ = he;
            setTooltip(hb >= 0 ? blockText((size_t) hb) : he >= 0 ? edgeText((size_t) he) : juce::String());
            setMouseCursor((hb >= 0 && !d_.blocks[(size_t) hb].section.empty()) || he >= 0
                               ? juce::MouseCursor::PointingHandCursor
                               : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void open(size_t i)
    {
        auto& b = d_.blocks[i];
        if (!b.section.empty() && onOpen)
        {
            onOpen(b.opens(), b.section);
        }
    }

    void openEdge(size_t i)
    {
        auto& e = d_.edges[i];
        const int t = schematic::blockIndex(d_, e.to);
        const std::string layer = !e.layer.empty() ? e.layer : t < 0 ? std::string() : d_.blocks[(size_t) t].opens();
        const auto sec = e.section.empty() ? sectionOfBlock(e.to) : e.section;
        if (!sec.empty() && onOpen)
        {
            onOpen(layer, sec);
        }
    }

    // ---- G40: moving blocks ----

    // block i at (x, y) covers no block drawn together with it (its layer's and the shared ones; a shared block:
    // every block); touching is fine
    bool fits(size_t i, float x, float y) const
    {
        const auto& b = d_.blocks[i];
        const layout::Rect r{x, y, b.width(), b.height()};
        for (size_t k = 0; k < d_.blocks.size(); ++k)
        {
            const auto& o = d_.blocks[k];
            if (k == i || (!b.layer.empty() && !o.layer.empty() && o.layer != b.layer))
            {
                continue;
            }
            if (layout::overlaps(r, {o.x, o.y, o.width(), o.height()}))
            {
                return false;
            }
        }
        return true;
    }

    void moveBlock(size_t i, float x, float y)
    {
        d_.blocks[i].x = x;
        d_.blocks[i].y = y;
        if (store_.valid())
        {
            store_.save(layoutText());
        }
        layoutReport();
        repaint();
    }

    void applyLayout(const std::string& text)
    {
        const auto p = layout::positionsFromText(text);
        for (size_t i = 0; i < d_.blocks.size(); ++i)
        {
            d_.blocks[i].x = defaults_[i].first;
            d_.blocks[i].y = defaults_[i].second;
        }
        // saved positions one by one, each only where it fits (a block added in a later version may sit there)
        for (size_t i = 0; i < d_.blocks.size(); ++i)
        {
            const auto it = p.find(d_.blocks[i].id);
            if (it != p.end() && fits(i, it->second.first, it->second.second))
            {
                d_.blocks[i].x = it->second.first;
                d_.blocks[i].y = it->second.second;
            }
        }
        layoutReport();
        repaint();
    }

    void showLayoutMenu()
    {
        juce::PopupMenu m;
        const bool own = store_.valid() && !store_.myDefault().empty();
        m.addItem(10, own ? "Reset layout (my default)" : "Reset layout", store_.valid());
        if (own)
        {
            m.addItem(11, "Factory layout");
        }
        m.addItem(12, "Save layout as my default", store_.valid());
        m.addItem(13, "Forget my default", own);
        juce::Component::SafePointer<SchematicView> self(this);
        m.showMenuAsync(juce::PopupMenu::Options(), [self](int r) {
            if (self == nullptr || r == 0)
            {
                return;
            }
            auto& st = self->store_;
            if (r == 10 || r == 11)
            {
                self->applyLayout(r == 10 ? st.myDefault() : std::string());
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
        });
    }

    // T-V60: with BRISBANE_SIMPLE_REPORT=1: the moved blocks after each change ("BRISBANE_LAYOUT schematic pos=...")
    void layoutReport() const
    {
        if (juce::SystemStats::getEnvironmentVariable("BRISBANE_SIMPLE_REPORT", {}) == "1")
        {
            std::fprintf(stderr, "BRISBANE_LAYOUT schematic pos=%s\n", layoutText().c_str());
        }
    }

    layout::Store store_;
    std::vector<std::pair<float, float>> defaults_; // the diagram's own block positions
    int dragBlock_ = -1;
    bool dragging_ = false, dragFits_ = false;
    juce::Point<float> grab_, dragPos_;

    juce::AudioProcessorValueTreeState& state_;
    schematic::Diagram d_;
    schematic::State s_;
    Palette palette_{4.5};
    float scale_ = 40, ox_ = 0, oy_ = 0;
    int hoverBlock_ = -1, hoverEdge_ = -1, focus_ = -1;
    std::vector<std::string> layers_;
    int layer_ = 0;
    juce::OwnedArray<juce::TextButton> layerBtns_;
};

} // namespace bj
