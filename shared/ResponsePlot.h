// Reluctant Astronaut Acoustics - simple frequency-response plot (log frequency axis, dB).
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <rc/dsp.h>

namespace obp {

namespace colours
{
    const juce::Colour background { 0xff1d1f21 }, panel { 0xff26292c }, grid { 0xff3a3e42 }, text { 0xffd8dadc },
                       dim { 0xff8a9096 }, left { 0xff5aa9e6 }, right { 0xffe68a5a }, target { 0xffe8e8e8 },
                       corr { 0xff7fd18b }, warn { 0xffe6c35a }, bad { 0xffe65a5a }, good { 0xff7fd18b };
}

class ResponsePlot : public juce::Component
{
public:
    struct Curve { juce::String name; juce::Colour colour; std::vector<double> freqs, db; bool dashed = false; float thickness = 1.6f; };
    struct Marker { double hz; juce::String label; };
    // Draggable EQ points. Drag = frequency and gain, mouse wheel = width, double-click = reset.
    struct Node { double hz = 1000, db = 0; bool active = false; };

    void setNodes (std::vector<Node> n) { if (dragging < 0) { nodes = std::move (n); repaint(); } }
    void setNodeLimits (double maxDb) { nodeMaxDb = maxDb; }
    int getSelectedNode() const { return selected; }
    std::function<void (int)> onNodeDragStart, onNodeDragEnd, onNodeReset, onNodeSelected;
    std::function<void (int, double hz, double db)> onNodeDragged;
    std::function<void (int, double wheelDelta)> onNodeWheel;

    void setCurves (std::vector<Curve> c) { curves = std::move (c); repaint(); }
    void setMarkers (std::vector<Marker> m) { markers = std::move (m); repaint(); }
    void setRange (double lo, double hi) { dbLo = lo; dbHi = hi; repaint(); }
    void setTitle (juce::String t) { title = std::move (t); repaint(); }

    static Curve fromGrid (const juce::String& name, juce::Colour c, const rc::LogGrid& g, const std::vector<double>& v, double offset = 0)
    {
        Curve k; k.name = name; k.colour = c;
        for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= 15 && g.f[i] <= 22000) { k.freqs.push_back (g.f[i]); k.db.push_back (v[i] + offset); }
        return k;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        auto area = getLocalBounds().toFloat().reduced (36, 18).withTrimmedBottom (4);
        plotArea = area;
        g.setFont (11.0f);
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = xFor (f);
            g.setColour (colours::grid); g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
            g.setColour (colours::dim);
            g.drawText (f >= 1000 ? juce::String (juce::roundToInt (f / 1000)) + "k" : juce::String ((int) f), (int) x - 20, (int) area.getBottom() + 1, 40, 14, juce::Justification::centred);
        }
        const double step = (dbHi - dbLo) > 30 ? 10 : 6;
        for (double d = std::ceil (dbLo / step) * step; d <= dbHi; d += step)
        {
            const float y = yFor (d);
            g.setColour (d == 0 ? colours::dim : colours::grid); g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
            g.setColour (colours::dim); g.drawText (juce::String ((int) d), 0, (int) y - 7, 32, 14, juce::Justification::centredRight);
        }
        for (auto& m : markers)
        {
            const float x = xFor (m.hz);
            g.setColour (colours::warn.withAlpha (0.35f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        }
        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        for (auto& c : curves)
        {
            juce::Path p; bool started = false;
            for (size_t i = 0; i < c.freqs.size(); ++i)
            {
                const float x = xFor (c.freqs[i]), y = yFor (c.db[i]);
                if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
            }
            g.setColour (c.colour);
            if (c.dashed)
            {
                juce::Path d; const float dash[] = { 5.0f, 4.0f };
                juce::PathStrokeType (c.thickness).createDashedStroke (d, p, dash, 2);
                g.fillPath (d);
            }
            else g.strokePath (p, juce::PathStrokeType (c.thickness));
        }
        g.restoreState();
        // Draggable tweak points
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            const float x = xFor (nodes[i].hz), y = yFor (nodes[i].db);
            const bool sel = (int) i == selected;
            const float rad = sel ? 9.0f : 7.5f;
            g.setColour (colours::panel); g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
            g.setColour (nodes[i].active || sel ? colours::warn : colours::warn.withAlpha (0.55f));
            if (nodes[i].active) g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
            g.drawEllipse (x - rad, y - rad, rad * 2, rad * 2, sel ? 2.2f : 1.5f);
            g.setColour (nodes[i].active ? colours::background : colours::warn);
            g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
            g.drawText (juce::String ((int) i + 1), (int) (x - rad), (int) (y - rad), (int) (rad * 2), (int) (rad * 2), juce::Justification::centred);
        }
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        // Legend
        float lx = area.getX() + 6;
        for (auto& c : curves)
        {
            if (c.name.isEmpty()) continue;
            g.setColour (c.colour); g.fillRect (lx, area.getY() + 6, 10.0f, 3.0f);
            g.setColour (colours::text);
            const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), c.name);
            g.drawText (c.name, (int) lx + 14, (int) area.getY() - 1, w + 4, 16, juce::Justification::centredLeft);
            lx += (float) w + 30;
        }
        if (title.isNotEmpty()) { g.setColour (colours::dim); g.drawText (title, area.toNearestInt().removeFromTop (16), juce::Justification::centredRight); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = nodeAt (e.position);
        if (dragging != selected) { selected = dragging >= 0 ? dragging : selected; if (onNodeSelected) onNodeSelected (selected); }
        if (dragging >= 0 && onNodeDragStart) onNodeDragStart (dragging);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging < 0) return;
        auto& n = nodes[(size_t) dragging];
        n.hz = juce::jlimit (20.0, 20000.0, hzFor (e.position.x));
        n.db = juce::jlimit (-nodeMaxDb, nodeMaxDb, std::round (dbFor (e.position.y) * 10.0) / 10.0);
        n.active = n.db != 0.0;
        if (onNodeDragged) onNodeDragged (dragging, n.hz, n.db);
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        const int d = dragging; dragging = -1;
        if (d >= 0 && onNodeDragEnd) onNodeDragEnd (d);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int n = nodeAt (e.position);
        if (n >= 0 && onNodeReset) onNodeReset (n);
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int n = nodeAt (e.position);
        if (n >= 0) { selected = n; if (onNodeSelected) onNodeSelected (n); if (onNodeWheel) onNodeWheel (n, w.deltaY); }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (nodeAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    int nodeAt (juce::Point<float> p) const
    {
        int best = -1; float bestD = 14.0f;
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            const float d = p.getDistanceFrom ({ xFor (nodes[i].hz), yFor (nodes[i].db) });
            if (d < bestD) { bestD = d; best = (int) i; }
        }
        return best;
    }
    double hzFor (float x) const { return 15.0 * std::pow (22000.0 / 15.0, (double) ((x - plotArea.getX()) / plotArea.getWidth())); }
    double dbFor (float y) const { return dbLo + (double) ((plotArea.getBottom() - y) / plotArea.getHeight()) * (dbHi - dbLo); }
    std::vector<Node> nodes;
    int dragging = -1, selected = -1;
    double nodeMaxDb = 6.0;
    float xFor (double f) const { return plotArea.getX() + (float) (std::log (f / 15.0) / std::log (22000.0 / 15.0)) * plotArea.getWidth(); }
    float yFor (double d) const { return plotArea.getBottom() - (float) ((d - dbLo) / (dbHi - dbLo)) * plotArea.getHeight(); }

    std::vector<Curve> curves;
    std::vector<Marker> markers;
    double dbLo = -18, dbHi = 18;
    juce::String title;
    juce::Rectangle<float> plotArea;
};

} // namespace obp
