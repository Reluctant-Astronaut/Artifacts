// Tape-244: renders the iPhone app's two pages with the Artifacts suite's own drawing code (mock-ups).
//
// It builds on Deck RA-1's renderer (which compiles the suite editor in), so the plate, its print and wear, the screws,
// the brackets, the keys, the lamps, the drums, the knobs and the faders are the very same code as on the plug-ins and Deck.
//   Tape244Render <dir>   writes Tape244-page1.png (the tape) and Tape244-page2.png (one track, all of it)
#define main deckRenderMain
#include "../../Deck/render/DeckRender.cpp"
#undef main

namespace Tape
{
using namespace juce;
using namespace Deck;
using Deck::Layout;

static KintsugiLookAndFeel& lnf() { static KintsugiLookAndFeel lf; return lf; }

struct KnobDef { String name; Point<float> c; float size; float value; String kind; StringArray marks; };
struct FaderDef { Point<float> top; float height; float value; bool scale; String name; };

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
    g.setGradientFill (ColourGradient (Colour (0xffe9ddbc), b.getX(), b.getY(), Colour (0xffd5c69e), b.getRight(), b.getBottom(), false));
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

// the cassette in its window: a brass-framed window (as round Duality's words), a C60 with its reels and tape
static void paintCassette (Graphics& g, Rectangle<float> win, const String& title, float leftFill, float rightFill)
{
    Repair::plaque (g, win.expanded (7.0f), "", 41);
    g.setColour (Colour (0xff0d0e0d)); g.fillRoundedRectangle (win, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.7f), win.getX(), win.getY(), Colours::transparentBlack, win.getX(), win.getY() + 10.0f, false));
    g.fillRoundedRectangle (win, 3.0f);
    const auto sh = win.reduced (10.0f, 9.0f);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (sh.translated (0.8f, 1.6f), 5.0f);
    g.setGradientFill (ColourGradient (Colour (0xff45474a), sh.getX(), sh.getY(), Colour (0xff222325), sh.getRight(), sh.getBottom(), false));
    g.fillRoundedRectangle (sh, 5.0f);
    // the label, a red stripe and the song in pen
    const auto lab = Rectangle<float> (sh.getX() + 7.0f, sh.getY() + 5.0f, sh.getWidth() - 14.0f, sh.getHeight() * 0.62f);
    g.setColour (Colour (0xffece3c9)); g.fillRoundedRectangle (lab, 2.0f);
    g.setColour (Colour (0xffb5402f)); g.fillRect (lab.getX(), lab.getY() + 15.0f, lab.getWidth(), 3.0f);
    g.setColour (Colour (0xff22304a));
    g.setFont (Font (FontOptions ("DejaVu Sans", 9.5f, Font::italic)));
    g.drawText (title, Rectangle<float> (lab.getX() + 6.0f, lab.getY() + 1.0f, lab.getWidth() - 20.0f, 14.0f), Justification::centredLeft);
    g.setFont (KintsugiFonts::serif (10.0f, true));
    g.drawText ("A", Rectangle<float> (lab.getRight() - 16.0f, lab.getY() + 1.0f, 12.0f, 14.0f), Justification::centred);
    // the window onto the reels
    const auto rw = Rectangle<float> (lab.getX() + 20.0f, lab.getY() + 22.0f, lab.getWidth() - 40.0f, lab.getHeight() - 26.0f);
    g.setColour (Colour (0xff141412)); g.fillRoundedRectangle (rw, rw.getHeight() * 0.5f);
    for (int side = 0; side < 2; ++side)
    {
        const Point<float> c (side == 0 ? rw.getX() + rw.getHeight() * 0.62f : rw.getRight() - rw.getHeight() * 0.62f, rw.getCentreY());
        const float packed = rw.getHeight() * (0.32f + 0.33f * (side == 0 ? leftFill : rightFill));
        {
            Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (rw.toNearestInt());
            g.setColour (Colour (0xff3b2a1d)); g.fillEllipse (Rectangle<float> (packed * 2, packed * 2).withCentre (c));
        }
        const float hub = rw.getHeight() * 0.27f;
        g.setColour (Colour (0xfff1ece0)); g.fillEllipse (Rectangle<float> (hub * 2, hub * 2).withCentre (c));
        g.setColour (Colour (0xff141412)); g.fillEllipse (Rectangle<float> (hub, hub).withCentre (c));
        for (int t = 0; t < 6; ++t)
        {
            const float a = (float) t * MathConstants<float>::pi / 3.0f + (float) side * 0.4f;
            g.setColour (Colour (0xfff1ece0));
            g.drawLine (Line<float> (c.getPointOnCircumference (hub * 0.45f, a), c.getPointOnCircumference (hub * 0.75f, a)), 1.4f);
        }
    }
    for (auto x : { sh.getX() + 5.0f, sh.getRight() - 5.0f })
    {
        g.setColour (Colour (0xff8b8b86)); g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre ({ x, sh.getBottom() - 5.0f }));
    }
    // the glass
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.10f), win.getX(), win.getY(), Colours::white.withAlpha (0.0f), win.getX() + win.getWidth() * 0.5f, win.getBottom(), false));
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
    L.maker = { 600.0f, 22.0f, 180.0f, 30.0f };
    // four tracks
    const char* names[] = { "Gtr 1", "Gtr 2", "Vox", "" };
    const float gains[] = { 0.55f, 0.5f, 0.62f, 0.5f }, pans[] = { 0.3f, 0.7f, 0.5f, 0.5f }, fad[] = { 0.74f, 0.7f, 0.8f, 0.72f };
    for (int i = 0; i < 4; ++i)
    {
        const float x0 = 58.0f + (float) i * 104.0f, cx = x0 + 50.0f;
        L.brackets.push_back ({ String (i + 1), Rectangle<int> ((int) x0 + 4, 82, 92, 10) });
        P.knobs.push_back ({ "Gain", { x0 + 22.0f, 120.0f }, 42.0f, gains[i], "cream", {} });
        P.knobs.push_back ({ "Pan", { x0 + 78.0f, 120.0f }, 42.0f, pans[i], "cream", {} });
        L.keys.push_back (mk ("rec" + String (i), { x0 + 4.0f, 160.0f, 38.0f, 26.0f }, "REC", "", false, false));
        L.keys.push_back (mk ("eq" + String (i), { x0 + 48.0f, 160.0f, 50.0f, 26.0f }, "EQ / FX", "", false, true));
        if (i == 2) P.lit.insert ("rec2");
        P.tapes.push_back ({ { cx, 203.0f }, 64.0f, names[i], i == 0 ? -2.0f : i == 1 ? 1.5f : i == 2 ? -1.0f : 0.5f });
        P.faders.push_back ({ { cx, 218.0f }, 146.0f, fad[i], true, "" });
    }
    // the machine: cassette, counter, transport, and below them undo, pitch, plate, songs; the master on the right
    const float rx = 488.0f;
    P.extra = [=] (Graphics& g)
    {
        paintCassette (g, { rx, 88.0f, 172.0f, 96.0f }, "Sketch 07 - Tolia", 0.7f, 0.35f);
        paintCounter (g, { 678.0f, 100.0f, 66.0f, 30.0f }, "042");
    };
    P.words.push_back ({ { 711.0f, 88.0f }, "COUNTER" });
    L.keys.push_back (mk ("rtz", { 675.0f, 146.0f, 72.0f, 30.0f }, "RTZ", "", false, true));
    const char* ids[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* icons[] = { "rew", "ffw", "stop", "play", "rec" };
    const char* labs[] = { "REW", "FWD", "STOP", "PLAY", "REC" };
    const float tw = 259.0f, kw = (tw - 4 * 6.0f) / 5.0f;
    for (int k = 0; k < 5; ++k)
        L.keys.push_back (mk (ids[k], { rx + (float) k * (kw + 6.0f), 200.0f, kw, 62.0f }, labs[k], icons[k], true, false));
    P.lit.insert ("play");
    L.keys.push_back (mk ("undo", { rx, 290.0f, 54.0f, 34.0f }, "UNDO", "", false, false));
    P.knobs.push_back ({ "Pitch", { 581.0f, 302.0f }, 44.0f, 0.5f, "cream", {} });
    P.knobs.push_back ({ "Plate", { 641.0f, 302.0f }, 44.0f, 0.42f, "brass", {} });
    L.keys.push_back (mk ("songs", { 684.0f, 290.0f, 64.0f, 34.0f }, "SONGS", "", false, true));
    P.faders.push_back ({ { 776.0f, 92.0f }, 272.0f, 0.78f, false, "" });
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
    L.brackets.push_back ({ "Input", Rectangle<int> (58, 82, 196, 10) });
    L.brackets.push_back ({ "EQ", Rectangle<int> (274, 82, 230, 10) });
    L.brackets.push_back ({ "Out", Rectangle<int> (524, 82, 262, 10) });
    const float ks = 64.0f;
    P.knobs.push_back ({ "Gain",   { 104.0f, 140.0f }, ks, 0.62f, "cream", {} });
    P.knobs.push_back ({ "Drive",  { 208.0f, 140.0f }, ks, 0.35f, "brass", {} });
    P.knobs.push_back ({ "Comp",   { 156.0f, 262.0f }, ks, 0.3f,  "cream", {} });
    P.knobs.push_back ({ "High",   { 330.0f, 140.0f }, ks, 0.56f, "cream", { "-", "+" } });
    P.knobs.push_back ({ "Low",    { 448.0f, 140.0f }, ks, 0.45f, "cream", { "-", "+" } });
    P.knobs.push_back ({ "Mid",    { 330.0f, 262.0f }, ks, 0.6f,  "cream", { "-", "+" } });
    P.knobs.push_back ({ "Freq",   { 448.0f, 262.0f }, ks, 0.5f,  "cream", { ".2", "6k" } });
    P.knobs.push_back ({ "Reverb", { 590.0f, 140.0f }, ks, 0.3f,  "brass", {} });
    P.knobs.push_back ({ "Pan",    { 590.0f, 262.0f }, ks, 0.5f,  "cream", { "L", "R" } });
    P.faders.push_back ({ { 730.0f, 100.0f }, 258.0f, 0.78f, true, "" });
    // a small transport, to listen while mixing
    L.keys.push_back (mk ("rew", { 58.0f, 316.0f, 46.0f, 36.0f }, "", "rew", false, false));
    L.keys.push_back (mk ("stop", { 110.0f, 316.0f, 46.0f, 36.0f }, "", "stop", false, false));
    L.keys.push_back (mk ("play", { 162.0f, 316.0f, 46.0f, 36.0f }, "", "play", false, false));
    P.lit.insert ("play");
    P.extra = [] (Graphics& g) { paintCounter (g, { 218.0f, 321.0f, 54.0f, 26.0f }, "042"); };
    return P;
}

// the plate with this page's print: like Deck's background, with Tape-244's title and the knobs' scales
static Image renderPage (Page& P, float scale)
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
    Image img = roundedEdge (L, plate, scale);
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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    out.createDirectory();
    const float scale = 3.0f;
    auto p1 = Tape::page1(); auto p2 = Tape::page2();
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p1, scale), scale), out.getChildFile ("Tape244-page1.png"));
    Deck::savePNG (Deck::phoneFrame (Tape::renderPage (p2, scale), scale), out.getChildFile ("Tape244-page2.png"));
    return 0;
}
