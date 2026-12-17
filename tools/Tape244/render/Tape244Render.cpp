// Tape-244: renders the iPhone app's two pages with the Artifacts suite's own drawing code (mock-ups).
//
// It builds on Deck RA-1's renderer (which compiles the suite editor in), so the plate, its print and wear, the screws,
// the brackets, the keys, the lamps, the drums, the knobs and the faders are the very same code as on the plug-ins and Deck.
//   Tape244Render mock <dir>     writes Tape244-page1.png (the tape) and Tape244-page2.png (one track, all of it)
//   Tape244Render assets <dir>   what the web app is drawn from: backgrounds, sprites, layout.json, icons
#define main deckRenderMain
#include "../../Deck/render/DeckRender.cpp"
#undef main

namespace Tape
{
using namespace juce;
using namespace Deck;
using Deck::Layout;

static KintsugiLookAndFeel& lnf() { static KintsugiLookAndFeel lf; return lf; }

struct KnobDef { String name; Point<float> c; float size; float value; String kind; StringArray marks; String id; };
struct FaderDef { Point<float> top; float height; float value; bool scale; String name; String id; };

// a knob as the plug-ins draw it, at its place on the plate
static void paintKnob (Graphics& g, const KnobDef& k)
{
    Slider s (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox);
    s.setLookAndFeel (&lnf());
    s.setRange (0.0, 1.0); s.setValue (k.value, dontSendNotification);
    if (k.kind == "brass") s.getProperties().set ("brass", true);
    s.setSize ((int) k.size, (int) k.size);
    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::translation (k.c.x - k.size * 0.5f, k.c.y - k.size * 0.5f));
    s.paintEntireComponent (g, false);
    s.setLookAndFeel (nullptr);
}

// the printed scale and name of each knob (worn with the rest of the print), as on the plug-ins
static void printKnobs (Graphics& pg, const std::vector<KnobDef>& knobs)
{
    std::vector<std::unique_ptr<Slider>> sliders;
    std::vector<std::pair<Rectangle<int>, Slider*>> rects;
    std::vector<String> names; std::vector<StringArray> labels; std::vector<int> steps;
    for (auto& k : knobs)
    {
        sliders.push_back (std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox));
        const auto r = Rectangle<float> (k.size, k.size).withCentre (k.c).toNearestInt();
        rects.push_back ({ r, sliders.back().get() });
        names.push_back (k.name); labels.push_back (k.marks); steps.push_back (0);
    }
    drawPrint (pg, rects, names, labels, steps);
}

// a track fader: the Console's slot and oxblood cap, with a small printed scale
static void paintFader (Graphics& g, const FaderDef& f)
{
    Slider s (Slider::LinearVertical, Slider::NoTextBox);
    s.setLookAndFeel (&lnf()); s.getProperties().set ("fader", true);
    s.setRange (0.0, 1.0); s.setValue (f.value, dontSendNotification);
    s.setSize (60, (int) f.height);
    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::translation (f.top.x - 30.0f, f.top.y));
    s.paintEntireComponent (g, false);
    s.setLookAndFeel (nullptr);
}
static void printFaderScale (Graphics& pg, const FaderDef& f, bool numbers)
{
    const float top = f.top.y + (float) ::Layout::faderThumb, len = f.height - 2.0f * (float) ::Layout::faderThumb;
    const float cx = f.top.x;
    const float marks[] = { 1.0f, 0.82f, 0.64f, 0.46f, 0.28f, 0.0f };
    const char* db[] = { "+6", "0", "-6", "-12", "-24", "" };
    for (int i = 0; i < 6; ++i)
    {
        const float yy = top + (1.0f - marks[i]) * len;
        const bool zero = i == 1;
        pg.fillRect (cx - (zero ? 22.0f : 20.0f), yy - 0.6f, zero ? 9.0f : 7.0f, 1.2f);
        if (numbers && db[i][0] != 0)
        {
            pg.setFont (KintsugiFonts::serif (8.0f, zero));
            pg.drawText (db[i], Rectangle<float> (cx - 50.0f, yy - 5.0f, 26.0f, 10.0f), Justification::centredRight);
        }
    }
    if (f.name.isNotEmpty())
    {
        pg.setFont (KintsugiFonts::serif (10.0f).withExtraKerningFactor (0.14f));
        pg.drawText (f.name, Rectangle<float> (cx - 50.0f, f.top.y - 14.0f, 100.0f, 12.0f), Justification::centred);
    }
}

// a strip of masking tape with the track's name in marker, stuck on a little crooked
static void paintTape (Graphics& g, Point<float> c, float w, const String& name, float tilt, int seed)
{
    Random r (seed);
    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::rotation (tilt * MathConstants<float>::pi / 180.0f, c.x, c.y));
    const auto b = Rectangle<float> (w, 17.0f).withCentre (c);
    Path p;   // torn ends
    p.startNewSubPath (b.getX() + 1.0f, b.getY());
    p.lineTo (b.getRight() - 1.0f, b.getY());
    for (int i = 0; i <= 6; ++i) p.lineTo (b.getRight() + (r.nextFloat() - 0.5f) * 2.2f, b.getY() + b.getHeight() * (float) i / 6.0f);
    p.lineTo (b.getX() + 1.0f, b.getBottom());
    for (int i = 6; i >= 0; --i) p.lineTo (b.getX() + (r.nextFloat() - 0.5f) * 2.2f, b.getY() + b.getHeight() * (float) i / 6.0f);
    p.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.25f)); g.fillPath (p, AffineTransform::translation (0.6f, 1.2f));
    g.setGradientFill (ColourGradient (Colour (0xffefe1b6), b.getX(), b.getY(), Colour (0xffd8c48e), b.getRight(), b.getBottom(), false));
    g.fillPath (p);
    for (int i = 0; i < 40; ++i)   // the crepe of the paper
    {
        g.setColour (Colours::black.withAlpha (0.03f + 0.03f * r.nextFloat()));
        const float x = b.getX() + r.nextFloat() * b.getWidth();
        g.drawLine (x, b.getY(), x + (r.nextFloat() - 0.5f) * 2.0f, b.getBottom(), 0.5f);
    }
    if (name.isNotEmpty())
    {
        g.setColour (Colour (0xff15130f));
        g.setFont (Font (FontOptions ("DejaVu Sans", 12.0f, Font::bold | Font::italic)));
        g.drawText (name, b.translated (0.0f, 0.5f), Justification::centred);
    }
}

// the cassette in its window: a brass-framed window (as round Duality's words) and an old C-60 in it: a smoky shell
// with five screws, a yellowed label with 70s stripes and the song in pen, the reels through the label's window,
// and below, the head opening with the brown tape running across it
struct CassetteGeom { Rectangle<float> sh, lab, rw; float ly, bh, hub; Point<float> hubs[2]; };
// the cassette is drawn at one size (a window 112 high) and scaled to its place, so it keeps its proportions at any size
static constexpr float cassetteRefH = 112.0f;
static CassetteGeom cassetteGeomRef (Rectangle<float> win)
{
    CassetteGeom c;
    c.sh = win.reduced (3.0f, 2.5f);   // (the cassette fills its place: no frame round it now)
    c.bh = c.sh.getHeight() * 0.2f;
    c.lab = Rectangle<float> (c.sh.getX() + 8.0f, c.sh.getY() + 4.0f, c.sh.getWidth() - 16.0f, c.sh.getHeight() - c.bh - 9.0f);
    c.ly = c.lab.getY() + 33.0f;
    c.rw = Rectangle<float> (c.lab.getX() + c.lab.getWidth() * 0.18f, c.ly + 4.0f, c.lab.getWidth() * 0.64f, c.lab.getBottom() - c.ly - 7.0f);
    c.hubs[0] = { c.rw.getX() + c.rw.getWidth() * 0.22f, c.rw.getCentreY() };
    c.hubs[1] = { c.rw.getRight() - c.rw.getWidth() * 0.22f, c.rw.getCentreY() };
    c.hub = c.rw.getHeight() * 0.36f;
    return c;
}
static CassetteGeom cassetteGeom (Rectangle<float> win)   // (where things are on the plate)
{
    const float k = win.getHeight() / cassetteRefH;
    auto c = cassetteGeomRef ({ 0.0f, 0.0f, win.getWidth() / k, cassetteRefH });
    const auto T = AffineTransform::scale (k).translated (win.getX(), win.getY());
    auto R = [&] (Rectangle<float> r) { return r.transformedBy (T); };
    c.sh = R (c.sh); c.lab = R (c.lab); c.rw = R (c.rw);
    c.ly = win.getY() + c.ly * k; c.bh *= k; c.hub *= k;
    for (auto& h : c.hubs) h = h.transformedBy (T);
    return c;
}
// the cassette's types: each its own shell, label, hubs and tape (and, in the app, its own sound)
struct CassetteStyle
{
    String type, bias, length;
    Colour shellA, shellB, trap, labA, labB, ink, packA, packB, hub, hubCore;
    std::vector<Colour> stripes;
    int teeth; float spots; bool brushed, clear;
    std::vector<std::pair<Colour, float>> bands = {};   // bold bands across the label's lower half, top down (heights)
    Colour surround = Colours::transparentBlack;        // a coloured surround round the window
    Colour rule = Colour (0xff7d8fb0);
    String name = {};                 // what the drawer calls it
    int sound = -1;                   // which sound it has (0 normal, 1 chrome, 2 metal, 3 bargain; -1: its own index)
    bool paper = true;                // a paper label (or the artwork printed straight on the shell)
    float wear = 0.0f;                // how used it looks
    std::function<void (Graphics&, const struct CassetteArt&, Random&)> art = {};
    int loopSeconds = 0;              // an endless loop cassette (0: an ordinary one)
};
struct CassetteArt { Rectangle<float> sh, lab, rw; float ly; bool sideB; };
static Font sansFont (float h, const char* family = "Fira Sans", bool bold = true)
{
    return Font (FontOptions (family, h, bold ? Font::bold : Font::plain));
}
// a used cassette: the print faded and yellowed, scuffs on the shell, grime in the corners
static void wearCassette (Graphics& g, Rectangle<float> sh, Rectangle<float> lab, float wear, Random& r)
{
    g.setColour (Colour (0xfff1e6c6).withAlpha (0.16f * wear)); g.fillRoundedRectangle (lab, 2.0f);
    for (int i = 0; i < (int) (40 * wear); ++i)
    {
        const Point<float> a (sh.getX() + r.nextFloat() * sh.getWidth(), sh.getY() + r.nextFloat() * sh.getHeight());
        const float len = 3.0f + r.nextFloat() * 14.0f, ang = r.nextFloat() * MathConstants<float>::pi;
        g.setColour (Colours::white.withAlpha (0.06f + 0.14f * r.nextFloat() * wear));
        g.drawLine (Line<float> (a, a.getPointOnCircumference (len, ang)), 0.3f + 0.3f * r.nextFloat());
    }
    for (int i = 0; i < (int) (120 * wear); ++i)
    {
        const Point<float> p (sh.getX() + r.nextFloat() * sh.getWidth(), sh.getY() + r.nextFloat() * sh.getHeight());
        g.setColour (Colour (0xff3b2c18).withAlpha (0.05f + 0.12f * r.nextFloat() * wear));
        g.fillEllipse (Rectangle<float> (0.4f + r.nextFloat() * 1.4f, 0.4f + r.nextFloat() * 1.2f).withCentre (p));
    }
    g.setColour (Colours::black.withAlpha (0.10f * wear)); g.drawRoundedRectangle (lab.reduced (0.5f), 2.0f, 1.2f);
}
// ---- the extra looks: each an invented maker's cassette, some well used
static void sideMark (Graphics& g, Point<float> c, bool sideB, Colour ink, float d = 9.0f, Colour fill = Colours::transparentBlack)
{
    if (fill.getAlpha() > 0) { g.setColour (fill); g.fillEllipse (Rectangle<float> (d, d).withCentre (c)); }
    g.setColour (ink); g.drawEllipse (Rectangle<float> (d, d).withCentre (c), 0.8f);
    g.setFont (KintsugiFonts::serif (d * 0.75f, true)); g.drawText (sideB ? "B" : "A", Rectangle<float> (d, d).withCentre (c.translated (0.0f, 0.3f)), Justification::centred);
}
static void windowScale (Graphics& g, Rectangle<float> rw, Colour ink)   // 100 . 50 . 0 under the window
{
    g.setColour (ink.withAlpha (0.75f));
    for (int i = 0; i <= 10; ++i) { const float x = rw.getX() + 16.0f + (rw.getWidth() - 32.0f) * (float) i / 10.0f; g.fillRect (x - 0.2f, rw.getBottom() + 1.0f, 0.4f, i % 5 == 0 ? 2.2f : 1.3f); }
    g.setFont (sansFont (3.4f, "Fira Sans", false));
    const char* n[] = { "100", "50", "0" };
    for (int i = 0; i < 3; ++i) g.drawText (n[i], Rectangle<float> (12.0f, 4.0f).withCentre ({ rw.getX() + 16.0f + (rw.getWidth() - 32.0f) * (float) i * 0.5f, rw.getBottom() + 5.2f }), Justification::centred);
}
static void bigPacks (Graphics& g, const CassetteArt& a)   // a clear shell: the whole tape pack shows round the window
{
    Graphics::ScopedSaveState s (g);
    Path sp; sp.addRoundedRectangle (a.sh, 4.0f); g.reduceClipRegion (sp);
    const Point<float> l (a.rw.getX() + a.rw.getWidth() * 0.22f, a.rw.getCentreY()), rr (a.rw.getRight() - a.rw.getWidth() * 0.22f, a.rw.getCentreY());
    for (auto [c, R] : { std::pair (l, a.rw.getHeight() * 1.04f), std::pair (rr, a.rw.getHeight() * 0.78f) })
    {
        g.setGradientFill (ColourGradient (Colour (0xcc3a2a1f), c.x, c.y, Colour (0xcc17100b), c.x + R, c.y, true));
        g.fillEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c));
        g.setColour (Colours::white.withAlpha (0.05f));
        for (float q = R * 0.45f; q < R; q += 2.2f) g.drawEllipse (Rectangle<float> (q * 2, q * 2).withCentre (c), 0.35f);
    }
}
static Path slant (float x0, float y0, float x1, float y1, float w)   // a band of width w along a line
{
    Path p; const Line<float> ln (x0, y0, x1, y1);
    const auto n = Point<float> (-(y1 - y0), x1 - x0) / ln.getLength() * (w * 0.5f);
    p.startNewSubPath (Point<float> (x0, y0) + n); p.lineTo (Point<float> (x1, y1) + n); p.lineTo (Point<float> (x1, y1) - n); p.lineTo (Point<float> (x0, y0) - n); p.closeSubPath();
    return p;
}
// a coffee ring: a darker rim where it dried, a faint wash inside, a drip or two
static void coffeeRing (Graphics& g, Point<float> c, float rad, Random& r)
{
    Path rim;
    for (int i = 0; i <= 40; ++i)
    {
        const float a = (float) i / 40.0f * MathConstants<float>::twoPi, q = rad * (0.96f + 0.08f * r.nextFloat());
        const auto p = c.getPointOnCircumference (q, a);
        if (i == 0) rim.startNewSubPath (p); else rim.lineTo (p);
    }
    rim.closeSubPath();
    g.setColour (Colour (0xff8a5a2a).withAlpha (0.10f)); g.fillPath (rim);
    for (int k = 0; k < 3; ++k) { g.setColour (Colour (0xff6e4018).withAlpha (0.16f - 0.04f * (float) k)); g.strokePath (rim, PathStrokeType (1.6f - 0.4f * (float) k), AffineTransform::scale (1.0f - 0.02f * (float) k, 1.0f - 0.02f * (float) k, c.x, c.y)); }
    for (int i = 0; i < 3; ++i)
    {
        const auto p = c.getPointOnCircumference (rad * (1.1f + 0.3f * r.nextFloat()), r.nextFloat() * MathConstants<float>::twoPi);
        g.setColour (Colour (0xff6e4018).withAlpha (0.12f)); g.fillEllipse (Rectangle<float> (1.5f + r.nextFloat() * 3.0f, 1.5f + r.nextFloat() * 2.5f).withCentre (p));
    }
}
static void extraLooks (std::vector<CassetteStyle>& v)
{
    const String mu (CharPointer_UTF8 ("\xc2\xb5"));
    auto base = v[0];
    base.bands = {}; base.surround = Colours::transparentBlack; base.spots = 0.0f; base.brushed = false; base.clear = false;
    // KOMET SX: a clear, yellowed shell, cyan and pink bands slanting across it (chrome)
    { auto s = base; s.name = "KOMET SX"; s.sound = 1; s.paper = false; s.clear = true; s.wear = 0.5f;
      s.shellA = Colour (0xffcdbb7a); s.shellB = Colour (0xff8f7a3c); s.trap = Colour (0xffa18c52); s.ink = Colour (0xff2a2620); s.hub = Colour (0xfff0e6cc);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          bigPacks (g, a);
          { Graphics::ScopedSaveState c (g); g.reduceClipRegion (a.lab.toNearestInt());
            for (int k = 0; k < 4; ++k)
            {
                const float x0 = a.lab.getCentreX() + 4.0f + (float) k * 14.0f;
                g.setColour ((k < 2 ? Colour (0xff5fb7cf) : Colour (0xffc65a7d)).withAlpha (0.88f));
                g.fillPath (slant (x0, a.lab.getBottom() + 6.0f, x0 + 34.0f, a.lab.getY() - 6.0f, 10.0f));
            } }
          g.setColour (a.lab.isEmpty() ? Colours::black : Colour (0xff2a2620).withAlpha (0.8f));
          g.setFont (sansFont (10.0f, "Archivo Black").withExtraKerningFactor (0.04f));
          g.drawText ("KOMET", Rectangle<float> (a.lab.getX() + 3.0f, a.lab.getY() + 1.0f, 60.0f, 12.0f), Justification::centredLeft);
          g.setFont (sansFont (5.0f).withExtraKerningFactor (0.2f));
          g.drawText ("SX 60  HIGH BIAS", Rectangle<float> (a.lab.getX() + 4.0f, a.lab.getY() + 12.0f, 60.0f, 6.0f), Justification::centredLeft);
          sideMark (g, { a.lab.getX() + 9.0f, a.lab.getY() + 25.0f }, a.sideB, Colour (0xff2a2620));
      };
      v.push_back (s); }
    // ORBITA: a solid orange shell, two little white strips to write on, the window moulded in (normal)
    { auto s = base; s.name = "ORBITA"; s.sound = 0; s.paper = false; s.wear = 0.3f;
      s.shellA = Colour (0xffeb8a35); s.shellB = Colour (0xffc5611c); s.trap = Colour (0xffb5561a); s.ink = Colour (0xff3b2412); s.hub = Colour (0xfff4efe4); s.rule = Colour (0xff9a4a14);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          const float w = a.lab.getWidth() * 0.42f;
          for (auto x : { a.lab.getX() + 2.0f, a.lab.getRight() - w - 2.0f })
          {
              g.setColour (Colours::black.withAlpha (0.15f)); g.fillRect (x + 0.5f, a.lab.getY() + 3.0f, w, 13.0f);
              g.setColour (Colour (0xfff3eee2)); g.fillRect (x, a.lab.getY() + 2.5f, w, 13.0f);
          }
          g.setColour (Colour (0xff3b2412));
          g.setFont (sansFont (8.0f, "Anton").withExtraKerningFactor (0.12f));
          g.drawText ("ORBITA", Rectangle<float> (a.lab.getX() + 15.0f, a.lab.getY() + 3.0f, w - 14.0f, 12.0f), Justification::centredLeft);
          g.drawText ("C-60", Rectangle<float> (a.lab.getRight() - w, a.lab.getY() + 3.0f, w - 6.0f, 12.0f), Justification::centredRight);
          sideMark (g, { a.lab.getX() + 9.0f, a.lab.getY() + 9.0f }, a.sideB, Colour (0xff3b2412), 8.0f);
          const auto sr = a.rw.expanded (7.0f, 4.0f);
          g.setColour (Colour (0xffcf6c1f)); g.fillRoundedRectangle (sr, sr.getHeight() * 0.5f);
          g.setColour (Colours::black.withAlpha (0.18f)); g.drawRoundedRectangle (sr, sr.getHeight() * 0.5f, 0.7f);
          windowScale (g, a.rw.withY (a.rw.getY() - 0.5f), Colour (0xff6a300c));
      };
      v.push_back (s); }
    // POLARIS: an off-white shell gone grubby, a band of green chevrons through the window (chrome)
    { auto s = base; s.name = "POLARIS"; s.sound = 1; s.paper = false; s.wear = 0.6f;
      s.shellA = Colour (0xffe9e2d0); s.shellB = Colour (0xffc4baa2); s.trap = Colour (0xffa69c84); s.ink = Colour (0xff6a6656); s.hub = Colour (0xfff6f2e8);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          const auto band = Rectangle<float> (a.lab.getX(), a.rw.getY() - 6.0f, a.lab.getWidth(), a.rw.getHeight() + 12.0f);
          { Graphics::ScopedSaveState c (g); g.reduceClipRegion (band.toNearestInt());
            g.setColour (Colour (0xff6fb24a));
            for (float x = band.getX() - 6.0f; x < band.getRight() + 6.0f; x += 4.4f)
            {
                const bool left = x < band.getCentreX(); const float dx = left ? 4.0f : -4.0f;
                Path p; p.startNewSubPath (x, band.getY()); p.lineTo (x + dx, band.getCentreY()); p.lineTo (x, band.getBottom());
                g.strokePath (p, PathStrokeType (1.3f));
            } }
          g.fillRect (band.getX(), band.getY() - 1.2f, band.getWidth(), 0.8f); g.fillRect (band.getX(), band.getBottom() + 0.4f, band.getWidth(), 0.8f);
          const auto sr = a.rw.expanded (8.0f, 3.5f);
          g.setColour (Colour (0xffece6d6)); g.fillRoundedRectangle (sr, sr.getHeight() * 0.5f);
          g.setColour (Colours::black.withAlpha (0.12f)); g.drawRoundedRectangle (sr, sr.getHeight() * 0.5f, 0.6f);
          g.setColour (Colour (0xff6a6656).withAlpha (0.55f));
          g.setFont (sansFont (7.0f).withExtraKerningFactor (0.3f));
          g.drawText ("POLARIS", Rectangle<float> (a.lab.getX(), a.lab.getY() + 6.0f, a.lab.getWidth(), 9.0f), Justification::centred);
          g.setFont (sansFont (4.5f, "Fira Sans", false).withExtraKerningFactor (0.3f));
          g.drawText ("CHROME  C-60", Rectangle<float> (a.lab.getX(), a.lab.getY() + 15.0f, a.lab.getWidth(), 6.0f), Justification::centred);
          sideMark (g, { a.lab.getX() + 9.0f, a.lab.getY() + 10.0f }, a.sideB, Colour (0xff6a6656).withAlpha (0.7f), 8.0f);
          windowScale (g, a.rw, Colour (0xff6a6656));
      };
      v.push_back (s); }
    // NOVA: a well-loved one, its label half peeled away, the print faded (the bargain sound: worn and wobbly)
    { auto s = base; s.name = "NOVA"; s.sound = 3; s.clear = true; s.wear = 1.0f;
      s.shellA = Colour (0xffcbc2a0); s.shellB = Colour (0xff8e8564); s.trap = Colour (0xff8a8060); s.labA = Colour (0xffe4d29c); s.labB = Colour (0xffc8b27a); s.ink = Colour (0xff2a1d12); s.hub = Colour (0xffece3cb);
      s.art = [] (Graphics& g, const CassetteArt& a, Random& r)
      {
          const auto L = a.lab;
          { Graphics::ScopedSaveState c (g); Path lp; lp.addRoundedRectangle (L, 2.0f); g.reduceClipRegion (lp);
            g.setColour (Colour (0xffc8432a)); g.fillRect (L.getX(), a.ly + 1.0f, L.getWidth(), a.rw.getHeight() + 2.0f);
            for (int k = 0; k < 3; ++k) { const float x0 = L.getX() + 92.0f + (float) k * 12.0f; g.fillPath (slant (x0, a.ly + 2.0f, x0 + 22.0f, L.getY() - 4.0f, 6.0f)); }
            g.setColour (Colour (0xffc9a243)); g.fillRect (L.getX(), L.getBottom() - 9.5f, L.getWidth(), 1.0f);
            g.setColour (Colour (0xff1a1712)); g.fillRect (L.getX(), L.getBottom() - 8.5f, L.getWidth(), 8.5f); }
          g.setColour (Colour (0xff2a1d12).withAlpha (0.5f));
          for (float y : { L.getY() + 12.0f, L.getY() + 22.0f }) g.fillRect (L.getX() + 6.0f, y, 80.0f, 0.5f);
          g.setColour (Colour (0xff2a1d12)); g.setFont (sansFont (9.0f, "Archivo Black"));
          g.drawText ("NOVA", Rectangle<float> (L.getX() + 4.0f, L.getY() + 1.5f, 50.0f, 11.0f), Justification::centredLeft);
          // the peeled patch: paper torn away to its glue, the shell showing through
          Path patch; const Point<float> c (L.getX() + 26.0f, L.getY() + 16.0f);
          for (int i = 0; i <= 24; ++i)
          {
              const float ang = (float) i / 24.0f * MathConstants<float>::twoPi, rad = 13.0f + 7.0f * r.nextFloat();
              const auto p = c.getPointOnCircumference (rad * 1.25f, rad * 0.8f, ang);
              if (i == 0) patch.startNewSubPath (p); else patch.lineTo (p);
          }
          patch.closeSubPath();
          { Graphics::ScopedSaveState cl (g); g.reduceClipRegion (L.toNearestInt());
            g.setColour (Colour (0xffd9c99c)); g.fillPath (patch);
            for (int i = 0; i < 160; ++i)   // paper fibres and glue
            {
                const auto p = c.translated ((r.nextFloat() - 0.5f) * 40.0f, (r.nextFloat() - 0.5f) * 26.0f);
                if (! patch.contains (p)) continue;
                g.setColour ((r.nextBool() ? Colour (0xfff4ead0) : Colour (0xff9b8a5e)).withAlpha (0.35f + 0.4f * r.nextFloat()));
                g.fillEllipse (Rectangle<float> (0.6f + r.nextFloat() * 1.8f, 0.5f + r.nextFloat()).withCentre (p));
            }
            g.setColour (Colour (0xff8a7448).withAlpha (0.7f)); g.strokePath (patch, PathStrokeType (0.6f)); }
          sideMark (g, { a.rw.getRight() + 12.0f, a.rw.getCentreY() }, a.sideB, Colour (0xfff2e8cc), 9.0f);
      };
      v.push_back (s); }
    // VEGA: a black shell, a cream label with three stripes across its corner, the side big (normal)
    { auto s = base; s.name = "VEGA"; s.sound = 3; s.wear = 0.55f;
      s.shellA = Colour (0xff2a2a2a); s.shellB = Colour (0xff0d0d0d); s.trap = Colour (0xff141414); s.labA = Colour (0xfff1ead6); s.labB = Colour (0xffdcd2b8); s.ink = Colour (0xff1f2f63); s.hub = Colour (0xfff3efe6);
      s.surround = Colour (0xff161616);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          const auto L = a.lab;
          { Graphics::ScopedSaveState c (g); Path lp; lp.addRoundedRectangle (L, 2.0f); g.reduceClipRegion (lp);
            const Colour cs[] = { Colour (0xffefc23a), Colour (0xffd2402e), Colour (0xff2f4f9a) };
            for (int k = 0; k < 3; ++k) { const float o = 16.0f + (float) k * 5.2f; g.setColour (cs[k]); g.fillPath (slant (L.getX() + o + 30.0f, L.getY() - 30.0f, L.getX() - 30.0f, L.getY() + o + 30.0f, 4.6f)); } }
          g.setColour (Colour (0xff1f2f63));
          g.setFont (sansFont (15.0f)); g.drawText (a.sideB ? "B" : "A", Rectangle<float> (L.getX() + 24.0f, L.getY() + 8.0f, 14.0f, 16.0f), Justification::centred);
          g.setColour (Colour (0xff1f2f63).withAlpha (0.6f));
          for (float y : { L.getY() + 10.0f, L.getY() + 18.0f, L.getY() + 26.0f }) g.fillRect (L.getX() + 40.0f, y, L.getWidth() - 46.0f, 0.5f);
          g.setColour (Colour (0xff1f2f63)); g.setFont (sansFont (6.0f, "Archivo Black").withExtraKerningFactor (0.1f));
          g.drawText ("VEGA", Rectangle<float> (L.getX() + 1.0f, a.rw.getCentreY() - 4.0f, a.rw.getX() - L.getX() - 5.0f, 8.0f), Justification::centred);
          g.setFont (sansFont (5.0f).withExtraKerningFactor (0.1f));
          g.drawText ("C60", Rectangle<float> (a.rw.getRight() + 5.0f, a.rw.getCentreY() - 4.0f, L.getRight() - a.rw.getRight() - 6.0f, 8.0f), Justification::centred);
          Random cr (31); coffeeRing (g, { L.getRight() - 30.0f, L.getY() + 14.0f }, 19.0f, cr);   // someone's mug, long ago
          coffeeRing (g, { L.getRight() - 14.0f, L.getY() + 26.0f }, 12.0f, cr);
      };
      v.push_back (s); }
    // NEBULA HX: a clear silver shell, a perspective grid over a red and a black band (metal)
    { auto s = base; s.name = "NEBULA HX"; s.sound = 2; s.clear = true; s.wear = 0.15f;
      s.shellA = Colour (0xffdcdfe2); s.shellB = Colour (0xff9ea4a9); s.trap = Colour (0xff7d8387); s.labA = Colour (0xfff6f6f3); s.labB = Colour (0xffe2e2de); s.ink = Colour (0xff111111); s.hub = Colour (0xffe9ecee);
      s.art = [] (Graphics& g, const CassetteArt& a, Random& r)
      {
          const auto L = a.lab;
          { Graphics::ScopedSaveState c (g); Path lp; lp.addRoundedRectangle (L, 2.0f); g.reduceClipRegion (lp);
            const auto top = L.withBottom (a.ly + 1.0f);
            g.setColour (Colour (0xff1a1a1a).withAlpha (0.75f));
            const Point<float> vp (top.getCentreX(), top.getY() - 26.0f);
            for (int k = -14; k <= 14; ++k) g.drawLine (Line<float> (vp, { top.getCentreX() + (float) k * 9.0f, top.getBottom() }), 0.4f);
            for (int k = 0; k < 7; ++k) { const float t = (float) k / 6.0f; g.fillRect (top.getX(), top.getY() + top.getHeight() * t * t, top.getWidth(), 0.4f); }
            g.setColour (Colour (0xffd8432f)); g.fillRect (L.getX(), a.ly + 1.0f, L.getWidth(), a.rw.getHeight() - 4.0f);
            g.setColour (Colour (0xff111111)); g.fillRect (L.getX(), a.rw.getBottom() - 3.0f, L.getWidth(), L.getBottom() - a.rw.getBottom() + 3.0f);
            for (int i = 0; i < 60; ++i) { g.setColour (Colour (0xffd9b860).withAlpha (0.5f * r.nextFloat())); g.fillEllipse (L.getX() + r.nextFloat() * L.getWidth(), a.rw.getBottom() - 2.0f + r.nextFloat() * 9.0f, 0.6f, 0.6f); } }
          g.setColour (Colour (0xfff2f2ee)); g.setFont (sansFont (5.6f, "Archivo Black").withExtraKerningFactor (0.08f));
          g.drawFittedText ("NEBULA", Rectangle<float> (L.getX() + 1.0f, a.rw.getBottom() - 2.0f, a.rw.getX() - L.getX() - 3.0f, 8.0f).toNearestInt(), Justification::centred, 1, 0.4f);
          g.setColour (Colour (0xffd9b860)); g.setFont (sansFont (4.6f).withExtraKerningFactor (0.2f));
          g.drawFittedText ("HX METAL", Rectangle<float> (a.rw.getRight() + 2.0f, a.rw.getBottom() - 2.0f, L.getRight() - a.rw.getRight() - 3.0f, 8.0f).toNearestInt(), Justification::centred, 1, 0.4f);
          sideMark (g, { L.getX() + 9.0f, L.getY() + 9.0f }, a.sideB, Colour (0xff111111), 9.0f, Colour (0xfff6f6f3));
      };
      v.push_back (s); }
    // FERRO 60: an index strip above, the rest of the label orange, the length printed big (normal, faded)
    { auto s = base; s.name = "FERRO 60"; s.sound = 0; s.clear = true; s.wear = 0.6f;
      s.shellA = Colour (0xffc3c1b8); s.shellB = Colour (0xff7f7d75); s.trap = Colour (0xff6e6c64); s.labA = Colour (0xfff4efe0); s.labB = Colour (0xffe5dcc4); s.ink = Colour (0xff3a2414); s.hub = Colour (0xffefeae0);
      s.surround = Colour (0xff4a4232);
      s.art = [mu] (Graphics& g, const CassetteArt& a, Random&)
      {
          const auto L = a.lab;
          { Graphics::ScopedSaveState c (g); Path lp; lp.addRoundedRectangle (L, 2.0f); g.reduceClipRegion (lp);
            g.setColour (Colour (0xffe8cf6a)); g.fillRect (L.getX(), L.getY(), 9.0f, a.ly - 5.0f - L.getY());
            g.setGradientFill (ColourGradient (Colour (0xffea7a30), L.getX(), a.ly, Colour (0xffd8622a), L.getRight(), L.getBottom(), false));
            g.fillRect (L.getX(), a.ly - 5.0f, L.getWidth(), L.getBottom() - a.ly + 5.0f); }
          g.setColour (Colour (0xff3a2414).withAlpha (0.55f));
          for (float y : { L.getY() + 13.0f, L.getY() + 22.0f }) g.fillRect (L.getX() + 11.0f, y, L.getWidth() - 15.0f, 0.5f);
          g.setColour (Colour (0xff3a2414)); g.setFont (sansFont (4.2f).withExtraKerningFactor (0.15f));
          g.drawText ("INDEX", Rectangle<float> (L.getX() + 12.0f, L.getY() + 2.0f, 30.0f, 5.0f), Justification::centredLeft);
          g.setFont (sansFont (15.0f, "Archivo Black"));
          g.drawText ("60", Rectangle<float> (a.rw.getRight() + 4.0f, a.rw.getY() + 2.0f, L.getRight() - a.rw.getRight() - 6.0f, 16.0f), Justification::centred);
          g.setFont (sansFont (11.0f)); g.drawText (a.sideB ? "B" : "A", Rectangle<float> (L.getX() + 3.0f, a.rw.getY() + 1.0f, 12.0f, 12.0f), Justification::centredLeft);
          g.setFont (sansFont (4.0f).withExtraKerningFactor (0.15f));
          g.drawText ("SIDE", Rectangle<float> (L.getX() + 12.0f, a.rw.getY() + 5.0f, 14.0f, 5.0f), Justification::centredLeft);
          g.drawText ("FERRO", Rectangle<float> (L.getX() + 3.0f, a.rw.getY() + 16.0f, 22.0f, 5.0f), Justification::centredLeft);
          g.setFont (sansFont (3.4f).withExtraKerningFactor (0.1f));
          g.drawText ("NORMAL", Rectangle<float> (a.rw.getRight() + 3.0f, a.rw.getY() + 18.0f, L.getRight() - a.rw.getRight() - 4.0f, 4.0f), Justification::centred);
          g.drawText ("120" + mu + "s", Rectangle<float> (a.rw.getRight() + 3.0f, a.rw.getY() + 22.0f, L.getRight() - a.rw.getRight() - 4.0f, 4.0f), Justification::centred);
      };
      v.push_back (s); }
}

// ---- the loop cassettes: endless loops of 4, 10 and 30 seconds, the tape winding round guide rollers in a clear shell
// (for the app: the rollers turn as the tape passes, so they are drawn on their own; the cassette's picture then has
// none, and where each one sits is noted)
struct RollerDef { Point<float> c; float rad; Colour tab; };
static std::vector<RollerDef>* rollerSink = nullptr;
static bool loopBare = false;   // (for the app: a loop cassette's shell alone; its tape and rollers are drawn live, as threaded)
static AffineTransform rollerToPlate;   // (the cassette's reference size to the plate, as it is being drawn)
static void paintRoller (Graphics& g, Point<float> c, float rad, Colour tab);
static void loopRoller (Graphics& g, Point<float> c, float rad, Colour tab)
{
    if (loopBare) return;
    if (rollerSink != nullptr)
    {
        // (where it lands on the plate: the cassette is drawn scaled from its reference size)
        auto pc = c; rollerToPlate.transformPoint (pc.x, pc.y);
        for (auto& e : *rollerSink) if (e.c.getDistanceFrom (pc) < 0.01f) return;   // (noted once)
        rollerSink->push_back ({ pc, rad * std::sqrt (std::abs (rollerToPlate.getDeterminant())), tab });
        return;
    }
    paintRoller (g, c, rad, tab);
}
static void paintRoller (Graphics& g, Point<float> c, float rad, Colour tab)
{
    g.setColour (Colours::black.withAlpha (0.18f)); g.fillEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c.translated (0.5f, 0.9f)));
    g.setGradientFill (ColourGradient (Colour (0xfff7f7f4), c.x - rad, c.y - rad, Colour (0xffcfd2d3), c.x + rad, c.y + rad, false));
    g.fillEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c));
    g.setColour (Colour (0xff9aa0a4)); g.drawEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c), 0.4f);
    for (int i = 0; i < 14; ++i)   // the ring of holes
    {
        const auto p = c.getPointOnCircumference (rad * 0.78f, (float) i / 14.0f * MathConstants<float>::twoPi);
        g.setColour (Colour (0xffb9bec1)); g.fillEllipse (Rectangle<float> (rad * 0.16f, rad * 0.16f).withCentre (p));
    }
    g.setColour (Colour (0xffe9ebec)); g.fillEllipse (Rectangle<float> (rad * 0.9f, rad * 0.9f).withCentre (c));
    g.setColour (Colour (0xffaab0b4)); g.drawEllipse (Rectangle<float> (rad * 0.9f, rad * 0.9f).withCentre (c), 0.4f);
    if (tab.getAlpha() > 0) { g.setColour (tab); g.fillRoundedRectangle (Rectangle<float> (rad * 0.5f, rad * 0.22f).withCentre (c.getPointOnCircumference (rad * 0.62f, 2.2f)), 0.6f); }
}
static void arcPts (std::vector<Point<float>>& v, Point<float> c, float r, float a0, float a1, int n = 8)   // round a roller (radians; y down)
{
    for (int i = 0; i <= n; ++i) { const float a = a0 + (a1 - a0) * (float) i / (float) n; v.push_back ({ c.x + r * std::cos (a), c.y + r * std::sin (a) }); }
}
static void loopTape (Graphics& g, const std::vector<Point<float>>& pts, Colour c)
{
    if (loopBare) return;
    Path p; p.startNewSubPath (pts[0]);
    for (size_t i = 1; i < pts.size(); ++i) p.lineTo (pts[i]);
    g.setColour (Colours::black.withAlpha (0.2f)); g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (0.4f, 0.7f));
    g.setColour (c); g.strokePath (p, PathStrokeType (1.2f, PathStrokeType::curved, PathStrokeType::rounded));
}
static void loopShellDetail (Graphics& g, Rectangle<float> sh)   // a clear shell: its moulded edge and the head opening's posts
{
    g.setColour (Colours::white.withAlpha (0.35f)); g.drawRoundedRectangle (sh.reduced (3.0f), 3.0f, 0.6f);
    g.setColour (Colours::white.withAlpha (0.18f)); g.drawRoundedRectangle (sh.reduced (6.0f), 2.5f, 0.4f);
    for (float fx : { 0.1f, 0.9f })
    {
        const Point<float> c (sh.getX() + sh.getWidth() * fx, sh.getBottom() - 9.0f);
        g.setColour (Colour (0xffdfe3e5)); g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre (c));
        g.setColour (Colour (0xff8d969c)); g.drawEllipse (Rectangle<float> (6.0f, 6.0f).withCentre (c), 0.5f);
    }
}
static void loopLooks (std::vector<CassetteStyle>& v)
{
    auto base = v[0];
    base.bands = {}; base.surround = Colours::transparentBlack; base.spots = 0.0f; base.brushed = false;
    base.paper = false; base.clear = true; base.wear = 0.12f; base.sound = 0;
    // LOOP 4: a short loop round three rollers in a sea-green shell, a red sticker; no pack, the hubs stand empty
    { auto s = base; s.name = "LOOP 4"; s.loopSeconds = 4; s.packA = Colours::transparentBlack;
      s.shellA = Colour (0xffa9d8d4); s.shellB = Colour (0xff5e9a98); s.trap = Colour (0xff4f8582); s.hub = Colour (0xfff4f4f0); s.hubCore = Colour (0xff4a7774); s.ink = Colour (0xff1d2b2a);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          loopShellDetail (g, a.sh);
          const Point<float> bl (a.sh.getX() + a.sh.getWidth() * 0.1f, a.sh.getBottom() - 9.0f), br (a.sh.getX() + a.sh.getWidth() * 0.9f, a.sh.getBottom() - 9.0f);
          const Point<float> top (a.sh.getCentreX(), a.sh.getY() + 24.0f);
          loopTape (g, { bl.translated (-3.0f, 0.0f), { bl.x - 3.0f, bl.y - 3.0f }, top.translated (-14.0f, -2.0f), top.translated (14.0f, -2.0f), { br.x + 3.0f, br.y - 3.0f }, br.translated (3.0f, 0.0f), br.translated (0.0f, 3.2f), bl.translated (0.0f, 3.2f), bl.translated (-3.0f, 0.0f) }, Colour (0xff3a2a1e));
          loopRoller (g, top, 15.0f, Colour (0xffd0464a));
          g.setColour (Colour (0xffd0464a)); g.fillRoundedRectangle (Rectangle<float> (30.0f, 15.0f).withCentre ({ a.sh.getX() + 26.0f, a.sh.getY() + 16.0f }), 2.0f);
          g.setColour (Colours::white); g.setFont (sansFont (10.0f, "Archivo Black"));
          g.drawText ("4 S", Rectangle<float> (30.0f, 15.0f).withCentre ({ a.sh.getX() + 26.0f, a.sh.getY() + 16.5f }), Justification::centred);
          g.setColour (Colour (0xff1d2b2a)); g.setFont (sansFont (4.6f).withExtraKerningFactor (0.25f));
          g.drawText ("ENDLESS LOOP", Rectangle<float> (60.0f, 6.0f).withCentre ({ a.sh.getRight() - 38.0f, a.sh.getY() + 14.0f }), Justification::centred);
          sideMark (g, { a.sh.getRight() - 16.0f, a.sh.getY() + 25.0f }, a.sideB, Colour (0xff1d2b2a), 8.0f);
      };
      v.push_back (s); }
    // LOOP 10: crystal clear, white rollers with pink tabs, a small pack on the left reel (as in the photo)
    { auto s = base; s.name = "LOOP 10"; s.loopSeconds = 10; s.packA = Colours::transparentBlack;
      s.shellA = Colour (0xffdfe6ec); s.shellB = Colour (0xff97a5b1); s.trap = Colour (0xff86939e); s.hub = Colour (0xfff5f5f2); s.hubCore = Colour (0xff6d7a85); s.ink = Colour (0xff2a3038);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          loopShellDetail (g, a.sh);
          const float pi = MathConstants<float>::pi;
          const Point<float> bl (a.sh.getX() + a.sh.getWidth() * 0.1f, a.sh.getBottom() - 9.0f), br (a.sh.getX() + a.sh.getWidth() * 0.9f, a.sh.getBottom() - 9.0f);
          const Point<float> tl (a.sh.getX() + 38.0f, a.sh.getY() + 30.0f), tr (a.sh.getRight() - 38.0f, a.sh.getY() + 30.0f);
          const float r = 12.0f, t = r + 0.7f;
          std::vector<Point<float>> p;   // up the left, over both top rollers, down the right, back along the head
          arcPts (p, bl, 3.6f, pi * 0.5f, pi * 1.25f, 4);
          arcPts (p, tl, t, pi * 1.1f, pi * 1.5f, 6);
          const float hr = a.rw.getHeight() * 0.36f + 0.7f;
          const Point<float> reel (a.rw.getRight() - a.rw.getWidth() * 0.22f, a.rw.getCentreY());
          arcPts (p, tr, t, pi * 1.5f, pi * 2.55f, 8);        // over the right roller and round under it
          arcPts (p, reel, hr, -pi * 0.35f, pi * 0.3f, 6);    // round the right reel: it drives the loop
          arcPts (p, br, 3.6f, pi * 1.75f, pi * 2.5f, 4);
          p.push_back (p.front());
          loopTape (g, p, Colour (0xff2e2420));
          loopRoller (g, tl, r, Colour (0xffe07a86));
          loopRoller (g, tr, r, Colour (0xffe07a86));
          g.setColour (Colour (0xfff7f6f1)); g.fillRect (Rectangle<float> (a.sh.getWidth() * 0.5f, 9.0f).withCentre ({ a.sh.getCentreX(), a.sh.getY() + 10.0f }));
          g.setColour (Colour (0xffe07a86)); g.fillRect (Rectangle<float> (a.sh.getWidth() * 0.5f, 1.4f).withCentre ({ a.sh.getCentreX(), a.sh.getY() + 14.0f }));
          g.setColour (Colour (0xff2a3038)); g.setFont (sansFont (5.6f).withExtraKerningFactor (0.25f));
          g.drawText ("ENDLESS LOOP  10 SEC", Rectangle<float> (a.sh.getWidth() * 0.5f, 8.0f).withCentre ({ a.sh.getCentreX(), a.sh.getY() + 9.5f }), Justification::centred);
          sideMark (g, { a.sh.getX() + 16.0f, a.sh.getY() + 10.0f }, a.sideB, Colour (0xff2a3038), 8.0f, Colour (0xfff7f6f1));
      };
      v.push_back (s); }
    // LOOP 30: a smoky shell, a big pack pulled from its middle, an orange label strip with the length big
    { auto s = base; s.name = "LOOP 30"; s.loopSeconds = 30; s.wear = 0.2f; s.packA = Colours::transparentBlack;
      s.shellA = Colour (0xff8f8a84); s.shellB = Colour (0xff3b3835); s.trap = Colour (0xff302d2a); s.hub = Colour (0xffe8e4dc); s.hubCore = Colour (0xff222020); s.ink = Colour (0xff2b1a0e);
      s.art = [] (Graphics& g, const CassetteArt& a, Random&)
      {
          loopShellDetail (g, a.sh);
          const float pi = MathConstants<float>::pi;
          const Point<float> bl (a.sh.getX() + a.sh.getWidth() * 0.1f, a.sh.getBottom() - 9.0f), br (a.sh.getX() + a.sh.getWidth() * 0.9f, a.sh.getBottom() - 9.0f);
          const Point<float> tl (a.sh.getX() + 24.0f, a.sh.getY() + 34.0f), tr (a.sh.getRight() - 24.0f, a.sh.getY() + 34.0f);
          const Point<float> md (a.sh.getCentreX(), a.sh.getY() + 74.0f), tm (a.sh.getCentreX(), a.sh.getY() + 30.0f);
          const float r = 9.0f, t = r + 0.7f;
          std::vector<Point<float>> p;   // up over the left roller, down under the middle one, up over the top one... an M
          arcPts (p, bl, 3.6f, pi * 0.5f, pi * 1.2f, 4);
          const float hr = a.rw.getHeight() * 0.36f + 0.7f;
          const Point<float> rl (a.rw.getX() + a.rw.getWidth() * 0.22f, a.rw.getCentreY()), rr (a.rw.getRight() - a.rw.getWidth() * 0.22f, a.rw.getCentreY());
          arcPts (p, tl, t, pi * 1.0f, pi * 1.75f, 6);
          arcPts (p, rl, hr, pi * 0.95f, pi * 0.05f, 8);      // under the left reel
          arcPts (p, tm, t, pi * 1.2f, pi * 1.8f, 6);
          arcPts (p, rr, hr, pi * 0.95f, pi * 0.05f, 8);      // under the right reel
          arcPts (p, tr, t, pi * 1.25f, pi * 2.0f, 6);
          arcPts (p, br, 3.6f, pi * 1.8f, pi * 2.5f, 4);
          p.push_back (p.front());
          loopTape (g, p, Colour (0xff221a14));
          for (auto c : { tl, tr, tm }) loopRoller (g, c, r, Colours::transparentBlack);
          const auto lab = Rectangle<float> (a.sh.getWidth() * 0.8f, 14.0f).withCentre ({ a.sh.getCentreX(), a.sh.getY() + 13.0f });
          g.setColour (Colour (0xffe9772c)); g.fillRoundedRectangle (lab, 1.5f);
          g.setColour (Colour (0xff2b1a0e)); g.setFont (sansFont (11.0f, "Archivo Black"));
          g.drawText ("30", lab.withTrimmedLeft (lab.getWidth() * 0.6f).withTrimmedRight (17.0f), Justification::centredRight);
          g.setFont (sansFont (5.0f).withExtraKerningFactor (0.2f));
          g.drawText ("SEC", lab.withTrimmedLeft (lab.getWidth() - 16.0f), Justification::centredLeft);
          g.drawText ("ENDLESS TAPE LOOP", lab.withTrimmedLeft (20.0f), Justification::centredLeft);
          sideMark (g, { lab.getX() + 9.0f, lab.getCentreY() }, a.sideB, Colour (0xff2b1a0e), 8.0f);
      };
      v.push_back (s); }
}

static const CassetteStyle& cassetteStyle (int t)
{
    const String mu (CharPointer_UTF8 ("\xc2\xb5")), two (CharPointer_UTF8 ("\xe2\x82\x82"));
    static const std::vector<CassetteStyle> styles {
        // Type I, normal: a smoky brown shell, yellowed label, 70s stripes, white hubs, brown tape
        { "TYPE I", "NORMAL BIAS  120" + mu + "s", "C-60", Colour (0xff3a332c), Colour (0xff17130f), Colour (0xff221d18), Colour (0xfff0e4c2), Colour (0xffd9c79a),
          Colour (0xff3a2a1a), Colour (0xff5a3a22), Colour (0xff2e1d11), Colour (0xffeee8da), Colour (0xff1a1612),
          { Colour (0xffc4502a), Colour (0xffe08a2e), Colour (0xffd9b344) }, 6, 1.0f, false, false },
        // Type II, chrome: a clear grey shell, a silver-white label with blue stripes, pale hubs, dark tape
        { "TYPE II", "HIGH BIAS  CrO" + two + "  70" + mu + "s", "C-60", Colour (0xff3566b8), Colour (0xff1b3a7a), Colour (0xff163064), Colour (0xfff7f1e1), Colour (0xffe6dcc2),
          Colour (0xff1a2a5a), Colour (0xff3d2e26), Colour (0xff17110e), Colour (0xfff3eee2), Colour (0xff1b2a4a),
          { Colour (0xff1f3a6e), Colour (0xff3c6fb0), Colour (0xffa8b0b8) }, 3, 0.25f, false, true,
          { { Colour (0xffe2572b), 1.6f }, { Colour (0x00000000), 0.8f }, { Colour (0xfff0b43a), 1.6f } }, Colour (0xff2c5aa8), Colour (0xff5a74b0) },
        // Type IV, metal: a heavy black shell, a brushed steel label with gold, steel hubs, near-black tape
        { "TYPE IV", "METAL BIAS  70" + mu + "s", "C-60", Colour (0xff222224), Colour (0xff060607), Colour (0xff141415), Colour (0xffc4c5c1), Colour (0xff7d7f7c),
          Colour (0xff111111), Colour (0xff2d2826), Colour (0xff0d0b0a), Colour (0xffc9c9c4), Colour (0xff121212),
          { Colour (0xffc9a243), Colour (0xff151515), Colour (0xffc9a243) }, 6, 0.1f, true, false,
          { { Colour (0x00000000), 3.0f }, { Colour (0xffc9a243), 0.9f }, { Colour (0xff151515), 18.0f }, { Colour (0xffc9a243), 0.9f } }, Colours::transparentBlack, Colour (0xff6b6b68) },
        // the bargain bin: a beige shell, a plain white label, one blue and one red line, black hubs, cheap brown tape
        { "LOW NOISE", "TYPE I  120" + mu + "s", "C-90", Colour (0xff62c271), Colour (0xff36964a), Colour (0xff2b7a3b), Colour (0xfffbfaf4), Colour (0xffe8e4d8),
          Colour (0xff22324f), Colour (0xff6e4a2a), Colour (0xff3a2616), Colour (0xfff4f2ea), Colour (0xff1d3a24),
          { Colour (0xff2f5fb0), Colour (0xffc23b2e) }, 3, 0.5f, false, false,
          { { Colour (0x00000000), 2.0f }, { Colour (0xffcfc77e), 60.0f } }, Colour (0xff4fb062), Colour (0xffd0574a) },
    };
    static const std::vector<CassetteStyle> all = [] { auto v = styles; v[0].name = "NORMAL"; v[1].name = "CHROME"; v[2].name = "METAL"; v[3].name = "BARGAIN";
                                                       for (int i = 0; i < 4; ++i) v[(size_t) i].sound = i; extraLooks (v); loopLooks (v); return v; } ();
    return all[(size_t) jlimit (0, (int) all.size() - 1, t)];
}
static int cassetteType = 0;   // (the type being drawn)
static int cassetteCount() { int n = 0; while (&cassetteStyle (n) != &cassetteStyle (n + 1)) ++n; return n + 1; }

// the reel's hub alone (its teeth as its type has them), centred on (0, 0), turned by angle
static void paintHub (Graphics& g, Point<float> c, float hub, float angle)
{
    const auto& st = cassetteStyle (cassetteType);
    g.setColour (st.hub); g.fillEllipse (Rectangle<float> (hub * 2, hub * 2).withCentre (c));
    g.setColour (Colours::black.withAlpha (0.25f)); g.drawEllipse (Rectangle<float> (hub * 2, hub * 2).withCentre (c), 0.5f);
    g.setColour (st.hubCore); g.fillEllipse (Rectangle<float> (hub * 1.15f, hub * 1.15f).withCentre (c));
    for (int t = 0; t < st.teeth; ++t)
    {
        const float a = (float) t * MathConstants<float>::twoPi / (float) st.teeth + angle;
        g.setColour (st.hub);
        g.drawLine (Line<float> (c.getPointOnCircumference (hub * 0.3f, a), c.getPointOnCircumference (hub * 0.6f, a)), 1.2f);
    }
}
// parts: 1 the still cassette (frame, shell, label, the window behind the reels), 2 what moves (tape packs, hubs, the song, the glass)
static void paintCassette (Graphics& g, Rectangle<float> winOnPlate, const String& title, bool sideB, float leftFill, float rightFill, int parts = 3)
{
    Random r (77);
    const float k = winOnPlate.getHeight() / cassetteRefH;
    Graphics::ScopedSaveState scaled (g);
    g.addTransform (AffineTransform::scale (k).translated (winOnPlate.getX(), winOnPlate.getY()));
    rollerToPlate = AffineTransform::scale (k).translated (winOnPlate.getX(), winOnPlate.getY());
    const Rectangle<float> win (0.0f, 0.0f, winOnPlate.getWidth() / k, cassetteRefH);
    const auto geo = cassetteGeomRef (win);
    if (parts & 1) {
    const auto sh = geo.sh;
    g.setColour (Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (sh.translated (1.5f, 3.0f).expanded (1.0f), 5.0f);
    // the shell, smoky and a little translucent, its edge catching the light
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (sh.translated (0.8f, 1.6f), 4.0f);
    const auto& st = cassetteStyle (cassetteType);
    g.setGradientFill (ColourGradient (st.shellA, sh.getX(), sh.getY(), st.shellB, sh.getRight(), sh.getBottom(), false));
    g.fillRoundedRectangle (sh, 4.0f);
    if (st.clear)   // a clear shell: its moulded ribs and the edge of the tape inside show through
    {
        g.setColour (Colours::white.withAlpha (0.10f));
        for (float fx : { 0.06f, 0.94f }) g.fillRect (sh.getX() + sh.getWidth() * fx - 0.6f, sh.getY() + 8.0f, 1.2f, sh.getHeight() - 16.0f);
        g.setColour (Colours::black.withAlpha (0.16f)); g.fillRect (sh.getX() + 3.0f, sh.getBottom() - sh.getHeight() * 0.2f - 2.5f, sh.getWidth() - 6.0f, 1.2f);
    }
    g.setColour (Colours::white.withAlpha (0.14f)); g.drawRoundedRectangle (sh.reduced (0.6f), 4.0f, 0.8f);
    // the head opening: a trapezoid at the bottom, the tape running across it
    const float bh = sh.getHeight() * 0.2f;
    Path trap;
    trap.startNewSubPath (sh.getX() + sh.getWidth() * 0.17f, sh.getBottom());
    trap.lineTo (sh.getX() + sh.getWidth() * 0.22f, sh.getBottom() - bh);
    trap.lineTo (sh.getRight() - sh.getWidth() * 0.22f, sh.getBottom() - bh);
    trap.lineTo (sh.getRight() - sh.getWidth() * 0.17f, sh.getBottom());
    trap.closeSubPath();
    g.setColour (st.trap); g.fillPath (trap);
    g.setColour (Colours::white.withAlpha (0.09f)); g.strokePath (trap, PathStrokeType (0.6f));
    const float ty = sh.getBottom() - bh * 0.32f;
    g.setColour (st.packA.darker (0.2f)); g.fillRect (sh.getX() + sh.getWidth() * 0.19f, ty - 1.0f, sh.getWidth() * 0.62f, 2.0f);
    for (float fx : { 0.27f, 0.38f, 0.5f, 0.62f, 0.73f })   // capstan and guide holes
    {
        const Point<float> c (sh.getX() + sh.getWidth() * fx, sh.getBottom() - bh * 0.62f);
        g.setColour (Colour (0xff080706));
        if (fx == 0.5f) g.fillRect (Rectangle<float> (7.0f, 4.0f).withCentre (c));
        else g.fillEllipse (Rectangle<float> (3.6f, 3.6f).withCentre (c));
    }
    // five screws
    for (auto pt : { Point<float> (sh.getX() + 4.5f, sh.getY() + 4.5f), Point<float> (sh.getRight() - 4.5f, sh.getY() + 4.5f),
                     Point<float> (sh.getX() + 4.5f, sh.getBottom() - 4.5f), Point<float> (sh.getRight() - 4.5f, sh.getBottom() - 4.5f),
                     Point<float> (sh.getCentreX(), sh.getBottom() - bh - 3.5f) })
    {
        g.setGradientFill (ColourGradient (Colour (0xffd8d6ce), pt.x - 1.2f, pt.y - 1.2f, Colour (0xff5d5c57), pt.x + 1.5f, pt.y + 1.5f, false));
        g.fillEllipse (Rectangle<float> (3.6f, 3.6f).withCentre (pt));
        g.setColour (Colour (0xff2a2925)); g.drawLine (pt.x - 1.2f, pt.y + 1.0f, pt.x + 1.2f, pt.y - 1.0f, 0.5f);
    }
    // the label: yellowed paper, stripes along the top, the side, C-60, ruled lines and the song
    const auto lab = Rectangle<float> (sh.getX() + 8.0f, sh.getY() + 4.0f, sh.getWidth() - 16.0f, sh.getHeight() - bh - 9.0f);
    if (st.paper)
    {
        g.setGradientFill (ColourGradient (st.labA, lab.getX(), lab.getY(), st.labB, lab.getRight(), lab.getBottom(), false));
        g.fillRoundedRectangle (lab, 2.0f);
    }
    if (st.brushed)   // brushed steel
        for (int i = 0; i < 140; ++i)
        {
            g.setColour ((r.nextBool() ? Colours::white : Colours::black).withAlpha (0.05f + 0.06f * r.nextFloat()));
            const float y = lab.getY() + r.nextFloat() * lab.getHeight(), x = lab.getX() + r.nextFloat() * lab.getWidth() * 0.6f;
            g.fillRect (x, y, 10.0f + r.nextFloat() * lab.getWidth() * 0.4f, 0.35f);
        }
    const float ly = lab.getY() + 33.0f;
    const auto rw = Rectangle<float> (lab.getX() + lab.getWidth() * 0.18f, ly + 4.0f, lab.getWidth() * 0.64f, lab.getBottom() - ly - 7.0f);
    for (int i = 0; i < (int) (30 * st.spots); ++i)   // age spots
    {
        g.setColour (Colour (0xff8a6a3a).withAlpha (0.05f + 0.07f * r.nextFloat()));
        g.fillEllipse (Rectangle<float> (1.0f + r.nextFloat() * 3.0f, 1.0f + r.nextFloat() * 2.0f)
                           .withCentre ({ lab.getX() + r.nextFloat() * lab.getWidth(), lab.getY() + r.nextFloat() * lab.getHeight() }));
    }
    if (st.art) { CassetteArt a { sh, lab, rw, ly, sideB }; st.art (g, a, r); }   // a look with its own artwork
    else {
    // the stripes and the maker's name: each type its own way
    {
        const auto nb = Rectangle<float> (122.0f, 9.0f).withCentre ({ lab.getCentreX(), lab.getY() + 7.8f });
        Colour nameInk (0xff2e1d10);
        const float x = lab.getX(), w = lab.getWidth(), y = lab.getY();
        if (cassetteType == 0)        // three 70s stripes, the name printed straight across them
            for (int i = 0; i < 3; ++i) { g.setColour (st.stripes[(size_t) i].withAlpha (0.92f)); g.fillRect (x, y + 3.0f + (float) i * 3.2f, w, 2.4f); }
        else if (cassetteType == 1)   // a navy band, a blue line under it, the name in white
        {
            g.setColour (st.stripes[0]); g.fillRect (x, y + 1.4f, w, 8.4f);
            g.setColour (st.stripes[1]); g.fillRect (x, y + 10.4f, w, 1.0f);
            nameInk = Colour (0xfff2f2ee);
        }
        else if (cassetteType == 2)   // a black band between gold lines, the name in gold
        {
            g.setColour (st.stripes[1]); g.fillRect (x, y + 1.8f, w, 8.0f);
            g.setColour (st.stripes[0]); g.fillRect (x, y + 0.9f, w, 0.9f); g.fillRect (x, y + 9.8f, w, 0.9f);
            nameInk = Colour (0xffd8b55a);
        }
        else                          // a blue and a red line along the top, the name in ink under them
        {
            g.setColour (st.stripes[0]); g.fillRect (x, y + 1.4f, w, 1.4f);
            g.setColour (st.stripes[1]); g.fillRect (x, y + 3.3f, w, 1.4f);
            nameInk = st.ink;
        }
        g.setColour (nameInk);
        g.setFont (KintsugiFonts::serif (5.6f, true).withExtraKerningFactor (0.16f));
        g.drawText ("RELUCTANT ASTRONAUT", nb.translated (0.0f, cassetteType == 0 ? 0.3f : cassetteType == 3 ? 0.0f : -2.0f), Justification::centred);
    }
    g.setColour (st.ink);
    g.setFont (KintsugiFonts::serif (7.5f, true).withExtraKerningFactor (0.1f));
    g.drawText (st.length, Rectangle<float> (lab.getRight() - 30.0f, lab.getY() + 13.0f, 26.0f, 9.0f), Justification::centredRight);
    g.setFont (KintsugiFonts::serif (5.5f, true).withExtraKerningFactor (0.2f));
    g.drawText (st.type, Rectangle<float> (lab.getX() + 18.0f, lab.getY() + 12.0f, 80.0f, 7.0f), Justification::centredLeft);
    g.setFont (KintsugiFonts::serif (5.0f).withExtraKerningFactor (0.2f));
    g.drawText (st.bias, Rectangle<float> (lab.getX() + 18.0f, lab.getY() + 18.0f, 90.0f, 7.0f), Justification::centredLeft);
    // the side, in a circle
    const Point<float> sc (lab.getX() + 9.0f, lab.getY() + 17.5f);
    g.setColour (st.ink); g.drawEllipse (Rectangle<float> (11.0f, 11.0f).withCentre (sc), 0.9f);
    g.setFont (KintsugiFonts::serif (8.5f, true)); g.drawText (sideB ? "B" : "A", Rectangle<float> (11.0f, 11.0f).withCentre (sc.translated (0.0f, 0.3f)), Justification::centred);
    // ruled line and the song in pen, a little slanted
    {   // bold bands across the label's lower half
        Graphics::ScopedSaveState bs (g);
        Path lp; lp.addRoundedRectangle (lab, 2.0f); g.reduceClipRegion (lp);
        float by = ly + 1.0f;
        for (auto& [c, h] : st.bands) { g.setColour (c); g.fillRect (lab.getX(), by, lab.getWidth(), h); by += h; }
    }
    g.setColour (st.rule.withAlpha (0.6f)); g.fillRect (lab.getX() + 5.0f, ly, lab.getWidth() - 10.0f, 0.6f);
    }
    // the window through the label onto the reels
    if (st.surround.getAlpha() > 0)   // a coloured surround, as a pill round the window
    {
        const auto sr = rw.expanded (4.5f, 2.6f);
        g.setColour (st.surround); g.fillRoundedRectangle (sr, sr.getHeight() * 0.5f);
        g.setColour (Colours::black.withAlpha (0.2f)); g.drawRoundedRectangle (sr, sr.getHeight() * 0.5f, 0.6f);
    }
    if (st.loopSeconds == 0)
    {
        g.setColour (Colour (0xff1a1612)); g.fillRoundedRectangle (rw.expanded (1.4f), 3.0f);
        g.setGradientFill (ColourGradient (Colour (0xff2e2721), rw.getX(), rw.getY(), Colour (0xff120f0c), rw.getX(), rw.getBottom(), false));
        g.fillRoundedRectangle (rw, 2.5f);
    }
    if (st.wear > 0.0f) wearCassette (g, sh, lab, st.wear, r);
    }
    if (! (parts & 2)) return;
    const auto rw = geo.rw; const float ly = geo.ly; const auto lab = geo.lab;
    for (int side = 0; side < 2; ++side)
    {
        const Point<float> c (side == 0 ? rw.getX() + rw.getWidth() * 0.22f : rw.getRight() - rw.getWidth() * 0.22f, rw.getCentreY());
        const auto& lst = cassetteStyle (cassetteType);
        if (lst.loopSeconds > 0)
        {
            const float R = 0.0f;   // (the loops carry no pack: just the loop round its rollers)
            if (R > 0.0f)
            {
                g.setGradientFill (ColourGradient (Colour (0xff3a2a1f), c.x, c.y, Colour (0xff17100b), c.x + R, c.y, true));
                g.fillEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c));
                g.setColour (Colours::white.withAlpha (0.05f));
                for (float rr = R * 0.5f; rr < R; rr += 1.6f) g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.4f);
            }
            paintHub (g, c, geo.hub, (float) side * 0.5f);
            continue;
        }
        const float packed = rw.getHeight() * (0.55f + 0.55f * (side == 0 ? leftFill : rightFill));
        {
            Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (rw.toNearestInt());
            const auto& st = cassetteStyle (cassetteType);
            g.setGradientFill (ColourGradient (st.packA, c.x, c.y, st.packB, c.x + packed, c.y, true));
            g.fillEllipse (Rectangle<float> (packed * 2, packed * 2).withCentre (c));
            g.setColour (Colours::white.withAlpha (0.05f));
            for (float rr = packed * 0.5f; rr < packed; rr += 1.6f) g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.4f);
        }
        paintHub (g, c, geo.hub, (float) side * 0.5f);
    }
    // the window's own glass and a sheen across the whole cassette
    if (cassetteStyle (cassetteType).loopSeconds == 0) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (rw.withHeight (rw.getHeight() * 0.35f)); }
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.12f), win.getX(), win.getY(), Colours::white.withAlpha (0.0f), win.getX() + win.getWidth() * 0.45f, win.getBottom(), false));
    g.fillRoundedRectangle (geo.sh, 4.0f);
}

// a three-drum tape counter in a black well
static void paintCounter (Graphics& g, Rectangle<float> r, const String& digits)
{
    g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (r.expanded (3.0f).translated (0.6f, 1.2f), 4.0f);
    g.setColour (Colour (0xff0b0b0a)); g.fillRoundedRectangle (r.expanded (3.0f), 4.0f);
    const float dw = r.getWidth() / 3.0f;
    for (int i = 0; i < 3; ++i)
    {
        const auto ap = Rectangle<float> (r.getX() + (float) i * dw + 1.5f, r.getY() + 1.5f, dw - 3.0f, r.getHeight() - 3.0f);
        paintDrumFace (g, ap, (float) (digits[i] - '0' + 1));
        paintDrumShade (g, ap);
    }
}

// ---------------------------------------------------------------- the two pages
struct Page
{
    Layout L;
    std::vector<KnobDef> knobs;
    std::vector<FaderDef> faders;
    std::vector<std::pair<Point<float>, String>> words;   // small printed words
    std::set<String> lit;
    std::vector<std::tuple<Point<float>, float, String, float>> tapes;
    std::function<void (Graphics&)> extra;                // drawn over the keys (cassette, counter)
    Rectangle<float> counter, cassette;                   // where they sit (for the web app)
    std::vector<Rectangle<float>> rings;                  // printed rings round controls that work together
    std::vector<float> grooves;                           // more grooves across the plate (the iPad's band)
};

static KeyDef mk (const String& id, Rectangle<float> r, const String& label, const String& icon, bool big, bool cream)
{
    KeyDef k; k.id = id; k.r = r; k.label = label; k.icon = icon; k.big = big; k.cream = cream; return k;
}

// ---- the cassette rack (page 4): every look standing in an oak rack, spine out, the one in the machine missing
struct Spine { Colour bg, ink; String text, sub; std::vector<Colour> marks; };
static Spine spineFor (int t)
{
    switch (t)
    {
        case 0:  return { Colour (0xffefe3c0), Colour (0xff3a2a1a), "RELUCTANT ASTRONAUT", "I  C-60", { Colour (0xffc4502a), Colour (0xffe08a2e), Colour (0xffd9b344) } };
        case 1:  return { Colour (0xff1f3a6e), Colour (0xfff2f2ee), "RELUCTANT ASTRONAUT", "II  C-60", { Colour (0xff3c6fb0) } };
        case 2:  return { Colour (0xff141414), Colour (0xffd8b55a), "RELUCTANT ASTRONAUT", "IV  C-60", { Colour (0xffc9a243) } };
        case 3:  return { Colour (0xfff6f4ec), Colour (0xff22324f), "LOW NOISE", "C-90", { Colour (0xff2f5fb0), Colour (0xffc23b2e) } };
        case 4:  return { Colour (0xff62b6cc), Colour (0xff1e2a2e), "KOMET", "SX 60", { Colour (0xffc65a7d) } };
        case 5:  return { Colour (0xffe8822f), Colour (0xff3b2412), "ORBITA", "C-60", {} };
        case 6:  return { Colour (0xffe6dfcc), Colour (0xff4f7f38), "POLARIS", "CHROME 60", { Colour (0xff6fb24a) } };
        case 7:  return { Colour (0xffb94a30), Colour (0xfff0e2c0), "NOVA", "60", { Colour (0xff1a1712) } };
        case 8:  return { Colour (0xfff1ead6), Colour (0xff1f2f63), "VEGA", "C60", { Colour (0xffefc23a), Colour (0xffd2402e), Colour (0xff2f4f9a) } };
        case 9:  return { Colour (0xff151515), Colour (0xffe0533c), "NEBULA", "HX 60", { Colour (0xffd8432f) } };
        case 10: return { Colour (0xffe7772c), Colour (0xff3a2414), "FERRO", "60", { Colour (0xffe8cf6a) } };
        case 11: return { Colour (0xffa9d8d4), Colour (0xffb8343a), "LOOP", "4 SEC", { Colour (0xffd0464a) } };
        case 12: return { Colour (0xfff7f6f1), Colour (0xff2a3038), "ENDLESS LOOP", "10 SEC", { Colour (0xffe07a86) } };
        default: return { Colour (0xffe9772c), Colour (0xff2b1a0e), "LOOP", "30 SEC", { Colour (0xff2b1a0e) } };
    }
}
// one case, standing: its clear edge, the insert with the maker's name up the spine
static void paintSpine (Graphics& g, Rectangle<float> r, int t, float wear)
{
    const auto sp = spineFor (t);
    g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (1.0f, 2.0f), 2.0f);
    g.setColour (Colour (0xff1b1c1d)); g.fillRoundedRectangle (r, 2.0f);
    const auto ins = r.reduced (4.0f, 7.0f);
    g.setColour (sp.bg); g.fillRect (ins);
    for (size_t i = 0; i < sp.marks.size(); ++i)   // its stripes across the top of the insert
    {
        g.setColour (sp.marks[i]); g.fillRect (ins.getX(), ins.getY() + 6.0f + (float) i * 4.0f, ins.getWidth(), 2.6f);
    }
    {   // the name up the spine, the length at the top
        Graphics::ScopedSaveState s (g);
        g.addTransform (AffineTransform::rotation (-MathConstants<float>::halfPi, ins.getCentreX(), ins.getCentreY()));
        const auto rr = Rectangle<float> (ins.getHeight(), ins.getWidth()).withCentre (ins.getCentre());
        g.setColour (sp.ink);
        g.setFont (sansFont (sp.text.length() > 10 ? 8.0f : 12.0f, sp.text.length() > 10 ? "Fira Sans" : "Archivo Black").withExtraKerningFactor (0.06f));
        g.drawText (sp.text, rr.withTrimmedLeft (10.0f).withTrimmedRight (60.0f), Justification::centredLeft);
        g.setFont (sansFont (9.0f, "Fira Sans").withExtraKerningFactor (0.08f));
        g.drawText (sp.sub, rr.withTrimmedRight (26.0f).withTrimmedLeft (rr.getWidth() - 90.0f), Justification::centredRight);
    }
    // the case's plastic: a sheen down one edge, worn print on the old ones
    g.setColour (Colours::white.withAlpha (0.10f)); g.fillRect (r.getX() + 2.0f, r.getY() + 3.0f, 1.6f, r.getHeight() - 6.0f);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.12f), r.getX(), r.getY(), Colours::white.withAlpha (0.0f), r.getRight(), r.getY() + 60.0f, false));
    g.fillRoundedRectangle (r, 2.0f);
    if (wear > 0.0f) { g.setColour (Colour (0xfff1e6c6).withAlpha (0.22f * wear)); g.fillRect (ins); }
}
// the rack's wood, lit as it stands out from the plate: walnut, as the Deck's arm rest. The frame has a rounded
// outer edge, a flat top and a bevel down into the well; the slats between the cassettes are rounded too.
static Image renderRackWood (Rectangle<float> rack, float pad, int slots, float scale)
{
    const int iw = (int) std::round (rack.getWidth() * scale), ih = (int) std::round (rack.getHeight() * scale);
    Image img (Image::ARGB, iw, ih, true);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    const float Lx = -0.48f, Ly = -0.56f, Lz = 0.68f;
    const float hx = Lx, hy = Ly, hz = Lz + 1.0f, hl = std::sqrt (hx * hx + hy * hy + hz * hz);
    const float R = 6.0f * scale, P = pad * scale, sw = (rack.getWidth() - 2 * pad) / (float) slots * scale, slatW = 3.2f * scale;
    const Colour dk (0xff4a2a14), md (0xff8a5630), lt (0xffc98f55);   // a warm, mid walnut, its grain showing
    for (int y = 0; y < ih; ++y)
        for (int x = 0; x < iw; ++x)
        {
            const float fx = (float) x + 0.5f, fy = (float) y + 0.5f;
            const float d = roundedInset (fx, fy, (float) iw, (float) ih, R);
            if (d < 0.0f) continue;
            float nx = 0.0f, ny = 0.0f, shade = 1.0f; bool vertical = false;
            Colour base;
            if (d < P)   // the frame
            {
                const float gx = roundedInset (fx + 1.0f, fy, (float) iw, (float) ih, R) - roundedInset (fx - 1.0f, fy, (float) iw, (float) ih, R);
                const float gy = roundedInset (fx, fy + 1.0f, (float) iw, (float) ih, R) - roundedInset (fx, fy - 1.0f, (float) iw, (float) ih, R);
                const float gl = jmax (1.0e-6f, std::sqrt (gx * gx + gy * gy));
                const float a = d / P;   // 0 at the outer edge, 1 at the well
                // the profile's slope: up over the roundover, flat, then down the bevel into the well
                const float slope = a < 0.34f ? 3.2f * std::pow (1.0f - a / 0.34f, 0.7f) : a > 0.8f ? -2.6f : 0.0f;
                nx = -slope * gx / gl; ny = -slope * gy / gl;
                vertical = std::abs (gx) > std::abs (gy);
                base = vertical ? woodAt (fx * 0.6f + 900.0f, fy * 0.6f, 52, dk, md, lt, 0.9f) : woodAt (fy * 0.6f, fx * 0.6f, 51, dk, md, lt, 0.9f);
            }
            else         // the well: the back board in shadow, the slats between the cassettes standing up from it
            {
                const float wx = fx - P;
                const float m = std::fmod (wx + sw * 0.5f, sw) - sw * 0.5f;   // distance from the nearest slat's centre
                const bool slat = std::abs (m) < slatW * 0.5f && wx > sw * 0.5f && wx < (float) iw - 2 * P - sw * 0.5f;
                if (slat)
                {
                    const float t = m / (slatW * 0.5f);
                    nx = t * 1.4f;
                    base = woodAt (fx * 0.6f + 400.0f, fy * 0.6f, 53, dk, md, lt, 0.9f);
                }
                else
                {
                    base = woodAt (fy * 0.6f + 200.0f, fx * 0.6f, 54, dk, md, lt, 0.7f).darker (0.55f);
                    // the frame's shadow falls into the well from the top and the left
                    const float din = d - P;
                    shade *= 0.55f + 0.45f * jlimit (0.0f, 1.0f, din / (6.0f * scale));
                }
            }
            const float nl = std::sqrt (nx * nx + ny * ny + 1.0f);
            const float ndl = jmax (0.0f, (nx * Lx + ny * Ly + Lz) / nl);
            shade *= 0.42f + 0.58f * ndl / Lz;
            const float ndh = jmax (0.0f, (nx * hx + ny * hy + hz) / (nl * hl));
            const float spec = 0.14f * std::pow (ndh, 14.0f);
            const float aa = jlimit (0.0f, 1.0f, d);   // (an anti-aliased outer edge)
            bd.setPixelColour (x, y, Colour::fromFloatRGBA (jlimit (0.0f, 1.0f, base.getFloatRed() * shade + spec),
                                                            jlimit (0.0f, 1.0f, base.getFloatGreen() * shade + spec * 0.95f),
                                                            jlimit (0.0f, 1.0f, base.getFloatBlue() * shade + spec * 0.85f), aa));
        }
    return img;
}
static void paintRack (Graphics& g, Rectangle<float> rack, int loaded, int count, int lifted = -1)
{
    // it stands a few millimetres off the plate: a soft shadow below and to the right
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (Colours::black.withAlpha (0.07f));
        g.fillRoundedRectangle (rack.translated (2.5f, 5.0f).expanded ((float) i * 1.2f), 6.0f + (float) i);
    }
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (rack.translated (1.5f, 3.0f), 6.0f);
    {
        static std::map<String, Image> cache;   // (rendered once per size)
        const String key = rack.toString();
        if (! cache.count (key)) cache[key] = renderRackWood (rack, 18.0f, 16, 3.0f);
        g.setOpacity (1.0f); g.drawImage (cache[key], rack);
    }
    const int slots = 16; const float pad = 18.0f, sw = (rack.getWidth() - 2 * pad) / (float) slots;
    const auto well = rack.reduced (pad);
    int t = 0;
    for (int k = 0; k < slots; ++k)
    {
        const auto cell = Rectangle<float> (well.getX() + (float) k * sw, well.getY(), sw, well.getHeight());
        if (t >= count) continue;
        if (t == loaded) { ++t; continue; }   // (the one in the machine: its slot stands empty) — but keep the order
        if (t != lifted) paintSpine (g, cell.reduced (3.4f, 4.0f), t, cassetteStyle (t).wear);
        ++t;
    }
}

// the iPad: every page as on the phone, with the same parts, but on a taller plate to the iPad's shape (held on its
// side): faders longer, keys and knobs a little larger and further apart. IP switches all the geometry below
static bool IP = false;
static float plateH() { return IP ? 576.0f : 377.0f; }
static int screenH() { return IP ? 592 : 393; }

static Page page1()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = screenH();
    L.plate = { 8.0f, 8.0f, 836.0f, plateH() }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f;
    L.maker = {};   // (the maker's name is on the cassette now)
    // four tracks
    const char* names[] = { "Gtr 1", "Gtr 2", "Vox", "" };
    const float gains[] = { 0.55f, 0.5f, 0.62f, 0.5f }, pans[] = { 0.3f, 0.7f, 0.5f, 0.5f }, fad[] = { 0.74f, 0.7f, 0.8f, 0.72f };
    for (int i = 0; i < 4; ++i)
    {
        const float x0 = 58.0f + (float) i * 104.0f, cx = x0 + 50.0f;
        L.brackets.push_back ({ String (i + 1), Rectangle<int> ((int) x0 + 4, IP ? 90 : 82, 92, 10) });
        P.knobs.push_back ({ "Gain", { cx, IP ? 158.0f : 122.0f }, IP ? 60.0f : 50.0f, gains[i], "cream", {}, "gain" + String (i) });
        L.keys.push_back (mk ("eq" + String (i), IP ? Rectangle<float> (x0 + 12.0f, 212.0f, 76.0f, 32.0f) : Rectangle<float> (x0 + 14.0f, 166.0f, 72.0f, 26.0f), "EQ / FX", "", false, true)); L.keys.back().aged = true;
        P.tapes.push_back ({ { cx, IP ? 266.0f : 208.0f }, 70.0f, names[i], i == 0 ? -2.0f : i == 1 ? 1.5f : i == 2 ? -1.0f : 0.5f });
        L.keys.push_back (mk ("rec" + String (i), IP ? Rectangle<float> (x0 + 2.0f, 342.0f, 44.0f, 62.0f) : Rectangle<float> (x0 + 4.0f, 240.0f, 40.0f, 50.0f), "REC", "", false, false));
        L.keys.push_back (mk ("mute" + String (i), IP ? Rectangle<float> (x0 + 2.0f, 440.0f, 44.0f, 44.0f) : Rectangle<float> (x0 + 4.0f, 298.0f, 40.0f, 34.0f), "MUTE", "", false, true));
        if (i == 2) P.lit.insert ("rec2");
        P.faders.push_back ({ { x0 + 70.0f, IP ? 296.0f : 222.0f }, IP ? 254.0f : 142.0f, fad[i], false, "", "fader" + String (i) });
    }
    // the machine: cassette, counter, transport, and below them undo, pitch, plate, songs; the master on the right
    const float rx = 488.0f;
    // (a true C-60 shape: on the phone up past the groove; on the iPad larger, below it)
    const Rectangle<float> cas = IP ? Rectangle<float> (rx, 96.0f, 250.0f, 250.0f * 150.0f / 231.0f) : Rectangle<float> (rx + 9.5f, 36.0f, 231.0f, 150.0f);
    const Rectangle<float> ctr = IP ? Rectangle<float> (677.0f, 414.0f, 60.0f, 30.0f) : Rectangle<float> (679.0f, 276.0f, 56.0f, 26.0f);
    P.cassette = cas;
    P.counter = ctr;
    P.extra = [=] (Graphics& g)
    {
        paintCassette (g, cas, "Sketch 07 - Tolia", false, 0.7f, 0.35f);
        paintCounter (g, ctr, "042");
    };
    L.keys.push_back (mk ("rtz", IP ? Rectangle<float> (676.0f, 488.0f, 62.0f, 36.0f) : Rectangle<float> (676.0f, 314.0f, 62.0f, 30.0f), "RTZ", "", false, true));
    const char* ids[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* icons[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* labs[] = { "REW", "FWD", "STOP", "PLAY", "REC" };
    const float tw = 250.0f, kw = (tw - 4 * 6.0f) / 5.0f;
    for (int k = 0; k < 5; ++k)
        L.keys.push_back (mk (ids[k], { rx + (float) k * (kw + 6.0f), IP ? 300.0f : 206.0f, kw, IP ? 66.0f : 56.0f }, labs[k], icons[k], true, false));
    P.lit.insert ("play");
    L.keys.push_back (mk ("undo", IP ? Rectangle<float> (rx, 412.0f, 62.0f, 36.0f) : Rectangle<float> (rx, 274.0f, 62.0f, 30.0f), "UNDO", "", false, false));
    P.knobs.push_back ({ "Pitch", { 585.0f, IP ? 462.0f : 300.0f }, IP ? 48.0f : 42.0f, 0.5f, "cream", {}, "pitch" });
    P.knobs.push_back ({ "Plate", { 637.0f, IP ? 462.0f : 300.0f }, IP ? 48.0f : 42.0f, 0.42f, "brass", {}, "plate" });
    L.keys.push_back (mk ("songs", IP ? Rectangle<float> (rx, 488.0f, 62.0f, 36.0f) : Rectangle<float> (rx, 314.0f, 62.0f, 30.0f), "SONGS", "", false, true));
    L.keys.push_back (mk ("rack", { 236.0f, 20.0f, 82.0f, 30.0f }, "CASSETTES", "", false, true));
    L.keys.push_back (mk ("sampler", { 324.0f, 20.0f, 78.0f, 30.0f }, "SAMPLER", "", false, true));
    L.keys.push_back (mk ("tuner", { 408.0f, 20.0f, 70.0f, 30.0f }, "TUNER", "", false, true));
    P.faders.push_back ({ { 776.0f, IP ? 106.0f : 92.0f }, IP ? 444.0f : 272.0f, 0.78f, false, "", "master" });
    P.words.push_back ({ { 776.0f, IP ? 92.0f : 80.0f }, "MASTER" });
    return P;
}

static Page page2()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = screenH();
    L.plate = { 8.0f, 8.0f, 836.0f, plateH() }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f;
    L.maker = {};
    // along the top: back to the tape, the four tracks, and this track's name
    L.keys.push_back (mk ("back", { 262.0f, 18.0f, 74.0f, 32.0f }, "< TAPE", "", false, true));
    for (int k = 0; k < 4; ++k)
        L.keys.push_back (mk ("t" + String (k), { 352.0f + (float) k * 46.0f, 18.0f, 40.0f, 32.0f }, String (k + 1), "", false, true));
    P.lit.insert ("t2");
    P.tapes.push_back ({ { 612.0f, 34.0f }, 84.0f, "Vox", -1.5f });
    // the strip in three sections, as on the plug-ins
    // EQ (Low, High; Mid with its Freq, ringed), FX (the brass: Drive, Comp, Reverb; Echo with its Time, ringed), Output (Pan, fader)
    const int by = IP ? 92 : 82;
    L.brackets.push_back ({ "EQ", Rectangle<int> (52, by, 224, 10) });
    L.brackets.push_back ({ "FX", Rectangle<int> (292, by, 264, 10) });
    L.brackets.push_back ({ "Output", Rectangle<int> (576, by, 210, 10) });
    const float ks = IP ? 68.0f : 60.0f, r1 = IP ? 172.0f : 134.0f, r2 = IP ? 320.0f : 232.0f;
    P.knobs.push_back ({ "Low",    { 108.0f, r1 }, ks, 0.45f, "cream", { "-", "+" }, "low" });
    P.knobs.push_back ({ "High",   { 220.0f, r1 }, ks, 0.56f, "cream", { "-", "+" }, "high" });
    P.knobs.push_back ({ "Mid",    { 108.0f, r2 }, ks, 0.6f,  "cream", { "-", "+" }, "mid" });
    P.knobs.push_back ({ "Freq",   { 220.0f, r2 }, ks, 0.5f,  "cream", { ".2", "6k" }, "freq" });
    P.knobs.push_back ({ "Drive",  { 334.0f, r1 }, ks, 0.35f, "brass", {}, "drive" });
    P.knobs.push_back ({ "Comp",   { 424.0f, r1 }, ks, 0.3f,  "brass", {}, "comp" });
    P.knobs.push_back ({ "Reverb", { 514.0f, r1 }, ks, 0.3f,  "brass", {}, "reverb" });
    P.knobs.push_back ({ "Echo",   { 379.0f, r2 }, ks, 0.3f,  "brass", {}, "echo" });
    P.knobs.push_back ({ "Time",   { 469.0f, r2 }, ks, 0.4f,  "cream", {}, "time" });
    P.knobs.push_back ({ "Pan",    { 636.0f, r1 }, ks, 0.5f,  "cream", { "L", "R" }, "pan" });
    const float rh = IP ? 112.0f : 98.0f;
    P.rings.push_back ({ 60.0f, IP ? r2 - 48.0f : 190.0f, 208.0f, rh });    // Mid and its Freq work together
    P.rings.push_back ({ 331.0f, IP ? r2 - 48.0f : 190.0f, 186.0f, rh });   // Echo and its Time
    P.faders.push_back ({ { 738.0f, IP ? 112.0f : 100.0f }, IP ? 420.0f : 258.0f, 0.78f, true, "", "fader" });
    // the full transport, centred along the bottom, larger; the counter under Pan with RTZ below it
    {
        const char* ids[] = { "rew", "ffw", "stop", "play", "rec" };
        const float kw = IP ? 76.0f : 66.0f, gap = IP ? 10.0f : 8.0f, total = 5 * kw + 4 * gap;
        const float x = IP ? 60.0f + (620.0f - total) * 0.5f : (836.0f - total) * 0.5f;   // (on the iPad: under EQ and FX, clear of the fader)
        for (int k = 0; k < 5; ++k)
            L.keys.push_back (mk (ids[k], { x + (float) k * (kw + gap), IP ? 466.0f : 302.0f, kw, IP ? 62.0f : 50.0f }, "", ids[k], false, false));
        const Rectangle<float> ctr = IP ? Rectangle<float> (603.0f, 256.0f, 66.0f, 30.0f) : Rectangle<float> (605.0f, 204.0f, 62.0f, 28.0f);
        P.counter = ctr;
        P.words.push_back ({ { 636.0f, IP ? 244.0f : 193.0f }, "COUNTER" });
        L.keys.push_back (mk ("rtz", IP ? Rectangle<float> (602.0f, 300.0f, 68.0f, 34.0f) : Rectangle<float> (602.0f, 244.0f, 68.0f, 28.0f), "RTZ", "", false, true));
        P.extra = [ctr] (Graphics& g) { paintCounter (g, ctr, "042"); };
    }
    P.lit.insert ("play");
    return P;
}


// the tuner's meter: a cream face in a brass frame, as the Console's VU, its scale in cents (-50 to +50), the needle
// on its pivot below, the note and its frequency printed big on the face
static void paintTunerMeter (Graphics& g, Rectangle<float> win, float cents, const String& note, const String& octave, const String& hz, bool live = false)
{
    Repair::plaque (g, win.expanded (8.0f), "", 53);
    const auto f = win;
    g.setColour (Colour (0xff1a1710)); g.fillRoundedRectangle (f, 3.0f);
    const auto face = f.reduced (5.0f);
    g.setGradientFill (ColourGradient (Colour (0xfff6edc8), face.getCentreX(), face.getBottom(), Colour (0xffe1d19c), face.getX(), face.getY(), true));
    g.fillRect (face);
    Random rng (9);
    for (int i = 0; i < 300; ++i)
    {
        g.setColour ((rng.nextBool() ? Colours::white : Colour (0xff6b5228)).withAlpha (0.04f + 0.04f * rng.nextFloat()));
        g.fillEllipse (Rectangle<float> (1.0f + rng.nextFloat() * 2.0f, 1.0f + rng.nextFloat() * 2.0f)
                           .withCentre ({ face.getX() + rng.nextFloat() * face.getWidth(), face.getY() + rng.nextFloat() * face.getHeight() }));
    }
    const Colour ink (0xff1d1a16), red (0xffbf3322);
    const Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.55f);
    const float R = face.getHeight() * 1.18f, span = 0.62f;   // (the arc: +-0.62 rad)
    auto at = [&] (float c, float r) { const float a = c / 50.0f * span; return Point<float> (pivot.x + std::sin (a) * r, pivot.y - std::cos (a) * r); };
    // the arc and its marks
    Path arc; arc.addCentredArc (pivot.x, pivot.y, R, R, 0.0f, -span, span, true);
    g.setColour (ink); g.strokePath (arc, PathStrokeType (1.2f));
    Path inTune; inTune.addCentredArc (pivot.x, pivot.y, R + 3.0f, R + 3.0f, 0.0f, -span * 0.1f, span * 0.1f, true);
    g.setColour (red); g.strokePath (inTune, PathStrokeType (4.0f));
    for (int c = -50; c <= 50; c += 5)
    {
        const bool big = c % 25 == 0, mid = c % 10 == 0;
        g.setColour (ink);
        g.drawLine (Line<float> (at ((float) c, R), at ((float) c, R - (big ? 13.0f : mid ? 9.0f : 6.0f))), big ? 1.6f : 1.0f);
        if (big || c == -10 || c == 10)
        {
            g.setFont (KintsugiFonts::serif (big ? 11.0f : 9.0f, true));
            const auto p = at ((float) c, R + 12.0f);
            g.drawText (c > 0 ? "+" + String (c) : String (c), Rectangle<float> (40.0f, 12.0f).withCentre (p), Justification::centred);
        }
    }
    g.setFont (KintsugiFonts::serif (10.0f, true).withExtraKerningFactor (0.2f));
    g.drawText ("FLAT", Rectangle<float> (face.getX() + 12.0f, face.getY() + 8.0f, 60.0f, 12.0f), Justification::centredLeft);
    g.drawText ("SHARP", Rectangle<float> (face.getRight() - 72.0f, face.getY() + 8.0f, 60.0f, 12.0f), Justification::centredRight);
    g.setFont (KintsugiFonts::serif (7.5f).withExtraKerningFactor (0.3f));
    g.drawText ("CENTS", Rectangle<float> (80.0f, 10.0f).withCentre ({ face.getCentreX() + 34.0f, face.getY() + 76.0f }), Justification::centred);
    if (live) return;   // (the app draws the note, the needle and the glass itself)
    // the note, big, and its frequency
    g.setColour (ink);
    g.setFont (KintsugiFonts::serif (54.0f, true));
    const auto nb = Rectangle<float> (80.0f, 56.0f).withCentre ({ face.getCentreX() - 6.0f, face.getBottom() - 46.0f });
    g.drawText (note, nb, Justification::centred);
    g.setFont (KintsugiFonts::serif (18.0f, true));
    g.drawText (octave, Rectangle<float> (24.0f, 20.0f).withPosition (nb.getRight() - 14.0f, nb.getBottom() - 24.0f), Justification::centredLeft);
    g.setFont (KintsugiFonts::serif (10.0f).withExtraKerningFactor (0.12f));
    g.drawText (hz, Rectangle<float> (120.0f, 12.0f).withCentre ({ face.getCentreX(), face.getBottom() - 10.0f }), Justification::centred);
    // the needle, from below the face
    {
        Graphics::ScopedSaveState s2 (g);
        g.reduceClipRegion (face.toNearestInt());
        const auto tip = at (cents, R + 2.0f), base = at (cents, R - face.getHeight() * 1.2f);
        g.setColour (Colours::black.withAlpha (0.18f)); g.drawLine (Line<float> (base.translated (1.5f, 1.5f), tip.translated (1.5f, 1.5f)), 1.6f);
        g.setColour (Colour (0xff141210)); g.drawLine (Line<float> (base, tip), 1.4f);
    }
    // the glass
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.16f), face.getX(), face.getY(), Colours::white.withAlpha (0.0f), face.getX() + face.getWidth() * 0.5f, face.getBottom(), false));
    g.fillRect (face);
    g.setColour (Colours::black.withAlpha (0.25f)); g.drawRect (face, 1.0f);
}

// page 3: the tuner (guitar, bass, ukulele, violin): the instrument, the meter, the strings
struct TunerGeo { Rectangle<float> win; Point<float> lamp; float lampScale, kw, kh, gap, sy; Point<float> ref, vol, inTune, refWord, strWord; float knob; };
static TunerGeo tunerGeo()
{
    if (IP) return { { 198.0f, 100.0f, 440.0f, 256.0f }, { 110.0f, 166.0f }, 2.7f, 76.0f, 60.0f, 12.0f, 444.0f,
                     { 110.0f, 312.0f }, { 726.0f, 312.0f }, { 110.0f, 226.0f }, { 726.0f, 226.0f }, { 418.0f, 426.0f }, 58.0f };
    return { { 258.0f, 88.0f, 320.0f, 186.0f }, { 148.0f, 118.0f }, 2.4f, 62.0f, 44.0f, 10.0f, 304.0f,
             { 148.0f, 222.0f }, { 690.0f, 222.0f }, { 148.0f, 162.0f }, { 690.0f, 146.0f }, { 418.0f, 292.0f }, 50.0f };
}
static Page page3()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = screenH();
    L.plate = { 8.0f, 8.0f, 836.0f, plateH() }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f;
    L.maker = {};
    L.keys.push_back (mk ("back", { 724.0f, 18.0f, 74.0f, 32.0f }, "< TAPE", "", false, true));
    const char* inst[] = { "GUITAR", "BASS", "UKULELE", "VIOLIN" };
    for (int k = 0; k < 4; ++k)
        L.keys.push_back (mk ("i" + String (k), { 237.0f + (float) k * 92.0f, 18.0f, 86.0f, 32.0f }, inst[k], "", false, true));
    P.lit.insert ("i0");
    // the meter, centred; the in-tune lamp and the reference pitch to its left
    const auto T = tunerGeo();
    const Rectangle<float> win = T.win;
    P.extra = [T] (Graphics& g)
    {
        paintTunerMeter (g, T.win, 3.0f, "A", "2", "110.2 HZ");
        { Graphics::ScopedSaveState ls (g); g.addTransform (AffineTransform::scale (T.lampScale, T.lampScale, T.lamp.x, T.lamp.y)); paintLamp (g, T.lamp, "amber", 1.0f); }
    };
    P.words.push_back ({ T.inTune, "IN TUNE" });
    P.knobs.push_back ({ "Concert A", T.ref, T.knob, 0.5f, "cream", {}, "ref" });
    // the strings: tap one to hear it; the one being tuned lights by itself
    const char* strings[] = { "E2", "A2", "D3", "G3", "B3", "E4" };
    const float kw = T.kw, gap = T.gap, total = 6 * kw + 5 * gap, x = (836.0f - total) * 0.5f;
    for (int k = 0; k < 6; ++k)
        L.keys.push_back (mk ("s" + String (k), { x + (float) k * (kw + gap), T.sy, kw, T.kh }, strings[k], "", false, false));
    P.lit.insert ("s1");
    P.words.push_back ({ T.strWord, "STRINGS" });
    (void) win;
    // the needle's damping and the sound: a small lever-like choice on the right
    P.knobs.push_back ({ "Volume", T.vol, T.knob, 0.4f, "brass", {}, "tone" });
    P.words.push_back ({ T.refWord, "REFERENCE TONE" });
    return P;
}

// ---- the sampler (page 5): a sound sampled from the input, played on two octaves of keys, recorded to the tape
// the sample's display: a cream face in a brass frame, the waveform, the trimmed start and end, the root note found
static void paintSampleDisplay (Graphics& g, Rectangle<float> win, const String& note, float start, float end, bool live = false)
{
    Repair::plaque (g, win.expanded (7.0f), "", 43);
    const auto face = win.reduced (4.0f);
    g.setGradientFill (ColourGradient (Colour (0xfff2e8cb), face.getX(), face.getY(), Colour (0xffdccb9c), face.getRight(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);
    if (live) return;   // (the app draws the sound, its trim, its root and the glass itself)
    const auto wave = face.reduced (10.0f, 14.0f).withTrimmedBottom (10.0f);
    const Colour ink (0xff2a2116);
    g.setColour (ink.withAlpha (0.18f)); g.fillRect (wave.getX(), wave.getCentreY() - 0.3f, wave.getWidth(), 0.6f);
    Path w; Random r (7);
    for (int i = 0; i <= 160; ++i)   // a plucked string: a quick rise, a long fall
    {
        const float t = (float) i / 160.0f, env = std::min (1.0f, t * 40.0f) * std::exp (-t * 3.2f);
        const float a = env * (0.55f + 0.45f * r.nextFloat()) * wave.getHeight() * 0.48f;
        const float x = wave.getX() + t * wave.getWidth();
        if (i == 0) w.startNewSubPath (x, wave.getCentreY()); w.lineTo (x, wave.getCentreY() - a); w.lineTo (x + wave.getWidth() / 320.0f, wave.getCentreY() + a);
    }
    g.setColour (ink.withAlpha (0.85f)); g.strokePath (w, PathStrokeType (0.7f));
    // the part outside the trim, dimmed; the trim's two markers in orange
    const float xs = wave.getX() + start * wave.getWidth(), xe = wave.getX() + end * wave.getWidth();
    g.setColour (Colour (0xffdccb9c).withAlpha (0.7f)); g.fillRect (wave.getX(), wave.getY(), xs - wave.getX(), wave.getHeight()); g.fillRect (xe, wave.getY(), wave.getRight() - xe, wave.getHeight());
    for (float x : { xs, xe })
    {
        g.setColour (Colour (0xffd2601e)); g.fillRect (x - 0.6f, wave.getY() - 4.0f, 1.2f, wave.getHeight() + 8.0f);
        Path h; h.addTriangle (x - 4.0f, wave.getY() - 6.0f, x + 4.0f, wave.getY() - 6.0f, x, wave.getY() - 1.0f); g.fillPath (h);
    }
    g.setColour (ink); g.setFont (KintsugiFonts::serif (9.0f, true).withExtraKerningFactor (0.12f));
    g.drawText ("ROOT " + note, face.withTrimmedLeft (10.0f).removeFromBottom (14.0f), Justification::centredLeft);
    g.setFont (KintsugiFonts::serif (9.0f).withExtraKerningFactor (0.12f));
    g.drawText ("1.8 S", face.withTrimmedRight (10.0f).removeFromBottom (14.0f), Justification::centredRight);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.16f), face.getX(), face.getY(), Colours::white.withAlpha (0.0f), face.getCentreX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);
}
// two octaves of keys: aged ivory naturals, black sharps, the pressed ones a little sunk and warm
static void paintPianoKeys (Graphics& g, Rectangle<float> r, int whites, const std::set<int>& down)
{
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.expanded (3.0f), 6.0f);
    const float ww = r.getWidth() / (float) whites;
    for (int k = 0; k < whites; ++k)
    {
        const auto kr = Rectangle<float> (r.getX() + (float) k * ww, r.getY(), ww, r.getHeight()).reduced (1.0f, 0.0f);
        const bool d = down.count (k * 2) > 0;
        g.setGradientFill (ColourGradient (d ? Colour (0xffe7d3a2) : Colour (0xfff4ead0), kr.getX(), kr.getY(), d ? Colour (0xffc8ad72) : Colour (0xffdccba0), kr.getX(), kr.getBottom(), false));
        g.fillRoundedRectangle (kr.withTrimmedTop (-3.0f), 3.0f);
        g.setColour (Colours::black.withAlpha (0.25f)); g.drawRoundedRectangle (kr.withTrimmedTop (-3.0f), 3.0f, 0.6f);
        if (! d) { g.setColour (Colours::black.withAlpha (0.12f)); g.fillRect (kr.withTop (kr.getBottom() - 6.0f)); }
        if (k % 7 == 0)   // the Cs named
        {
            g.setColour (Colour (0xff6b5a3c)); g.setFont (KintsugiFonts::serif (9.0f, true));
            g.drawText ("C" + String (3 + k / 7), kr.withTop (kr.getBottom() - 20.0f), Justification::centred);
        }
    }
    const int sharpsAfter[] = { 0, 1, 3, 4, 5 };   // (C# D#, F# G# A#)
    for (int o = 0; o * 7 < whites - 1; ++o)
        for (int si = 0; si < 5; ++si)
        {
            const int k = o * 7 + sharpsAfter[si]; if (k + 1 >= whites) continue;
            const auto br = Rectangle<float> (ww * 0.6f, r.getHeight() * 0.6f).withCentre ({ r.getX() + (float) (k + 1) * ww, r.getY() + r.getHeight() * 0.3f });
            const bool d = down.count (k * 2 + 1) > 0;
            g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (br.translated (1.0f, 2.0f), 2.5f);
            g.setGradientFill (ColourGradient (d ? Colour (0xff3a3128) : Colour (0xff2a2622), br.getX(), br.getY(), d ? Colour (0xff1a1510) : Colour (0xff0c0b0a), br.getX(), br.getBottom(), false));
            g.fillRoundedRectangle (br, 2.5f);
            g.setColour (Colours::white.withAlpha (d ? 0.05f : 0.14f)); g.fillRoundedRectangle (br.reduced (br.getWidth() * 0.2f, 2.0f).withHeight (br.getHeight() * 0.7f), 2.0f);
        }
}
static Rectangle<float> sampleWin() { return IP ? Rectangle<float> (68.0f, 112.0f, 230.0f, 100.0f) : Rectangle<float> (68.0f, 100.0f, 230.0f, 82.0f); }
static Rectangle<float> pianoRect() { return IP ? Rectangle<float> (22.0f, 384.0f, 792.0f, 166.0f) : Rectangle<float> (22.0f, 252.0f, 792.0f, 112.0f); }
static Page page5()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = screenH();
    L.plate = { 8.0f, 8.0f, 836.0f, plateH() }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f; L.maker = {};
    L.keys.push_back (mk ("back", { 724.0f, 18.0f, 74.0f, 32.0f }, "< TAPE", "", false, true));
    // the sample: the display, SAMPLE to take a new one, LOOP, the octave
    const int by = IP ? 92 : 80;
    L.brackets.push_back ({ "SAMPLE", Rectangle<int> (60, by, 246, 10) });
    const Rectangle<float> win = sampleWin(), piano = pianoRect();
    P.extra = [win, piano] (Graphics& g)
    {
        paintSampleDisplay (g, win, "A2", 0.04f, 0.82f);
        paintPianoKeys (g, piano, 15, { 10, 14, 18 });   // (an A minor chord held: A3, C4, E4)
    };
    const float ky = IP ? 236.0f : 196.0f, kh = IP ? 40.0f : 34.0f;
    L.keys.push_back (mk ("sample", { 62.0f, ky, 62.0f, kh }, "SAMPLE", "", false, false));
    P.lit.insert ("sample");
    L.keys.push_back (mk ("loop", { 128.5f, ky, 50.0f, kh }, "LOOP", "", false, true));
    P.lit.insert ("loop");
    // the direction: one key, its label the mode it is in (FWD, REV, ALT); each press the next. The three are
    // the same key, drawn as the mode it is in (the app shows one)
    for (auto [id, lab] : { std::pair<const char*, const char*> { "dir-fwd", "FWD" }, { "dir-rev", "REV" }, { "dir-alt", "ALT" } })
        L.keys.push_back (mk (id, { 183.0f, ky, 50.0f, kh }, lab, "", false, true));
    L.keys.push_back (mk ("octdn", { 237.5f, ky, 31.0f, kh }, "OCT-", "", false, true));
    L.keys.push_back (mk ("octup", { 273.0f, ky, 31.0f, kh }, "OCT+", "", false, true));
    // the sound: four knobs
    L.brackets.push_back ({ "SOUND", Rectangle<int> (322, by, 258, 10) });
    // (two rows: the sound itself; then its tuning and the track's own reverb and echo, which are not printed)
    const char* names[] = { "Attack", "Release", "Tune", "Reverb", "Echo", "Time" };
    const float vals[] = { 0.1f, 0.45f, 0.5f, 0.35f, 0.25f, 0.4f };
    for (int k = 0; k < 6; ++k)
        P.knobs.push_back ({ names[k], { 382.0f + (float) (k % 3) * 70.0f, (IP ? 146.0f : 124.0f) + (float) (k / 3) * (IP ? 92.0f : 70.0f) }, IP ? 46.0f : 38.0f, vals[k], k == 2 ? "cream" : "brass", {}, String (names[k]).toLowerCase() });
    P.rings.push_back (IP ? Rectangle<float> (411.0f, 196.0f, 152.0f, 88.0f) : Rectangle<float> (415.0f, 162.0f, 144.0f, 72.0f));   // Echo and its Time work together
    // the tape: which track to play onto, and the transport
    L.brackets.push_back ({ "TAPE", Rectangle<int> (596, by, 220, 10) });
    for (int k = 0; k < 4; ++k)
        L.keys.push_back (mk ("t" + String (k), { 600.0f + (float) k * 54.0f, IP ? 114.0f : 100.0f, 48.0f, IP ? 36.0f : 30.0f }, String (k + 1), "", false, true));
    P.lit.insert ("t1");
    const char* ids[] = { "stop", "play", "rec" };
    const char* labs[] = { "STOP", "PLAY", "REC" };
    for (int k = 0; k < 3; ++k)
        L.keys.push_back (mk (ids[k], { 600.0f + (float) k * 72.0f, IP ? 164.0f : 140.0f, 66.0f, IP ? 56.0f : 48.0f }, labs[k], ids[k], true, false));
    P.counter = IP ? Rectangle<float> (604.0f, 240.0f, 62.0f, 32.0f) : Rectangle<float> (604.0f, 200.0f, 60.0f, 28.0f);
    L.keys.push_back (mk ("rtz", IP ? Rectangle<float> (676.0f, 238.0f, 62.0f, 36.0f) : Rectangle<float> (676.0f, 198.0f, 62.0f, 32.0f), "RTZ", "", false, true));
    return P;
}

static Rectangle<float> rackAreaFn() { return IP ? Rectangle<float> (38.0f, 150.0f, 760.0f, 316.0f) : Rectangle<float> (88.0f, 80.0f, 660.0f, 274.0f); }
#define rackArea rackAreaFn()
// the cassette taken out, big, and what is beside it
struct LiftGeo { Rectangle<float> big; float tx, ty; Rectangle<float> noises, putback, load; };
static LiftGeo liftGeo()
{
    if (IP) return { { 300.0f, 112.0f, 440.0f, 440.0f * 150.0f / 231.0f }, 40.0f, 170.0f, { 40.0f, 270.0f, 170.0f, 40.0f }, { 360.0f, 440.0f, 140.0f, 48.0f }, { 520.0f, 440.0f, 140.0f, 48.0f } };
    return { { 300.0f, 76.0f, 340.0f, 340.0f * 150.0f / 231.0f }, 40.0f, 120.0f, { 40.0f, 222.0f, 150.0f, 34.0f }, { 330.0f, 312.0f, 130.0f, 42.0f }, { 480.0f, 312.0f, 130.0f, 42.0f } };
}
static Page page4 (int lifted)
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = screenH();
    L.plate = { 8.0f, 8.0f, 836.0f, plateH() }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f; L.maker = {};
    L.keys.push_back (mk ("back", { 724.0f, 18.0f, 74.0f, 32.0f }, "< TAPE", "", false, true));
    P.words.push_back ({ { 418.0f, 36.0f }, "PICK A CASSETTE" });
    const int loaded = 0;
    P.extra = [loaded, lifted] (Graphics& g)
    {
        paintRack (g, rackArea, loaded, cassetteCount(), lifted);
        if (lifted < 0) return;
        // taken out: the rack dims, the cassette lies big in front of it, what it sounds like beside it
        g.setColour (Colour (0xff0c100d).withAlpha (0.72f)); g.fillRect (Rectangle<float> (0.0f, 70.0f, 836.0f, plateH() - 70.0f));
        cassetteType = lifted;
        const auto G = liftGeo();
        const Rectangle<float> win = G.big;
        paintCassette (g, win, "", false, 0.7f, 0.35f);
        cassetteType = 0;
        const auto& st = cassetteStyle (lifted);
        g.setColour (Palette::cream);
        g.setFont (KintsugiFonts::serif (22.0f, true).withExtraKerningFactor (0.1f));
        g.drawText (st.name, Rectangle<float> (G.tx, G.ty, 250.0f, 28.0f), Justification::centredLeft);
        g.setFont (KintsugiFonts::serif (11.0f).withExtraKerningFactor (0.12f));
        const bool loop = st.loopSeconds > 0;
        StringArray lines;
        if (loop) lines = { "AN ENDLESS LOOP, " + String (st.loopSeconds) + " SECONDS.", "LAYERS PILE UP AS IT GOES", "ROUND, EACH WEARING A LITTLE." };
        else lines = { "COFFEE-STAINED. MUFFLED,", "IT WOBBLES AND DROPS OUT NOW", "AND THEN. LO-FI." };
        for (int i = 0; i < lines.size(); ++i) g.drawText (lines[i], Rectangle<float> (G.tx, G.ty + 36.0f + (float) i * 16.0f, 250.0f, 14.0f), Justification::centredLeft);
        if (loop)   // its tape noises (the splice ticking past, the motor), on or off
        {
            auto k = mk ("noises", G.noises, "TAPE NOISES", "", false, true);
            g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (k.r.expanded (1.8f), 5.5f);
            paintKey (g, k, true);
            g.setColour (Palette::cream.withAlpha (0.7f)); g.setFont (KintsugiFonts::serif (9.0f).withExtraKerningFactor (0.1f));
            g.drawText ("THE SPLICE TICKING, THE MOTOR", Rectangle<float> (G.noises.getX(), G.noises.getBottom() + 6.0f, 250.0f, 12.0f), Justification::centredLeft);
        }
        for (auto k : { mk ("putback", G.putback, "PUT IT BACK", "", false, true), mk ("load", G.load, "LOAD IT", "", false, false) })
        {
            g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (k.r.expanded (1.8f), 5.5f);
            paintKey (g, k, false);
        }
    };
    if (lifted >= 0)
    {
        L.keys.push_back (mk ("putback", liftGeo().putback, "PUT IT BACK", "", false, true));
        L.keys.push_back (mk ("load", liftGeo().load, "LOAD IT", "", false, false));
    }
    return P;
}

// the plate with this page's print: like Deck's background, with Tape-244's title and the knobs' scales
static Image renderBackground (Page& P, float scale)
{
    auto& L = P.L;
    const int W = (int) L.plate.getWidth(), H = (int) L.plate.getHeight();
    Random rng (2027);
    Image plate = buildPlateBase (W, H, scale, rng, false, false);
    {
        Graphics g (plate);
        {
            Graphics::ScopedSaveState s (g);
            g.addTransform (AffineTransform::scale (scale));
            g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (14.0f, L.grooveY, (float) W - 28.0f, 1.6f);
            g.setColour (Colours::white.withAlpha (0.18f)); g.fillRect (14.0f, L.grooveY + 1.6f, (float) W - 28.0f, 1.0f);
            for (float gy : P.grooves)
            {
                g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (14.0f, gy, (float) W - 28.0f, 1.6f);
                g.setColour (Colours::white.withAlpha (0.18f)); g.fillRect (14.0f, gy + 1.6f, (float) W - 28.0f, 1.0f);
            }
        }
        Image print (Image::ARGB, plate.getWidth(), plate.getHeight(), true);
        {
            Graphics pg (print);
            pg.addTransform (AffineTransform::scale (scale));
            pg.setColour (Palette::cream);
            pg.setFont (KintsugiFonts::serif (L.titleSize).withExtraKerningFactor (0.14f));
            pg.drawText ("TAPE-244", Rectangle<float> (L.title.x, L.title.y, 300.0f, L.titleSize * 1.15f), Justification::centredLeft);
            for (auto& b : L.brackets) drawSectionBracket (pg, b.r, b.title, false);
            printKnobs (pg, P.knobs);
            for (auto& f : P.faders) printFaderScale (pg, f, f.scale);
            for (auto& r : P.rings)   // a fine printed ring round a pair that works together
            {
                pg.drawRoundedRectangle (r, 16.0f, 1.2f);
                pg.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre ({ r.getCentreX(), r.getY() }));
            }
            pg.setFont (KintsugiFonts::serif (10.0f).withExtraKerningFactor (0.16f));
            for (auto& [p, w] : P.words) pg.drawText (w, Rectangle<float> (120.0f, 12.0f).withCentre (p), Justification::centred);
            const auto m = L.maker;
            if (! m.isEmpty())
            {
                pg.setFont (KintsugiFonts::serif (8.5f).withExtraKerningFactor (0.42f));
                pg.drawText ("RELUCTANT", Rectangle<float> (m.getCentreX() - 110.0f, m.getY(), 220.0f, 12.0f), Justification::centred);
                pg.setFont (KintsugiFonts::serif (17.0f).withExtraKerningFactor (0.12f));
                pg.drawText ("ASTRONAUT", Rectangle<float> (m.getCentreX() - 130.0f, m.getY() + 10.0f, 260.0f, 22.0f), Justification::centred);
            }
        }
        wearPrint (print, 78, 1.0f);
        g.drawImageAt (print, 0, 0);

        Graphics::ScopedSaveState s (g);
        g.addTransform (AffineTransform::scale (scale));
        const float w = (float) W, h = (float) H, pi = MathConstants<float>::pi;
        Random life (8128);
        for (int i = 0; i < (int) (w + h) / 3; ++i)
        {
            const bool horiz = life.nextBool(); const float t = life.nextFloat();
            const Point<float> p = horiz ? Point<float> (t * w, life.nextBool() ? life.nextFloat() * 5.0f : h - life.nextFloat() * 5.0f)
                                         : Point<float> (life.nextBool() ? life.nextFloat() * 5.0f : w - life.nextFloat() * 5.0f, t * h);
            g.setColour (Colour (0xffb7bbb1).withAlpha (0.10f + 0.18f * life.nextFloat()));
            g.fillEllipse (Rectangle<float> (1.0f + life.nextFloat() * 3.0f, 0.8f + life.nextFloat() * 1.6f).withCentre (p));
        }
        for (int i = 0; i < 14; ++i)
        {
            const Point<float> a (life.nextFloat() * w, life.nextFloat() * h);
            const float len = 10.0f + life.nextFloat() * 40.0f, ang = life.nextFloat() * pi;
            Path sc; sc.startNewSubPath (a);
            sc.quadraticTo (a.getPointOnCircumference (len * 0.5f, ang + 0.05f), a.getPointOnCircumference (len, ang));
            g.setColour (Colour (0xffb9bcb4).withAlpha (0.12f + 0.2f * life.nextFloat()));
            g.strokePath (sc, PathStrokeType (0.35f + 0.3f * life.nextFloat()));
        }
        Repair::dent (g, { w - 11.0f, h * 0.62f }, 9.0f, 22.0f, 0.08f, 0.15f, 0.55f, 1.4f, 12);
        const float si = 28.0f;
        Repair::screw (g, { si, si }, 0.4f);  Repair::screw (g, { w - si, si }, 0.7f);
        Repair::screw (g, { si, h - si }, 2.1f); Repair::screw (g, { w - si, h - si }, 1.3f);
        for (auto& k : L.keys)
            if (k.id == "play" || k.id == "stop" || k.id == "rec")
                Repair::fingerWear (g, k.r.getCentre(), jmax (k.r.getWidth(), k.r.getHeight()) * 0.45f, 1.4f, 3.2f, 1.0f);
        for (auto& k : L.keys)
        {
            g.setColour (Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (k.r.expanded (1.8f), k.big ? 7.0f : 5.5f);
            g.setColour (Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (k.r.expanded (2.3f).translated (0.4f, 0.6f), k.big ? 7.5f : 6.0f, 0.6f);
        }
    }
    // the cassette's slot: a brass frame round a black well, part of the plate (so only the cassette turns over)
    if (P.cassette.getWidth() > 0)
    {
        Graphics g (plate);
        g.addTransform (AffineTransform::scale (scale));
        Repair::plaque (g, P.cassette.expanded (7.0f), "", 41);
        g.setColour (Colour (0xff0b0b0a)); g.fillRoundedRectangle (P.cassette, 3.0f);
        g.setColour (Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (P.cassette.reduced (0.5f), 3.0f, 1.0f);
    }
    // the fader slots (their caps ride above, drawn live)
    {
        Graphics g (plate);
        g.addTransform (AffineTransform::scale (scale));
        for (auto f : P.faders)   // (the slot with the cap at the bottom for its upper half, at the top for its lower half)
            for (int half = 0; half < 2; ++half)
            {
                Graphics::ScopedSaveState ss (g);
                const float mid = f.top.y + f.height * 0.5f;
                g.reduceClipRegion (Rectangle<float> (f.top.x - 9.0f, half == 0 ? f.top.y - 40.0f : mid, 18.0f, f.height * 0.5f + 40.0f).toNearestInt());
                f.value = half == 0 ? 0.0f : 1.0f; paintFader (g, f);
            }
    }
    return roundedEdge (L, plate, scale);
}

// the mock-up: the background and everything that moves, in one picture
static Image renderPage (Page& P, float scale)
{
    auto& L = P.L;
    Image img = renderBackground (P, scale);
    Graphics g (img);
    g.addTransform (AffineTransform::scale (scale));
    g.addTransform (AffineTransform::translation (L.plate.getX(), L.plate.getY()));
    for (auto& f : P.faders) paintFader (g, f);
    for (auto& k : P.knobs) paintKnob (g, k);
    for (auto& k : L.keys) paintKey (g, k, P.lit.count (k.id) > 0);
    int seed = 3;
    for (auto& [c, w, name, tilt] : P.tapes) paintTape (g, c, w, name, tilt, seed++);
    if (P.extra) P.extra (g);
    // the phone's own parts, so the safe areas show
    g.addTransform (AffineTransform::translation (-L.plate.getX(), -L.plate.getY()));
    g.setColour (Colours::black);
    if (! IP) g.fillRoundedRectangle (Rectangle<float> (37.0f, 126.0f).withCentre ({ 29.5f, L.screenH * 0.5f }), 18.5f);   // (the iPad has no island)
    g.setColour (Colours::white);
    g.fillRoundedRectangle (Rectangle<float> (134.0f, 5.0f).withCentre ({ L.screenW * 0.5f, (float) L.screenH - 8.0f }), 2.5f);
    return img;
}
} // namespace Tape

namespace Tape
{
// the Home Screen icon: a corner of the plate in its case, TAPE over 244 in the suite's print, the red record key below
static Image renderIcon (int size)
{
    const float scale = (float) size / 180.0f;
    Layout L; L.screenW = 180; L.screenH = 180; L.plate = { 12.0f, 12.0f, 156.0f, 156.0f };
    Random rng (2027);
    Image plate = buildPlateBase (156, 156, scale, rng, false, false);
    {
        Graphics g (plate);
        Image print (Image::ARGB, plate.getWidth(), plate.getHeight(), true);
        {
            Graphics pg (print);
            pg.addTransform (AffineTransform::scale (scale));
            pg.setColour (Palette::cream);
            pg.setFont (KintsugiFonts::serif (40.0f).withExtraKerningFactor (0.10f));
            pg.drawText ("TAPE", Rectangle<float> (0.0f, 22.0f, 156.0f, 44.0f), Justification::centred);
            pg.fillRect (34.0f, 72.0f, 88.0f, 1.5f);
            pg.setFont (KintsugiFonts::serif (19.0f).withExtraKerningFactor (0.30f));
            pg.drawText ("244", Rectangle<float> (0.0f, 78.0f, 156.0f, 24.0f), Justification::centred);
        }
        wearPrint (print, 78, 0.8f);
        g.drawImageAt (print, 0, 0);
        g.addTransform (AffineTransform::scale (scale));
        KeyDef rec = mk ("rec", { 54.0f, 112.0f, 48.0f, 30.0f }, "", "rec", false, false);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (rec.r.expanded (1.8f), 5.5f);
        paintKey (g, rec, false);
        Repair::screw (g, { 20.0f, 20.0f }, 0.4f); Repair::screw (g, { 136.0f, 20.0f }, 0.7f);
        Repair::screw (g, { 20.0f, 136.0f }, 2.1f); Repair::screw (g, { 136.0f, 136.0f }, 1.3f);
    }
    Image icon = buildHousingImage (4, 180, 180, L.plate, scale, false);
    Graphics g (icon);
    g.drawImageAt (plate, (int) std::round (12 * scale), (int) std::round (12 * scale));
    return icon.rescaled (size, size, Graphics::highResamplingQuality);
}

static String num (float v) { return String (v, 2); }
static String rectJ (Rectangle<float> r) { return "[" + num (r.getX()) + "," + num (r.getY()) + "," + num (r.getWidth()) + "," + num (r.getHeight()) + "]"; }

// everything the web app is drawn from: backgrounds, sprites, and where each thing sits (layout.json)
static void writeAssetsImpl (const File& out);
static void writeAssets (const File& out) { loopBare = true; writeAssetsImpl (out); loopBare = false; }
static void writeAssetsImpl (const File& out)
{
    const float scale = 3.0f;
    out.createDirectory();
    String json = "{\"thumb\":" + String (::Layout::faderThumb) + ",\"pages\":{";
    std::set<String> knobStrips;
    int pn = 0;
    for (auto P : { page1(), page2(), page3(), page4 (-1), page5() })
    {
        ++pn;
        auto& L = P.L;
        const String pg = "p" + String (pn);
        if (pn == 3)   // (the string keys change with the instrument: drawn from their own sprites, below)
            L.keys.erase (std::remove_if (L.keys.begin(), L.keys.end(), [] (const KeyDef& k) { return k.id.startsWith ("s"); }), L.keys.end());
        savePNG (renderBackground (P, scale), out.getChildFile ("bg-" + pg + ".png"));
        json << (pn > 1 ? "," : "") << "\"" << pg << "\":{\"screen\":[" << L.screenW << "," << L.screenH << "],\"plate\":" << rectJ (L.plate) << ",\"keys\":[";
        for (size_t i = 0; i < L.keys.size(); ++i)
        {
            auto& k = L.keys[i];
            const float pad = keyPad (k);
            for (int lit = 0; lit < 2; ++lit)
                savePNG (sprite (k.r.expanded (pad), scale, [&] (Graphics& g) { paintKey (g, k, lit == 1); }),
                         out.getChildFile ("key-" + pg + "-" + k.id + (lit ? "-down" : "-up") + ".png"));
            json << (i ? "," : "") << "{\"id\":\"" << k.id << "\",\"r\":" << rectJ (k.r) << ",\"pad\":" << num (pad) << "}";
        }
        json << "],\"knobs\":[";
        for (size_t i = 0; i < P.knobs.size(); ++i)
        {
            auto& k = P.knobs[i];
            const String strip = "knob-" + k.kind + "-" + String ((int) k.size);
            if (knobStrips.insert (strip).second)
            {
                const int frames = 61;
                auto st = sprite ({ 0.0f, 0.0f, k.size, k.size * frames }, scale, [&] (Graphics& g)
                {
                    for (int f = 0; f < frames; ++f)
                    {
                        KnobDef kk = k; kk.value = (float) f / (float) (frames - 1); kk.c = { k.size * 0.5f, k.size * ((float) f + 0.5f) };
                        paintKnob (g, kk);
                    }
                });
                savePNG (st, out.getChildFile (strip + ".png"));
            }
            json << (i ? "," : "") << "{\"id\":\"" << k.id << "\",\"c\":[" << num (k.c.x) << "," << num (k.c.y) << "],\"size\":" << num (k.size)
                 << ",\"strip\":\"" << strip << "\"}";
        }
        json << "],\"faders\":[";
        for (size_t i = 0; i < P.faders.size(); ++i)
        {
            auto& f = P.faders[i];
            json << (i ? "," : "") << "{\"id\":\"" << f.id << "\",\"x\":" << num (f.top.x) << ",\"y\":" << num (f.top.y) << ",\"h\":" << num (f.height) << "}";
        }
        json << "],\"tapes\":[";
        int seed = 3;
        for (size_t i = 0; i < P.tapes.size(); ++i)
        {
            auto& [c, w, name, tilt] = P.tapes[i];
            const auto area = Rectangle<float> (w + 14.0f, 34.0f).withCentre (c);
            const int sd = seed++;
            savePNG (sprite (area, scale, [&] (Graphics& g) { paintTape (g, c, w, "", tilt, sd); }), out.getChildFile ("tape-" + pg + "-" + String ((int) i) + ".png"));
            json << (i ? "," : "") << "{\"c\":[" << num (c.x) << "," << num (c.y) << "],\"w\":" << num (w) << ",\"tilt\":" << num (tilt) << ",\"area\":" << rectJ (area) << "}";
        }
        json << "]";
        if (P.counter.getWidth() > 0)
        {
            const auto r = P.counter;
            const auto ap = Rectangle<float> (r.getWidth() / 3.0f - 3.0f, r.getHeight() - 3.0f);
            const float itemH = ap.getHeight() * 0.95f;
            Rectangle<float> strip (0.0f, 0.0f, ap.getWidth(), itemH * 11.0f);
            savePNG (sprite (strip, scale, [&] (Graphics& g)
            {
                g.setColour (Colour (0xffe9dcb8)); g.fillRect (strip);
                for (int i = 0; i < 11; ++i)
                {
                    g.setColour (Colour (0xff1c1812));
                    g.setFont (KintsugiFonts::serif (ap.getHeight() * 0.78f, true));
                    g.drawText (drumItems[i], Rectangle<float> (0.0f, (float) i * itemH, ap.getWidth(), itemH), Justification::centred);
                }
            }), out.getChildFile ("drum-strip-" + pg + ".png"));
            savePNG (sprite (ap, scale, [&] (Graphics& g) { paintDrumShade (g, ap); }), out.getChildFile ("drum-shade-" + pg + ".png"));
            // the counter's well
            savePNG (sprite (r.expanded (6.0f), scale, [&] (Graphics& g)
            {
                g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (r.expanded (3.0f).translated (0.6f, 1.2f), 4.0f);
                g.setColour (Colour (0xff0b0b0a)); g.fillRoundedRectangle (r.expanded (3.0f), 4.0f);
            }), out.getChildFile ("counter-" + pg + ".png"));
            json << ",\"counter\":" << rectJ (r) << ",\"counterArea\":" << rectJ (r.expanded (6.0f)) << ",\"drumItemH\":" << num (itemH);
        }
        if (P.cassette.getWidth() > 0)
        {
            const auto win = P.cassette;
            const auto area = win.expanded (10.0f);
            const auto geo = cassetteGeom (win);
            const auto ha = Rectangle<float> (geo.hub * 2.0f + 4.0f, geo.hub * 2.0f + 4.0f).withCentre ({ 0.0f, 0.0f });
            String looks;
            for (int t = 0; t < cassetteCount(); ++t)   // every look: both sides, its hub, its tape's colours
            {
                cassetteType = t;
                std::vector<RollerDef> rollers;
                for (int side = 0; side < 2; ++side)
                {
                    if (side == 0) rollerSink = &rollers;   // (the rollers turn, so they are not in the picture)
                    savePNG (sprite (area, scale, [&] (Graphics& g) { paintCassette (g, win, "", side == 1, 0, 0, 1); }), out.getChildFile ("cassette-" + String (t) + (side ? "-B" : "-A") + ".png"));
                    if (side == 1) rollerSink = nullptr;
                }
                String rj;
                for (size_t i = 0; i < rollers.size(); ++i)
                {
                    const auto& rd = rollers[i];
                    const auto ra = Rectangle<float> (rd.rad * 2.0f + 4.0f, rd.rad * 2.0f + 4.0f).withCentre ({ 0.0f, 0.0f });
                    savePNG (sprite (ra, scale, [&] (Graphics& g) { paintRoller (g, { 0.0f, 0.0f }, rd.rad, rd.tab); }), out.getChildFile ("roller-" + String (t) + "-" + String ((int) i) + ".png"));
                    rj << (i ? "," : "") << "[" << num (rd.c.x) << "," << num (rd.c.y) << "," << num (rd.rad) << "]";
                }
                savePNG (sprite (ha, scale, [&] (Graphics& g) { paintHub (g, { 0.0f, 0.0f }, geo.hub, 0.0f); }), out.getChildFile ("hub-" + String (t) + ".png"));
                const auto& st = cassetteStyle (t);
                looks << (t ? "," : "") << "{\"name\":\"" << st.name << "\",\"packA\":\"#" << st.packA.toDisplayString (false) << "\",\"packB\":\"#" << st.packB.toDisplayString (false)
                      << "\",\"ink\":\"#" << st.ink.toDisplayString (false) << "\",\"loop\":" << st.loopSeconds << ",\"rollers\":[" << rj << "]}";
            }
            cassetteType = 0;
            json << ",\"cassette\":{\"win\":" << rectJ (win) << ",\"area\":" << rectJ (area) << ",\"rw\":" << rectJ (geo.rw) << ",\"lab\":" << rectJ (geo.lab)
                 << ",\"ly\":" << num (geo.ly) << ",\"hub\":" << num (geo.hub) << ",\"hubArea\":" << rectJ (ha)
                 << ",\"hubs\":[[" << num (geo.hubs[0].x) << "," << num (geo.hubs[0].y) << "],[" << num (geo.hubs[1].x) << "," << num (geo.hubs[1].y) << "]]"
                 << ",\"sh\":" << rectJ (geo.sh) << ",\"looks\":[" << looks << "]}";
        }
        if (pn == 5)
        {
            // the sampler: the display's frame and face, the keys up and all down (the app takes each pressed key from
            // the second), and where all that is
            const Rectangle<float> win = sampleWin(), piano = pianoRect();
            savePNG (sprite (win.expanded (12.0f), scale, [&] (Graphics& g) { paintSampleDisplay (g, win, "", 0, 1, true); }), out.getChildFile ("sample-face.png"));
            std::set<int> all; for (int k = 0; k < 40; ++k) all.insert (k);
            savePNG (sprite (piano.expanded (6.0f), scale, [&] (Graphics& g) { paintPianoKeys (g, piano, 15, {}); }), out.getChildFile ("piano-up.png"));
            savePNG (sprite (piano.expanded (6.0f), scale, [&] (Graphics& g) { paintPianoKeys (g, piano, 15, all); }), out.getChildFile ("piano-down.png"));
            const auto face = win.reduced (4.0f), wave = face.reduced (10.0f, 14.0f).withTrimmedBottom (10.0f);
            json << ",\"sampler\":{\"area\":" << rectJ (win.expanded (12.0f)) << ",\"face\":" << rectJ (face) << ",\"wave\":" << rectJ (wave)
                 << ",\"piano\":" << rectJ (piano) << ",\"pianoArea\":" << rectJ (piano.expanded (6.0f)) << ",\"whites\":15}";
        }
        if (pn == 4)
        {
            // the rack (no cassettes in it), each cassette's spine in its own slot, each one big as when taken out, the two keys
            const auto ra = rackArea.expanded (16.0f);
            savePNG (sprite (ra, scale, [&] (Graphics& g) { paintRack (g, rackArea, -1, 0); }), out.getChildFile ("rack.png"));
            const auto well = rackArea.reduced (18.0f); const float sw = well.getWidth() / 16.0f;
            const auto G = liftGeo();
            const Rectangle<float> big = G.big;
            json << ",\"rack\":{\"area\":" << rectJ (ra) << ",\"big\":" << rectJ (big.expanded (12.0f)) << ",\"text\":[" << num (G.tx) << "," << num (G.ty) << "],\"cells\":[";
            for (int t = 0; t < cassetteCount(); ++t)
            {
                const Rectangle<float> cell (well.getX() + (float) t * sw, well.getY(), sw, well.getHeight());
                const auto sa = cell.expanded (3.0f);
                savePNG (sprite (sa, scale, [&] (Graphics& g) { paintSpine (g, cell.reduced (3.4f, 4.0f), t, cassetteStyle (t).wear); }), out.getChildFile ("spine-" + String (t) + ".png"));
                cassetteType = t;
                savePNG (sprite (big.expanded (12.0f), scale, [&] (Graphics& g) { paintCassette (g, big, "", false, 0.6f, 0.4f, cassetteStyle (t).loopSeconds > 0 ? 1 : 3); }), out.getChildFile ("cassette-big-" + String (t) + ".png"));
                json << (t ? "," : "") << "{\"cell\":" << rectJ (cell) << ",\"area\":" << rectJ (sa) << "}";
            }
            cassetteType = 0;
            json << "],\"keys\":[";
            int i = 0;
            for (auto k : { mk ("putback", G.putback, "PUT IT BACK", "", false, true), mk ("load", G.load, "LOAD IT", "", false, false),
                            mk ("noises", G.noises, "TAPE NOISES", "", false, true) })
            {
                const float pad = keyPad (k);
                for (int lit = 0; lit < 2; ++lit)
                    savePNG (sprite (k.r.expanded (pad), scale, [&] (Graphics& g) { paintKey (g, k, lit == 1); }), out.getChildFile ("key-p4-" + k.id + (lit ? "-down" : "-up") + ".png"));
                json << (i++ ? "," : "") << "{\"id\":\"" << k.id << "\",\"r\":" << rectJ (k.r) << ",\"pad\":" << num (pad) << "}";
            }
            json << "]}";
        }
        if (pn == 3)
        {
            // the meter's face (no needle, no note), the in-tune lamp off and on, and a string key for every note
            const auto T = tunerGeo();
            const Rectangle<float> win = T.win;
            const auto area = win.expanded (12.0f);
            savePNG (sprite (area, scale, [&] (Graphics& g) { paintTunerMeter (g, win, 0.0f, "", "", "", true); }), out.getChildFile ("tuner-face.png"));
            const Point<float> lc = T.lamp;
            const float ls = IP ? 130.0f : 116.0f;
            const auto la = Rectangle<float> (ls, ls).withCentre (lc);
            for (int on = 0; on < 2; ++on)
                savePNG (sprite (la, scale, [&] (Graphics& g) { g.addTransform (AffineTransform::scale (T.lampScale, T.lampScale, lc.x, lc.y)); paintLamp (g, lc, "amber", on ? 1.0f : 0.0f); }), out.getChildFile (String ("lamp-") + (on ? "on" : "off") + ".png"));
            const auto face = win.reduced (5.0f);
            json << ",\"tuner\":{\"area\":" << rectJ (area) << ",\"face\":" << rectJ (face) << ",\"lamp\":" << rectJ (la)
                 << ",\"pivot\":[" << num (face.getCentreX()) << "," << num (face.getBottom() + face.getHeight() * 0.55f) << "],\"R\":" << num (face.getHeight() * 1.18f)
                 << ",\"span\":0.62}";
            const char* notes[] = { "E1", "A1", "D2", "G2", "E2", "A2", "D3", "G3", "B3", "E4", "G4", "C4", "A4", "D4", "E5" };
            KeyDef sk = mk ("s", { 0.0f, 0.0f, T.kw, T.kh }, "", "", false, false);
            const float pad = keyPad (sk);
            for (auto n : notes)
                for (int lit = 0; lit < 2; ++lit)
                {
                    KeyDef k = mk ("s", { 0.0f, 0.0f, T.kw, T.kh }, n, "", false, false);
                    savePNG (sprite (k.r.expanded (pad), scale, [&] (Graphics& g) { paintKey (g, k, lit == 1); }),
                             out.getChildFile (String ("skey-") + n + (lit ? "-down" : "-up") + ".png"));
                }
            json << ",\"strings\":{\"y\":" << num (T.sy) << ",\"w\":" << num (T.kw) << ",\"h\":" << num (T.kh) << ",\"gap\":" << num (T.gap) << ",\"pad\":" << num (pad) << ",\"plateW\":836}";
        }
        json << "}";
    }
    json << "}}";
    // the fader cap on its own, centred on (0, 0)
    {
        const Rectangle<float> capArea (-30.0f, -34.0f, 66.0f, 80.0f);
        savePNG (sprite (capArea, scale, [&] (Graphics& g)
        {
            juce::Slider f; f.setSliderStyle (juce::Slider::LinearVertical); f.getProperties().set ("fader", true);
            lnf().drawLinearSlider (g, -30, 0, 60, 0, 0.0f, 0.0f, 0.0f, juce::Slider::LinearVertical, f);
        }), out.getChildFile ("fadercap.png"));
        json = json.dropLastCharacters (1) + ",\"capArea\":" + rectJ (capArea) + "}";
    }
    savePNG (renderIcon (180), out.getChildFile ("icon-180.png"));
    savePNG (renderIcon (512), out.getChildFile ("icon-512.png"));
    out.getChildFile ("layout.json").replaceWithText (json);
}
} // namespace Tape

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode = argc > 1 ? juce::String (argv[1]) : "mock";
    const juce::File out (argc > 2 ? juce::String (argv[2]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    out.createDirectory();
    if (mode == "assets") { Tape::writeAssets (out); Tape::IP = true; Tape::writeAssets (out.getChildFile ("ipad")); std::cout << "written" << std::endl; return 0; }
    if (mode == "ipad")   // the iPad's pages, as mock-ups
    {
        Tape::IP = true;
        const float sc = 3.0f;
        auto a = Tape::page1(); Deck::savePNG (Tape::renderPage (a, sc), out.getChildFile ("iPad-1-tape.png"));
        auto b = Tape::page2(); Deck::savePNG (Tape::renderPage (b, sc), out.getChildFile ("iPad-2-eqfx.png"));
        auto c = Tape::page3(); Deck::savePNG (Tape::renderPage (c, sc), out.getChildFile ("iPad-3-tuner.png"));
        auto d = Tape::page4 (-1); Deck::savePNG (Tape::renderPage (d, sc), out.getChildFile ("iPad-4-cassettes.png"));
        auto d2 = Tape::page4 (12); Deck::savePNG (Tape::renderPage (d2, sc), out.getChildFile ("iPad-4b-cassette-out.png"));
        auto e = Tape::page5(); Deck::savePNG (Tape::renderPage (e, sc), out.getChildFile ("iPad-5-sampler.png"));
        return 0;
    }
    const float scale = 3.0f;
    auto p1 = Tape::page1(); auto p2 = Tape::page2();
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p1, scale), scale), out.getChildFile ("Tape244-page1.png"));
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p2, scale), scale), out.getChildFile ("Tape244-page2.png"));
    {   // every cassette look, four across on the plate's green
        const float s = 3.0f, cw = 250.0f, chh = cw * 150.0f / 231.0f;
        const int n = Tape::cassetteCount(), cols = 4, rows = (n + cols - 1) / cols;
        juce::Image sheet (juce::Image::ARGB, (int) ((cw * cols + 30 * (cols + 1)) * s), (int) (((chh + 46) * rows + 20) * s), true);
        juce::Graphics g (sheet);
        g.fillAll (juce::Colour (0xff2c4a3a));
        g.addTransform (juce::AffineTransform::scale (s));
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        const char* snd[] = { "NORMAL SOUND", "CHROME SOUND", "METAL SOUND", "BARGAIN SOUND" };
        for (int t = 0; t < n; ++t)
        {
            Tape::cassetteType = t;
            const auto& st = Tape::cassetteStyle (t);
            const float x = 30.0f + (float) (t % cols) * (cw + 30.0f), y = 20.0f + (float) (t / cols) * (chh + 46.0f);
            Tape::paintCassette (g, { x, y, cw, chh }, "", false, 0.7f, 0.35f);
            g.setColour (juce::Colour (0xffe9e1c3));
            g.setFont (KintsugiFonts::serif (11.0f, true).withExtraKerningFactor (0.2f));
            g.drawText (st.name + dot + snd[st.sound], juce::Rectangle<float> (x, y + chh + 10.0f, cw, 14.0f), juce::Justification::centred);
        }
        Tape::cassetteType = 0;
        Deck::savePNG (sheet, out.getChildFile ("Tape244-cassettes.png"));
    }
    { auto p5 = Tape::page5(); Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p5, scale), scale), out.getChildFile ("Tape244-page5.png")); }
    { auto p4 = Tape::page4 (-1); Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p4, scale), scale), out.getChildFile ("Tape244-rack.png")); }
    { auto p4 = Tape::page4 (12); Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p4, scale), scale), out.getChildFile ("Tape244-rack-loop.png")); }
    { auto p4 = Tape::page4 (8);  Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p4, scale), scale), out.getChildFile ("Tape244-rack-vega.png")); }
    auto p3 = Tape::page3();
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p3, scale), scale), out.getChildFile ("Tape244-page3.png"));
    return 0;
}
