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
    c.sh = win.reduced (7.0f, 6.0f);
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
};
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
    return styles[(size_t) jlimit (0, (int) styles.size() - 1, t)];
}
static int cassetteType = 0;   // (the type being drawn)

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
    const Rectangle<float> win (0.0f, 0.0f, winOnPlate.getWidth() / k, cassetteRefH);
    const auto geo = cassetteGeomRef (win);
    if (parts & 1) {
    Repair::plaque (g, win.expanded (7.0f), "", 41);
    g.setColour (Colour (0xff0b0b0a)); g.fillRoundedRectangle (win, 3.0f);
    const auto sh = win.reduced (7.0f, 6.0f);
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
    g.setGradientFill (ColourGradient (st.labA, lab.getX(), lab.getY(), st.labB, lab.getRight(), lab.getBottom(), false));
    g.fillRoundedRectangle (lab, 2.0f);
    if (st.brushed)   // brushed steel
        for (int i = 0; i < 140; ++i)
        {
            g.setColour ((r.nextBool() ? Colours::white : Colours::black).withAlpha (0.05f + 0.06f * r.nextFloat()));
            const float y = lab.getY() + r.nextFloat() * lab.getHeight(), x = lab.getX() + r.nextFloat() * lab.getWidth() * 0.6f;
            g.fillRect (x, y, 10.0f + r.nextFloat() * lab.getWidth() * 0.4f, 0.35f);
        }
    for (int i = 0; i < (int) (30 * st.spots); ++i)   // age spots
    {
        g.setColour (Colour (0xff8a6a3a).withAlpha (0.05f + 0.07f * r.nextFloat()));
        g.fillEllipse (Rectangle<float> (1.0f + r.nextFloat() * 3.0f, 1.0f + r.nextFloat() * 2.0f)
                           .withCentre ({ lab.getX() + r.nextFloat() * lab.getWidth(), lab.getY() + r.nextFloat() * lab.getHeight() }));
    }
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
    const float ly = lab.getY() + 33.0f;
    {   // bold bands across the label's lower half
        Graphics::ScopedSaveState bs (g);
        Path lp; lp.addRoundedRectangle (lab, 2.0f); g.reduceClipRegion (lp);
        float by = ly + 1.0f;
        for (auto& [c, h] : st.bands) { g.setColour (c); g.fillRect (lab.getX(), by, lab.getWidth(), h); by += h; }
    }
    g.setColour (st.rule.withAlpha (0.6f)); g.fillRect (lab.getX() + 5.0f, ly, lab.getWidth() - 10.0f, 0.6f);
    // the window through the label onto the reels
    const auto rw = Rectangle<float> (lab.getX() + lab.getWidth() * 0.18f, ly + 4.0f, lab.getWidth() * 0.64f, lab.getBottom() - ly - 7.0f);
    if (st.surround.getAlpha() > 0)   // a coloured surround, as a pill round the window
    {
        const auto sr = rw.expanded (4.5f, 2.6f);
        g.setColour (st.surround); g.fillRoundedRectangle (sr, sr.getHeight() * 0.5f);
        g.setColour (Colours::black.withAlpha (0.2f)); g.drawRoundedRectangle (sr, sr.getHeight() * 0.5f, 0.6f);
    }
    g.setColour (Colour (0xff1a1612)); g.fillRoundedRectangle (rw.expanded (1.4f), 3.0f);
    g.setGradientFill (ColourGradient (Colour (0xff2e2721), rw.getX(), rw.getY(), Colour (0xff120f0c), rw.getX(), rw.getBottom(), false));
    g.fillRoundedRectangle (rw, 2.5f);
    }
    if (! (parts & 2)) return;
    const auto rw = geo.rw; const float ly = geo.ly; const auto lab = geo.lab;
    for (int side = 0; side < 2; ++side)
    {
        const Point<float> c (side == 0 ? rw.getX() + rw.getWidth() * 0.22f : rw.getRight() - rw.getWidth() * 0.22f, rw.getCentreY());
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
    g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (rw.withHeight (rw.getHeight() * 0.35f));
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.12f), win.getX(), win.getY(), Colours::white.withAlpha (0.0f), win.getX() + win.getWidth() * 0.45f, win.getBottom(), false));
    g.fillRoundedRectangle (win, 3.0f);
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
};

static KeyDef mk (const String& id, Rectangle<float> r, const String& label, const String& icon, bool big, bool cream)
{
    KeyDef k; k.id = id; k.r = r; k.label = label; k.icon = icon; k.big = big; k.cream = cream; return k;
}

static Page page1()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = 393;
    L.plate = { 8.0f, 8.0f, 836.0f, 377.0f }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f;
    L.maker = {};   // (the maker's name is on the cassette now)
    // four tracks
    const char* names[] = { "Gtr 1", "Gtr 2", "Vox", "" };
    const float gains[] = { 0.55f, 0.5f, 0.62f, 0.5f }, pans[] = { 0.3f, 0.7f, 0.5f, 0.5f }, fad[] = { 0.74f, 0.7f, 0.8f, 0.72f };
    for (int i = 0; i < 4; ++i)
    {
        const float x0 = 58.0f + (float) i * 104.0f, cx = x0 + 50.0f;
        L.brackets.push_back ({ String (i + 1), Rectangle<int> ((int) x0 + 4, 82, 92, 10) });
        P.knobs.push_back ({ "Gain", { cx, 122.0f }, 50.0f, gains[i], "cream", {}, "gain" + String (i) });
        L.keys.push_back (mk ("eq" + String (i), { x0 + 14.0f, 166.0f, 72.0f, 26.0f }, "EQ / FX", "", false, true)); L.keys.back().aged = true;
        P.tapes.push_back ({ { cx, 208.0f }, 70.0f, names[i], i == 0 ? -2.0f : i == 1 ? 1.5f : i == 2 ? -1.0f : 0.5f });
        L.keys.push_back (mk ("rec" + String (i), { x0 + 4.0f, 240.0f, 40.0f, 50.0f }, "REC", "", false, false));
        L.keys.push_back (mk ("mute" + String (i), { x0 + 4.0f, 298.0f, 40.0f, 34.0f }, "MUTE", "", false, true));
        if (i == 2) P.lit.insert ("rec2");
        P.faders.push_back ({ { x0 + 70.0f, 222.0f }, 142.0f, fad[i], false, "", "fader" + String (i) });
    }
    // the machine: cassette, counter, transport, and below them undo, pitch, plate, songs; the master on the right
    const float rx = 488.0f;
    P.cassette = { rx + 9.5f, 36.0f, 231.0f, 150.0f };   // (a true C-60 shape, up past the groove)
    P.counter = { 679.0f, 276.0f, 56.0f, 26.0f };
    P.extra = [=] (Graphics& g)
    {
        paintCassette (g, { rx + 9.5f, 36.0f, 231.0f, 150.0f }, "Sketch 07 - Tolia", false, 0.7f, 0.35f);
        paintCounter (g, { 679.0f, 276.0f, 56.0f, 26.0f }, "042");
    };
    L.keys.push_back (mk ("rtz", { 676.0f, 314.0f, 62.0f, 30.0f }, "RTZ", "", false, true));
    const char* ids[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* icons[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* labs[] = { "REW", "FWD", "STOP", "PLAY", "REC" };
    const float tw = 250.0f, kw = (tw - 4 * 6.0f) / 5.0f;
    for (int k = 0; k < 5; ++k)
        L.keys.push_back (mk (ids[k], { rx + (float) k * (kw + 6.0f), 206.0f, kw, 56.0f }, labs[k], icons[k], true, false));
    P.lit.insert ("play");
    L.keys.push_back (mk ("undo", { rx, 274.0f, 62.0f, 30.0f }, "UNDO", "", false, false));
    P.knobs.push_back ({ "Pitch", { 585.0f, 300.0f }, 42.0f, 0.5f, "cream", {}, "pitch" });
    P.knobs.push_back ({ "Plate", { 637.0f, 300.0f }, 42.0f, 0.42f, "brass", {}, "plate" });
    L.keys.push_back (mk ("songs", { rx, 314.0f, 62.0f, 30.0f }, "SONGS", "", false, true));
    L.keys.push_back (mk ("tuner", { 368.0f, 20.0f, 86.0f, 30.0f }, "TUNER", "", false, true));
    P.faders.push_back ({ { 776.0f, 92.0f }, 272.0f, 0.78f, false, "", "master" });
    P.words.push_back ({ { 776.0f, 80.0f }, "MASTER" });
    return P;
}

static Page page2()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = 393;
    L.plate = { 8.0f, 8.0f, 836.0f, 377.0f }; L.fullScreen = true;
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
    L.brackets.push_back ({ "EQ", Rectangle<int> (52, 82, 224, 10) });
    L.brackets.push_back ({ "FX", Rectangle<int> (292, 82, 264, 10) });
    L.brackets.push_back ({ "Output", Rectangle<int> (576, 82, 210, 10) });
    const float ks = 60.0f;
    P.knobs.push_back ({ "Low",    { 108.0f, 134.0f }, ks, 0.45f, "cream", { "-", "+" }, "low" });
    P.knobs.push_back ({ "High",   { 220.0f, 134.0f }, ks, 0.56f, "cream", { "-", "+" }, "high" });
    P.knobs.push_back ({ "Mid",    { 108.0f, 232.0f }, ks, 0.6f,  "cream", { "-", "+" }, "mid" });
    P.knobs.push_back ({ "Freq",   { 220.0f, 232.0f }, ks, 0.5f,  "cream", { ".2", "6k" }, "freq" });
    P.knobs.push_back ({ "Drive",  { 334.0f, 134.0f }, ks, 0.35f, "brass", {}, "drive" });
    P.knobs.push_back ({ "Comp",   { 424.0f, 134.0f }, ks, 0.3f,  "brass", {}, "comp" });
    P.knobs.push_back ({ "Reverb", { 514.0f, 134.0f }, ks, 0.3f,  "brass", {}, "reverb" });
    P.knobs.push_back ({ "Echo",   { 379.0f, 232.0f }, ks, 0.3f,  "brass", {}, "echo" });
    P.knobs.push_back ({ "Time",   { 469.0f, 232.0f }, ks, 0.4f,  "cream", {}, "time" });
    P.knobs.push_back ({ "Pan",    { 636.0f, 134.0f }, ks, 0.5f,  "cream", { "L", "R" }, "pan" });
    P.rings.push_back ({ 60.0f, 190.0f, 208.0f, 98.0f });    // Mid and its Freq work together
    P.rings.push_back ({ 331.0f, 190.0f, 186.0f, 98.0f });   // Echo and its Time
    P.faders.push_back ({ { 738.0f, 100.0f }, 258.0f, 0.78f, true, "", "fader" });
    // the full transport, centred along the bottom, larger; the counter under Pan with RTZ below it
    {
        const char* ids[] = { "rew", "ffw", "stop", "play", "rec" };
        const float kw = 66.0f, gap = 8.0f, total = 5 * kw + 4 * gap;
        const float x = (836.0f - total) * 0.5f;
        for (int k = 0; k < 5; ++k)
            L.keys.push_back (mk (ids[k], { x + (float) k * (kw + gap), 302.0f, kw, 50.0f }, "", ids[k], false, false));
        P.counter = { 605.0f, 204.0f, 62.0f, 28.0f };
        P.words.push_back ({ { 636.0f, 193.0f }, "COUNTER" });
        L.keys.push_back (mk ("rtz", { 602.0f, 244.0f, 68.0f, 28.0f }, "RTZ", "", false, true));
        P.extra = [] (Graphics& g) { paintCounter (g, { 605.0f, 204.0f, 62.0f, 28.0f }, "042"); };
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
static Page page3()
{
    Page P;
    auto& L = P.L;
    L.name = "landscape"; L.screenW = 852; L.screenH = 393;
    L.plate = { 8.0f, 8.0f, 836.0f, 377.0f }; L.fullScreen = true;
    L.title = { 66.0f, 16.0f }; L.titleSize = 27.0f;
    L.grooveY = 66.0f;
    L.maker = {};
    L.keys.push_back (mk ("back", { 724.0f, 18.0f, 74.0f, 32.0f }, "< TAPE", "", false, true));
    const char* inst[] = { "GUITAR", "BASS", "UKULELE", "VIOLIN" };
    for (int k = 0; k < 4; ++k)
        L.keys.push_back (mk ("i" + String (k), { 237.0f + (float) k * 92.0f, 18.0f, 86.0f, 32.0f }, inst[k], "", false, true));
    P.lit.insert ("i0");
    // the meter, centred; the in-tune lamp and the reference pitch to its left
    const Rectangle<float> win (258.0f, 88.0f, 320.0f, 186.0f);
    P.extra = [win] (Graphics& g)
    {
        paintTunerMeter (g, win, 3.0f, "A", "2", "110.2 HZ");
        { Graphics::ScopedSaveState ls (g); g.addTransform (AffineTransform::scale (2.4f, 2.4f, 148.0f, 118.0f)); paintLamp (g, { 148.0f, 118.0f }, "amber", 1.0f); }
    };
    P.words.push_back ({ { 148.0f, 162.0f }, "IN TUNE" });
    P.knobs.push_back ({ "Concert A", { 148.0f, 222.0f }, 50.0f, 0.5f, "cream", {}, "ref" });
    // the strings: tap one to hear it; the one being tuned lights by itself
    const char* strings[] = { "E2", "A2", "D3", "G3", "B3", "E4" };
    const float kw = 62.0f, gap = 10.0f, total = 6 * kw + 5 * gap, x = (836.0f - total) * 0.5f;
    for (int k = 0; k < 6; ++k)
        L.keys.push_back (mk ("s" + String (k), { x + (float) k * (kw + gap), 304.0f, kw, 44.0f }, strings[k], "", false, false));
    P.lit.insert ("s1");
    P.words.push_back ({ { 418.0f, 292.0f }, "STRINGS" });
    // the needle's damping and the sound: a small lever-like choice on the right
    P.knobs.push_back ({ "Volume", { 690.0f, 222.0f }, 50.0f, 0.4f, "brass", {}, "tone" });
    P.words.push_back ({ { 690.0f, 146.0f }, "REFERENCE TONE" });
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
    g.fillRoundedRectangle (Rectangle<float> (37.0f, 126.0f).withCentre ({ 29.5f, L.screenH * 0.5f }), 18.5f);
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
static void writeAssets (const File& out)
{
    const float scale = 3.0f;
    out.createDirectory();
    String json = "{\"thumb\":" + String (::Layout::faderThumb) + ",\"pages\":{";
    std::set<String> knobStrips;
    int pn = 0;
    for (auto P : { page1(), page2(), page3() })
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
            for (int side = 0; side < 2; ++side)
                savePNG (sprite (area, scale, [&] (Graphics& g) { paintCassette (g, win, "", side == 1, 0, 0, 1); }), out.getChildFile (String ("cassette-") + (side ? "B" : "A") + ".png"));
            const auto geo = cassetteGeom (win);
            const auto ha = Rectangle<float> (geo.hub * 2.0f + 4.0f, geo.hub * 2.0f + 4.0f).withCentre ({ 0.0f, 0.0f });
            savePNG (sprite (ha, scale, [&] (Graphics& g) { paintHub (g, { 0.0f, 0.0f }, geo.hub, 0.0f); }), out.getChildFile ("hub.png"));
            json << ",\"cassette\":{\"win\":" << rectJ (win) << ",\"area\":" << rectJ (area) << ",\"rw\":" << rectJ (geo.rw) << ",\"lab\":" << rectJ (geo.lab)
                 << ",\"ly\":" << num (geo.ly) << ",\"hub\":" << num (geo.hub) << ",\"hubArea\":" << rectJ (ha)
                 << ",\"hubs\":[[" << num (geo.hubs[0].x) << "," << num (geo.hubs[0].y) << "],[" << num (geo.hubs[1].x) << "," << num (geo.hubs[1].y) << "]]}";
        }
        if (pn == 3)
        {
            // the meter's face (no needle, no note), the in-tune lamp off and on, and a string key for every note
            const Rectangle<float> win (258.0f, 88.0f, 320.0f, 186.0f);
            const auto area = win.expanded (12.0f);
            savePNG (sprite (area, scale, [&] (Graphics& g) { paintTunerMeter (g, win, 0.0f, "", "", "", true); }), out.getChildFile ("tuner-face.png"));
            const Point<float> lc (148.0f, 118.0f);
            const auto la = Rectangle<float> (116.0f, 116.0f).withCentre (lc);
            for (int on = 0; on < 2; ++on)
                savePNG (sprite (la, scale, [&] (Graphics& g) { g.addTransform (AffineTransform::scale (2.4f, 2.4f, lc.x, lc.y)); paintLamp (g, lc, "amber", on ? 1.0f : 0.0f); }), out.getChildFile (String ("lamp-") + (on ? "on" : "off") + ".png"));
            const auto face = win.reduced (5.0f);
            json << ",\"tuner\":{\"area\":" << rectJ (area) << ",\"face\":" << rectJ (face) << ",\"lamp\":" << rectJ (la)
                 << ",\"pivot\":[" << num (face.getCentreX()) << "," << num (face.getBottom() + face.getHeight() * 0.55f) << "],\"R\":" << num (face.getHeight() * 1.18f)
                 << ",\"span\":0.62}";
            const char* notes[] = { "E1", "A1", "D2", "G2", "E2", "A2", "D3", "G3", "B3", "E4", "G4", "C4", "A4", "D4", "E5" };
            KeyDef sk = mk ("s", { 0.0f, 0.0f, 62.0f, 44.0f }, "", "", false, false);
            const float pad = keyPad (sk);
            for (auto n : notes)
                for (int lit = 0; lit < 2; ++lit)
                {
                    KeyDef k = mk ("s", { 0.0f, 0.0f, 62.0f, 44.0f }, n, "", false, false);
                    savePNG (sprite (k.r.expanded (pad), scale, [&] (Graphics& g) { paintKey (g, k, lit == 1); }),
                             out.getChildFile (String ("skey-") + n + (lit ? "-down" : "-up") + ".png"));
                }
            json << ",\"strings\":{\"y\":304,\"w\":62,\"h\":44,\"gap\":10,\"pad\":" << num (pad) << ",\"plateW\":836}";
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
    if (mode == "assets") { Tape::writeAssets (out); std::cout << "written" << std::endl; return 0; }
    const float scale = 3.0f;
    auto p1 = Tape::page1(); auto p2 = Tape::page2();
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p1, scale), scale), out.getChildFile ("Tape244-page1.png"));
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p2, scale), scale), out.getChildFile ("Tape244-page2.png"));
    {   // the four cassette types, side by side on the plate's green
        const float s = 3.0f, cw = 330.0f, chh = 330.0f * 150.0f / 231.0f;
        juce::Image sheet (juce::Image::ARGB, (int) ((cw * 2 + 90) * s), (int) ((chh * 2 + 110) * s), true);
        juce::Graphics g (sheet);
        g.fillAll (juce::Colour (0xff2c4a3a));
        g.addTransform (juce::AffineTransform::scale (s));
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  ")), names[] = { "TYPE I" + dot + "NORMAL", "TYPE II" + dot + "CHROME", "TYPE IV" + dot + "METAL", "BARGAIN BIN" + dot + "C-90" };
        for (int t = 0; t < 4; ++t)
        {
            Tape::cassetteType = t;
            const float x = 30.0f + (float) (t % 2) * (cw + 30.0f), y = 26.0f + (float) (t / 2) * (chh + 50.0f);
            Tape::paintCassette (g, { x, y, cw, cw * 150.0f / 231.0f }, "", false, 0.7f, 0.35f);
            g.setColour (juce::Colour (0xffe9e1c3));
            g.setFont (KintsugiFonts::serif (13.0f, true).withExtraKerningFactor (0.2f));
            g.drawText (names[t], juce::Rectangle<float> (x, y + cw * 150.0f / 231.0f + 12.0f, cw, 16.0f), juce::Justification::centred);
        }
        Tape::cassetteType = 0;
        Deck::savePNG (sheet, out.getChildFile ("Tape244-cassettes.png"));
    }
    auto p3 = Tape::page3();
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p3, scale), scale), out.getChildFile ("Tape244-page3.png"));
    return 0;
}
