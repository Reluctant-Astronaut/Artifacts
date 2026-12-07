#include "PluginEditor.h"
namespace DualityUserPresets { std::vector<float> defaultFor (int effect); }   // (below: Duality's own presets and defaults)
#include "../Plugins/Duality/DualityShared.h"
#include "KintsugiGlyphs.h"
#include "BinaryData.h"

namespace
{
    // Smooth value noise for the wood grain
    float hashNoise (int x, int y, int seed)
    {
        unsigned int h = (unsigned int) (x * 374761393 + y * 668265263 + seed * 2147483647);
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float) ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
    }

    float valueNoise (float x, float y, int seed)
    {
        const int xi = (int) std::floor (x), yi = (int) std::floor (y);
        const float xf = x - (float) xi, yf = y - (float) yi;
        const float u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
        const float a = hashNoise (xi, yi, seed), b = hashNoise (xi + 1, yi, seed);
        const float c = hashNoise (xi, yi + 1, seed), d = hashNoise (xi + 1, yi + 1, seed);
        return juce::jmap (v, juce::jmap (u, a, b), juce::jmap (u, c, d));
    }

    float fbm (float x, float y, int seed)
    {
        return 0.55f * valueNoise (x, y, seed) + 0.3f * valueNoise (x * 2.1f, y * 2.1f, seed + 7)
             + 0.15f * valueNoise (x * 4.3f, y * 4.3f, seed + 13);
    }

}

namespace Palette
{
    const juce::Colour plate   { 0xff324739 };   // deep, dark Space Echo green
    const juce::Colour cream   { 0xffeae1c4 };
    const juce::Colour ink     { 0xff171614 };
    const juce::Colour metal   { 0xffb9bbb5 };
    const juce::Colour gold    { 0xffc99a3e };
}

namespace Layout
{
    inline int W = 1182; inline int H = 478;   // equal margins left and right
    constexpr int faderThumb = 22;   // half the fader cap height; JUCE keeps this much travel clear at each end
    inline int outColW = 118;
    constexpr int sideW = 46, railH = 46;   // walnut housing, even frame width all round
    constexpr int topH = 122;          // pressed groove sits here
    inline int colW = 84;
    constexpr int rowH = 122;
    constexpr int knobSize = 76;
    constexpr int bracketY = 150;
    constexpr int row1Y = 170;
    constexpr int marginX = 56;   // extra room on the left, clear of the brass corner
    inline int sectionGap = 26;
}

//==============================================================================
juce::Font KintsugiFonts::serif (float height, bool bold)
{
    static auto reg  = juce::Typeface::createSystemTypefaceFor (BinaryData::OldStandardRegular_ttf, BinaryData::OldStandardRegular_ttfSize);
    static auto bld  = juce::Typeface::createSystemTypefaceFor (BinaryData::OldStandardBold_ttf, BinaryData::OldStandardBold_ttfSize);
    // only the small writing grows (names, values, scales): titles and the maker's name keep their size
    return juce::Font (juce::FontOptions (bold ? bld : reg).withHeight (height < 16.0f ? height * boost : height));
}

//==============================================================================
KintsugiLookAndFeel::KintsugiLookAndFeel()
{
    setColour (juce::Label::textColourId, Palette::cream);
}

juce::Label* KintsugiLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

void KintsugiLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                           float startAngle, float endAngle, juce::Slider& s)
{
    using namespace juce;
    if (s.getProperties()["pointer"])
    {
        drawPointerKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (s.getProperties()["nostalgia"])
    {
        drawNostalgiaKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (s.getProperties()["kintsugi"])
    {
        drawKintsugiKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (s.getProperties()["love"])
    {
        drawLoveKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (s.getProperties()["stillness"])
    {
        drawStillnessKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (s.getProperties()["brass"])
    {
        drawBrassKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    if (useCreamKnobs)
    {
        drawCreamKnob (g, x, y, w, h, startAngle + pos * (endAngle - startAngle), s);
        return;
    }
    // ---- silver spun-aluminium knob (kept as an alternative look) ----
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.80f;       // skirt radius
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lightAngle = -MathConstants<float>::pi * 0.25f;   // light from the upper left
    auto circle = [c] (float r, Point<float> off = {}) { return Rectangle<float> (r * 2, r * 2).withCentre (c + off); };
    auto polar  = [c] (float r, float a) { return c.getPointOnCircumference (r, a); };
    Random rng (s.getName().hashCode());               // each knob has its own wear, always the same

    // Spun aluminium: the reflection forms a "bow tie" that stays put while the knob turns
    auto spunMetal = [&] (float r, Colour darkC, Colour lightC)
    {
        constexpr int seg = 72;
        for (int i = 0; i < seg; ++i)
        {
            const float a0 = (float) i * MathConstants<float>::twoPi / seg;
            const float a1 = a0 + MathConstants<float>::twoPi / seg * 1.8f;   // overlap hides seams
            const float b = std::pow (0.5f + 0.5f * std::cos (2.0f * (a0 - lightAngle)), 1.6f);
            Path wedge;
            wedge.addPieSegment (circle (r), a0, a1, 0.0f);
            g.setColour (darkC.interpolatedWith (lightC, b));
            g.fillPath (wedge);
        }
        for (int k = 2; k <= 18; ++k)   // fine lathe rings
        {
            g.setColour ((k % 2 ? Colours::white : Colours::black).withAlpha (0.035f));
            g.drawEllipse (circle (r * (float) k / 18.0f), 0.6f);
        }
    };

    if (! s.isEnabled())
        g.beginTransparencyLayer (0.45f);

    // Soft drop shadow
    for (int i = 0; i < 7; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.065f));
        g.fillEllipse (circle (R + (float) i * 0.9f, { 1.8f, 3.0f }));
    }

    // Silver skirt: spun metal, tarnished towards the rim
    spunMetal (R, Colour (0xff6e6f6a), Colour (0xffe9e8e2));
    g.setGradientFill (ColourGradient (Colours::transparentBlack, c.x, c.y, Colour (0x553a3420), c.x + R, c.y, true));
    g.fillEllipse (circle (R));
    for (int i = 0; i < 120; ++i)   // fine knurl on the skirt edge
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / 120.0f;
        g.setColour (Colours::black.withAlpha (0.10f));
        g.drawLine ({ polar (R * 0.93f, a), polar (R * 0.995f, a) }, 0.6f);
    }
    g.setColour (Colour (0xff2b2a26).withAlpha (0.75f));
    g.drawEllipse (circle (R), 1.0f);

    // Engraved indicator on the skirt (dark groove with a light lower edge)
    g.setColour (Colours::white.withAlpha (0.35f));
    g.drawLine ({ polar (R * 0.78f, angle).translated (0.6f, 0.7f), polar (R * 0.97f, angle).translated (0.6f, 0.7f) }, 1.0f);
    g.setColour (Colour (0xff1a1815));
    g.drawLine ({ polar (R * 0.78f, angle), polar (R * 0.97f, angle) }, 2.0f);

    // Black knurled body: slightly glossy bakelite, teeth worn lighter where fingers grip
    const float Rb = R * 0.74f;
    g.setGradientFill (ColourGradient (Colour (0xff2e2a26), c.x - Rb, c.y - Rb, Colour (0xff0a0908), c.x + Rb, c.y + Rb, false));
    g.fillEllipse (circle (Rb));
    constexpr int teeth = 44;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / (float) teeth;
        const float lit = std::pow (0.5f + 0.5f * std::cos (a - lightAngle), 2.0f);
        const float wornTooth = 0.85f + 0.3f * rng.nextFloat();
        g.setColour (Colour (0xff57514a).withAlpha (jlimit (0.0f, 1.0f, (0.18f + 0.65f * lit) * wornTooth)));
        g.drawLine ({ polar (Rb * 0.84f, a), polar (Rb * 0.995f, a) }, 1.3f);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawLine ({ polar (Rb * 0.84f, a + 0.07f), polar (Rb * 0.995f, a + 0.07f) }, 0.9f);
    }
    {   // gloss on the upper-left shoulder
        Path arc;
        arc.addCentredArc (c.x, c.y, Rb * 0.80f, Rb * 0.80f, 0.0f, lightAngle - 0.9f, lightAngle + 0.9f, true);
        g.setColour (Colours::white.withAlpha (0.13f));
        g.strokePath (arc, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (Colours::black);
    g.drawEllipse (circle (Rb), 1.0f);

    // Aluminium cap
    const float Rc = R * 0.47f;
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (circle (Rc + 1.4f, { 0.0f, 0.9f }));
    spunMetal (Rc, Colour (0xff75766f), Colour (0xfff3f2ec));
    // age: grime settling at the rim, a faint warm patina, a few scratches
    g.setGradientFill (ColourGradient (Colours::transparentBlack, c.x, c.y, Colour (0x66352f22), c.x + Rc, c.y, true));
    g.fillEllipse (circle (Rc));
    g.setColour (Colour (0xffc9b48a).withAlpha (0.08f));
    g.fillEllipse (circle (Rc));
    for (int i = 0; i < 5; ++i)
    {
        const float a = angle + rng.nextFloat() * MathConstants<float>::twoPi;
        const float r0 = rng.nextFloat() * Rc * 0.8f;
        const auto p0 = polar (r0, a);
        const auto p1 = p0.getPointOnCircumference (2.0f + rng.nextFloat() * Rc * 0.5f, rng.nextFloat() * MathConstants<float>::twoPi);
        g.setColour ((i % 2 ? Colours::white : Colours::black).withAlpha (0.18f + 0.15f * rng.nextFloat()));
        g.drawLine ({ p0, p1 }, 0.5f);
    }
    g.setColour (Colour (0xff3a3934));
    g.drawEllipse (circle (Rc), 0.9f);

    // Engraved pointer line on the cap
    g.setColour (Colours::white.withAlpha (0.4f));
    g.drawLine ({ polar (Rc * 0.20f, angle).translated (0.6f, 0.7f), polar (Rc * 0.90f, angle).translated (0.6f, 0.7f) }, 1.0f);
    Path p;
    p.startNewSubPath (polar (Rc * 0.20f, angle));
    p.lineTo (polar (Rc * 0.90f, angle));
    g.setColour (Colour (0xff1c1a17));
    g.strokePath (p, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded));

    if (! s.isEnabled())
        g.endTransparencyLayer();
}

void KintsugiLookAndFeel::drawPointerKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    // Fairchild-style pointer knob in glossy oxblood, seen from above: a flange that runs out into a
    // pointer with a white triangle inlay, a fluted hub with rings on top, and a long grip block behind
    using namespace juce;
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.88f;
    const bool brassP = (bool) s.getProperties()["brassPointer"];
    const bool creamP = (bool) s.getProperties()["creamPointer"];   // the cream of the suite's dials (Deck RA-1's pan)
    const Colour bodyDark  = brassP ? Colour (0xff4a3714) : creamP ? Colour (0xffa8966c) : Colour (0xff2a0705);
    const Colour bodyLight = brassP ? Colour (0xffe9cf86) : creamP ? Colour (0xfff8f2de) : Colour (0xff9b3328);
    const auto rot = AffineTransform::rotation (angle, c.x, c.y);   // knob space points straight up
    auto litFill = [&] (Rectangle<float> r, float lift)            // lit from the upper left whatever the rotation
    {
        g.setGradientFill (ColourGradient (bodyLight.brighter (lift), r.getX(), r.getY(), bodyDark, r.getRight(), r.getBottom(), false));
    };

    if (! s.isEnabled()) g.beginTransparencyLayer (0.45f);

    // ---- outlines in knob space ----
    const float Rf = R * 0.62f;                       // flange radius
    Path flange;
    flange.addCentredArc (c.x, c.y, Rf, Rf, 0.0f, 0.42f, MathConstants<float>::twoPi - 0.42f, true);
    flange.lineTo (c.x, c.y - R);                     // pointer tip
    flange.closeSubPath();

    const float tailHalf = R * 0.30f, tailEnd = c.y + R * 0.98f;
    Path tail;
    tail.addRoundedRectangle (c.x - tailHalf, c.y, tailHalf * 2.0f, tailEnd - c.y, 3.0f);

    const float Rh = R * 0.46f;                        // fluted hub
    Path hub;
    constexpr int flutes = 9;
    for (int i = 0; i <= flutes * 8; ++i)
    {
        const float a = (float) i / (flutes * 8) * MathConstants<float>::twoPi;
        const float r = Rh * (1.0f - 0.07f * std::pow (std::abs (std::sin (a * flutes * 0.5f)), 3.0f));
        const auto p = c.getPointOnCircumference (r, a);
        i == 0 ? hub.startNewSubPath (p) : hub.lineTo (p);
    }
    hub.closeSubPath();

    // ---- shadow ----
    Path all (flange);
    all.addPath (tail);
    for (int i = 1; i <= 6; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.07f));
        g.fillPath (all, rot.translated (1.0f + i * 0.6f, 1.8f + i * 0.8f));
    }

    // ---- flange + pointer (lowest level) ----
    litFill (Rectangle<float> (R * 2, R * 2).withCentre (c), 0.0f);
    g.fillPath (flange, rot);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.strokePath (flange, PathStrokeType (0.8f), rot);

    // white triangle inlay on the pointer
    Path tri;
    tri.startNewSubPath (c.x, c.y - R * 0.88f);
    tri.lineTo (c.x + R * 0.15f, c.y - R * 0.54f);
    tri.lineTo (c.x - R * 0.15f, c.y - R * 0.54f);
    tri.closeSubPath();
    g.setColour (brassP || creamP ? Colour (0xff1a1409) : Palette::cream);
    g.strokePath (tri, PathStrokeType (1.5f, PathStrokeType::mitered), rot);

    // ---- grip block behind (tallest part) ----
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillPath (tail, rot.translated (1.0f, 1.8f));
    litFill (Rectangle<float> (R * 2, R * 2).withCentre (c), 0.12f);
    g.fillPath (tail, rot);
    {
        // glossy top face: a soft streak along the block
        Path streak;
        streak.addRoundedRectangle (c.x - tailHalf * 0.55f, c.y + R * 0.10f, tailHalf * 0.35f, tailEnd - c.y - R * 0.18f, 2.0f);
        g.setColour (Colours::white.withAlpha (0.16f));
        g.fillPath (streak, rot);
    }
    g.setColour (Colours::black.withAlpha (0.5f));
    g.strokePath (tail, PathStrokeType (0.8f), rot);

    // ---- fluted hub ----
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillPath (hub, rot.translated (0.8f, 1.4f));
    litFill (Rectangle<float> (Rh * 2, Rh * 2).withCentre (c), 0.08f);
    g.fillPath (hub, rot);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.strokePath (hub, PathStrokeType (0.8f), rot);

    // rings on the top: an engraved ring and a raised centre boss
    auto ring = [&] (float r, float alphaDark, float alphaLight)
    {
        g.setColour (Colours::black.withAlpha (alphaDark));
        g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c), 1.0f);
        g.setColour (Colours::white.withAlpha (alphaLight));
        g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c.translated (0.5f, 0.6f)), 0.6f);
    };
    ring (Rh * 0.74f, 0.45f, 0.18f);
    const float Rc = Rh * 0.38f;
    g.setGradientFill (ColourGradient (bodyLight.brighter (0.2f), c.x - Rc, c.y - Rc, bodyDark, c.x + Rc, c.y + Rc, false));
    g.fillEllipse (Rectangle<float> (Rc * 2, Rc * 2).withCentre (c));
    ring (Rc, 0.5f, 0.22f);

    // gloss highlight across the hub
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.38f), c.x - Rh * 0.45f, c.y - Rh * 0.5f,
                                       Colours::white.withAlpha (0.0f), c.x - Rh * 0.45f + Rh * 0.6f, c.y - Rh * 0.5f, true));
    g.fillPath (hub, rot.followedBy (AffineTransform()).translated (0, 0));

    if (! s.isEnabled()) g.endTransparencyLayer();
}

int KintsugiLookAndFeel::getSliderThumbRadius (juce::Slider& s)
{
    return s.getProperties()["fader"] ? Layout::faderThumb : LookAndFeel_V4::getSliderThumbRadius (s);
}

void KintsugiLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                           float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& s)
{
    using namespace juce;
    if (! s.getProperties()["fader"])
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
        return;
    }

    // Console fader: a long slot cut into the plate and a ridged cap riding in it
    const float cx = (float) x + (float) w * 0.5f;
    const float top = (float) y - (float) Layout::faderThumb + 4.0f;
    const float bottom = (float) (y + h + Layout::faderThumb) - 4.0f;
    const auto slot = Rectangle<float> (cx - 3.0f, top, 6.0f, bottom - top);
    g.setColour (Colours::white.withAlpha (0.14f));               // lit lower/right lip
    g.fillRoundedRectangle (slot.translated (0.8f, 0.8f), 3.0f);
    g.setColour (Colour (0xff050504));
    g.fillRoundedRectangle (slot, 3.0f);
    g.setColour (Colour (0xff2c2a26));                              // the stem visible in the slot
    g.fillRect (slot.reduced (2.2f, 3.0f));

    // Cap: a classic British console fader knob in the same oxblood red as the switches. A solid block
    // with chamfered sides and a concave, dished top that your finger sits in; a cream line across the middle.
    const auto cap = Rectangle<float> (36.0f, 2.0f * Layout::faderThumb).withCentre ({ cx, sliderPos });
    const Colour body (0xff5e1612), bodyDark (0xff2a0705), bodyLight (0xff9b3328);
    for (int i = 1; i <= 6; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.08f));
        g.fillRoundedRectangle (cap.translated (1.2f + i * 0.7f, 2.2f + i * 1.0f).expanded (i * 0.5f), 4.0f);
    }
    // the block, with chamfered sides: left and top faces catch the light, right and bottom fall away
    g.setGradientFill (ColourGradient (bodyLight, cap.getX(), cap.getY(), bodyDark, cap.getRight(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 4.0f);
    const auto dishR = cap.reduced (4.0f, 4.5f);
    {
        Path l, r, t, b;
        l.addQuadrilateral (cap.getX() + 1, cap.getY() + 2, dishR.getX(), dishR.getY(), dishR.getX(), dishR.getBottom(), cap.getX() + 1, cap.getBottom() - 2);
        r.addQuadrilateral (cap.getRight() - 1, cap.getY() + 2, dishR.getRight(), dishR.getY(), dishR.getRight(), dishR.getBottom(), cap.getRight() - 1, cap.getBottom() - 2);
        t.addQuadrilateral (cap.getX() + 2, cap.getY() + 1, cap.getRight() - 2, cap.getY() + 1, dishR.getRight(), dishR.getY(), dishR.getX(), dishR.getY());
        b.addQuadrilateral (cap.getX() + 2, cap.getBottom() - 1, cap.getRight() - 2, cap.getBottom() - 1, dishR.getRight(), dishR.getBottom(), dishR.getX(), dishR.getBottom());
        g.setColour (bodyLight.brighter (0.15f)); g.fillPath (l);
        g.setColour (bodyLight.brighter (0.30f)); g.fillPath (t);
        g.setColour (bodyDark.darker (0.15f));    g.fillPath (r);
        g.setColour (bodyDark.darker (0.35f));    g.fillPath (b);
    }
    // the dished top: its upper half faces away from the light, its lower half towards it
    {
        ColourGradient dish (bodyDark, dishR.getCentreX(), dishR.getY(), bodyLight.brighter (0.25f), dishR.getCentreX(), dishR.getBottom(), false);
        dish.addColour (0.45, body.darker (0.15f));
        g.setGradientFill (dish);
        g.fillRoundedRectangle (dishR, 2.0f);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.25f), dishR.getX(), dishR.getCentreY(),
                                           Colours::black.withAlpha (0.0f), dishR.getX() + dishR.getWidth() * 0.3f, dishR.getCentreY(), false));
        g.fillRoundedRectangle (dishR, 2.0f);
        // the glossy plastic catches a soft reflection low in the dish
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.28f), dishR.getCentreX() - 4.0f, dishR.getBottom() - 6.0f,
                                           Colours::white.withAlpha (0.0f), dishR.getCentreX() + 8.0f, dishR.getBottom() - 2.0f, true));
        g.fillRoundedRectangle (dishR, 2.0f);
    }
    // the cream indicator line, inlaid across the middle
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (cap.getX() + 1.0f, cap.getCentreY() - 1.0f, cap.getWidth() - 2.0f, 2.8f);
    g.setColour (Palette::cream);
    g.fillRect (cap.getX() + 1.0f, cap.getCentreY() - 1.2f, cap.getWidth() - 2.0f, 2.2f);
    // a little wear on the line where fingers have rubbed it
    g.setColour (bodyLight.withAlpha (0.35f));
    g.fillRect (cap.getCentreX() - 3.0f, cap.getCentreY() - 1.2f, 5.0f, 2.2f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (cap, 4.0f, 0.9f);
}


//==============================================================================
// A replacement knob from the repairer's drawer: solid turned brass, knurled skirt, spun top,
// an engraved and black-filled pointer line. Not the original, but chosen to belong.
//==============================================================================
// The Kintsugi knob: the repairer's showpiece. An ivory cap that broke into pieces and was mended
// with gold, seams meeting in Y-junctions, one chipped piece of the rim rebuilt in solid gold, set in
// a knurled brass skirt. The whole repair turns with the knob.
void KintsugiLookAndFeel::drawKintsugiKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    using namespace juce;
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.76f;
    const float Rc = R * 0.82f;
    const float lightAngle = -MathConstants<float>::pi * 0.25f;
    auto circle = [c] (float r, Point<float> off = {}) { return Rectangle<float> (r * 2, r * 2).withCentre (c + off); };
    auto polar  = [c] (float r, float a) { return c.getPointOnCircumference (r, a); };
    const Colour bDark (0xff5e4518), bMid (0xffb8913f), bLite (0xfff4dc96);
    const Colour gold (0xffd1a94e), goldLite (0xfff1d98f), goldDark (0xff8a6526);

    if (! s.isEnabled())
        g.beginTransparencyLayer (0.45f);

    for (int i = 0; i < 8; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.07f));
        g.fillEllipse (circle (R + (float) i * 1.0f, { 2.2f, 3.6f }));
    }

    // knurled brass skirt
    g.setGradientFill (ColourGradient (bMid, c.x - R, c.y - R, bDark, c.x + R, c.y + R, false));
    g.fillEllipse (circle (R));
    constexpr int teeth = 84;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / (float) teeth;
        const float lit = std::pow (0.5f + 0.5f * std::cos (a - lightAngle), 2.0f);
        g.setColour (bLite.withAlpha (jlimit (0.0f, 1.0f, 0.15f + 0.7f * lit)));
        g.drawLine ({ polar (R * 0.87f, a), polar (R * 0.995f, a) }, 1.0f);
        g.setColour (bDark.darker (0.6f).withAlpha (0.55f));
        g.drawLine ({ polar (R * 0.87f, a + 0.037f), polar (R * 0.995f, a + 0.037f) }, 0.7f);
    }
    g.setColour (bDark.darker (0.8f));
    g.drawEllipse (circle (R), 0.9f);
    // polished brass bezel around the cap
    g.setGradientFill (ColourGradient (bLite, c.x - R, c.y - R, bDark, c.x + R, c.y + R, false));
    g.fillEllipse (circle (Rc + 2.2f));
    g.setColour (bDark.darker (0.6f).withAlpha (0.8f));
    g.drawEllipse (circle (Rc + 0.3f), 0.8f);

    // the ivory cap, gently domed and glazed
    g.setGradientFill (ColourGradient (Colour (0xfff7eedb), c.x - Rc * 0.4f, c.y - Rc * 0.45f, Colour (0xffc9b68c), c.x + Rc, c.y + Rc, true));
    g.fillEllipse (circle (Rc));

    {
        Graphics::ScopedSaveState ss (g);
        Path cap;
        cap.addEllipse (circle (Rc));
        g.reduceClipRegion (cap);
        const auto rot = AffineTransform::rotation (angle, c.x, c.y);
        auto P = [c, Rc] (float px, float py) { return Point<float> (c.x + px * Rc, c.y + py * Rc); };

        // the piece that chipped out of the rim, rebuilt in solid gold
        {
            Path chip;
            chip.startNewSubPath (P (-1.15f, 0.20f));
            chip.lineTo (P (-0.78f, 0.27f));
            chip.lineTo (P (-0.66f, 0.47f));
            chip.lineTo (P (-0.74f, 0.70f));
            chip.lineTo (P (-1.10f, 0.78f));
            chip.closeSubPath();
            g.setColour (Colour (0xff4a3712).withAlpha (0.5f));
            g.fillPath (chip, rot.translated (0.3f, 0.4f));
            g.setGradientFill (ColourGradient (goldLite, c.x - Rc, c.y - Rc * 0.2f, goldDark, c.x - Rc * 0.5f, c.y + Rc * 0.8f, false));
            g.fillPath (chip, rot);
            Random rng (11);
            const auto bb = chip.getBounds().transformedBy (rot);
            Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (chip, rot);
            for (int i = 0; i < 260; ++i)
            {
                const Point<float> q (bb.getX() + rng.nextFloat() * bb.getWidth(), bb.getY() + rng.nextFloat() * bb.getHeight());
                g.setColour ((rng.nextBool() ? goldLite : goldDark).withAlpha (0.18f + 0.2f * rng.nextFloat()));
                g.fillRect (Rectangle<float> (0.5f, 0.5f).withCentre (q));
            }
        }

        // the fractures, mended with gold: nearly straight lines, two Y-junctions, out to the rim
        const auto J1 = P (-0.10f, -0.02f), J2 = P (0.16f, 0.32f);
        const std::vector<std::vector<Point<float>>> lines {
            { P (-1.15f, -0.18f), P (-0.62f, -0.10f), P (-0.32f, -0.02f), J1 },
            { J1, P (0.14f, -0.38f), P (0.36f, -0.72f), P (0.50f, -1.15f) },
            { J1, P (0.03f, 0.14f), J2 },
            { J2, P (0.55f, 0.36f), P (0.85f, 0.46f), P (1.15f, 0.52f) },
            { J2, P (0.08f, 0.64f), P (-0.10f, 0.85f), P (-0.18f, 1.15f) },
            { P (-0.78f, 0.27f), P (-0.55f, 0.12f), P (-0.32f, -0.02f) },   // from the gold chip back to the main crack
        };
        Random rng (77);
        for (auto& pts : lines)
        {
            std::vector<Point<float>> L, Rr;
            for (size_t i = 0; i + 1 < pts.size(); ++i)
                for (int k = 0; k < 8; ++k)
                {
                    const float t = (float) k / 8.0f;
                    const auto p = pts[i] + (pts[i + 1] - pts[i]) * t;
                    const auto d = pts[i + 1] - pts[i];
                    const float dl = jmax (0.001f, d.getDistanceFromOrigin());
                    const Point<float> n (-d.y / dl, d.x / dl);
                    const float wd = 0.85f + 0.45f * rng.nextFloat();
                    L.push_back (p + n * wd);
                    Rr.push_back (p - n * wd);
                }
            L.push_back (pts.back()); Rr.push_back (pts.back());
            Path seam;
            seam.startNewSubPath (L.front());
            for (auto& p : L) seam.lineTo (p);
            for (auto it = Rr.rbegin(); it != Rr.rend(); ++it) seam.lineTo (*it);
            seam.closeSubPath();
            seam = seam.createPathWithRoundedCorners (0.7f);
            g.setColour (Colour (0xff4a3712).withAlpha (0.45f));
            g.fillPath (seam, rot.translated (0.3f, 0.4f));
            g.setGradientFill (ColourGradient (goldLite, c.x - Rc, c.y - Rc, goldDark, c.x + Rc, c.y + Rc, false));
            g.fillPath (seam, rot);
            g.setColour (Colour (0xfffbecc0).withAlpha (0.55f));
            g.strokePath (seam, PathStrokeType (0.35f), rot.translated (-0.25f, -0.3f));
        }
        // the lacquer pools a little where cracks meet
        for (auto j : { J1, J2 })
        {
            const auto jp = j.transformedBy (rot);
            g.setColour (gold);
            g.fillEllipse (Rectangle<float> (3.4f, 3.4f).withCentre (jp));
        }

        // pointer: an inlaid black line ending in a small gold pip
        g.setColour (Colour (0xff1a1714));
        g.drawLine ({ polar (Rc * 0.28f, angle), polar (Rc * 0.80f, angle) }, 2.6f);
        g.setGradientFill (ColourGradient (goldLite, polar (Rc * 0.9f, angle).x - 1.5f, polar (Rc * 0.9f, angle).y - 1.5f,
                                           goldDark, polar (Rc * 0.9f, angle).x + 2.0f, polar (Rc * 0.9f, angle).y + 2.0f, false));
        g.fillEllipse (Rectangle<float> (4.4f, 4.4f).withCentre (polar (Rc * 0.90f, angle)));

        // glaze: a soft highlight that stays put while the knob turns
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.45f), c.x - Rc * 0.38f, c.y - Rc * 0.42f,
                                           Colours::white.withAlpha (0.0f), c.x - Rc * 0.38f + Rc * 0.55f, c.y - Rc * 0.42f, true));
        g.fillEllipse (circle (Rc));
    }

    if (! s.isEnabled())
        g.endTransparencyLayer();
}

// Anemoia's hero knob changes with "the times". Four positions, four eras of knob:
//   0  contemporary gear: black anodised aluminium, knurled, with a crisp white indicator
//   1  the 80s and 90s: ribbed black plastic skirt, grey cap, painted white line
//   2  the 50s to 70s: glossy black bakelite, domed cap on a flared flange, curved white inlay
//   3  the oldest: turned wood with a polished brass pointer
void KintsugiLookAndFeel::drawNostalgiaKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    using namespace juce;
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.88f;
    const float pos = (float) s.valueToProportionOfLength (s.getValue());
    auto circle = [c] (float r, Point<float> off = {}) { return Rectangle<float> (r * 2, r * 2).withCentre (c + off); };
    auto smooth = [] (float a, float b, float v) { const float t = jlimit (0.0f, 1.0f, (v - a) / (b - a)); return t * t * (3.0f - 2.0f * t); };
    const auto rot = AffineTransform::rotation (angle, c.x, c.y);
    auto pointer = [&] (Colour col, float r0, float r1, float width, float shadowA)
    {
        Path line; line.addRoundedRectangle (c.x - width * 0.5f, c.y - r1, width, r1 - r0, width * 0.45f);
        g.setColour (Colours::black.withAlpha (shadowA));
        g.fillPath (line, rot.translated (0.7f, 1.1f));
        g.setColour (col);
        g.fillPath (line, rot);
        return line;
    };
    auto clipTo = [&] (Graphics& gg, float r) { Path cp; cp.addEllipse (circle (r)); gg.reduceClipRegion (cp); };

    auto era = [&] (int k)
    {
        switch (k)
        {
            case 0:   // contemporary: matte graphite, knurled edge, black top with a white indicator
            {
                const float r = R * 0.94f;
                g.setGradientFill (ColourGradient (Colour (0xff4b5056), c.x - r, c.y - r, Colour (0xff15171a), c.x + r, c.y + r, false));
                g.fillEllipse (circle (r));
                for (int i = 0; i < 72; ++i)
                {
                    const float a = (float) i * MathConstants<float>::twoPi / 72.0f;
                    g.setColour (Colours::black.withAlpha (0.55f));
                    g.drawLine ({ c.getPointOnCircumference (r * 0.90f, a), c.getPointOnCircumference (r * 0.985f, a) }, 0.9f);
                    g.setColour (Colours::white.withAlpha (0.10f));
                    g.drawLine ({ c.getPointOnCircumference (r * 0.90f, a + 0.025f), c.getPointOnCircumference (r * 0.985f, a + 0.025f) }, 0.6f);
                }
                g.setColour (Colour (0xffb4bbc2));   // a bright machined ring round the top
                g.drawEllipse (circle (r * 0.86f), 1.4f);
                g.setGradientFill (ColourGradient (Colour (0xff33383d), c.x - r * 0.5f, c.y - r * 0.6f, Colour (0xff131517), c.x + r * 0.7f, c.y + r * 0.7f, false));
                g.fillEllipse (circle (r * 0.83f));
                g.setColour (Colours::white.withAlpha (0.10f));
                g.drawEllipse (circle (r * 0.83f - 1.0f, { 0.4f, 0.6f }), 0.7f);
                pointer (Colour (0xfff5f7f8), r * 0.34f, r * 0.78f, 3.0f, 0.5f);
                g.setColour (Colour (0xff1c1e21));
                g.fillEllipse (circle (r * 0.12f));
                break;
            }
            case 1:   // the 80s and 90s: black fluted skirt, gold brushed-aluminium cap with a brass rim and a black slot
            {
                const float r = R * 0.98f;
                // the skirt: tall black flutes seen from above
                g.setColour (Colour (0xff0a0a0b));
                g.fillEllipse (circle (r));
                const int flutes = 24;
                for (int i = 0; i < flutes; ++i)
                {
                    const float a0 = (float) i * MathConstants<float>::twoPi / flutes, a1 = a0 + MathConstants<float>::twoPi / flutes * 0.66f;
                    Path fl;
                    fl.startNewSubPath (c.getPointOnCircumference (r * 0.62f, a0));
                    fl.lineTo (c.getPointOnCircumference (r * 0.99f, a0));
                    fl.lineTo (c.getPointOnCircumference (r * 0.99f, a1));
                    fl.lineTo (c.getPointOnCircumference (r * 0.62f, a1));
                    fl.closeSubPath();
                    const float facing = std::cos ((a0 + a1) * 0.5f - MathConstants<float>::pi * 1.25f);
                    g.setColour (Colour (0xff2a2a2c).interpolatedWith (Colours::white, jmax (0.0f, facing) * 0.10f));
                    g.fillPath (fl);
                    g.setColour (Colours::white.withAlpha (0.10f));
                    g.drawLine ({ c.getPointOnCircumference (r * 0.99f, a0 + 0.02f), c.getPointOnCircumference (r * 0.99f, a1 - 0.02f) }, 0.8f);
                }
                g.setColour (Colours::black.withAlpha (0.85f));
                g.drawEllipse (circle (r), 1.0f);
                // the cap's drop shadow onto the flutes
                g.setColour (Colours::black.withAlpha (0.6f));
                g.fillEllipse (circle (r * 0.70f + 1.6f, { 0.0f, 0.0f }));
                // brass rim
                g.setGradientFill (ColourGradient (Colour (0xfff0cf7e), c.x - r * 0.6f, c.y - r * 0.6f, Colour (0xff8a6428), c.x + r * 0.6f, c.y + r * 0.7f, false));
                g.fillEllipse (circle (r * 0.70f));
                for (int i = 0; i < 90; ++i)   // fine milling on the rim
                {
                    const float a = (float) i * MathConstants<float>::twoPi / 90.0f;
                    g.setColour (Colours::black.withAlpha (0.16f));
                    g.drawLine ({ c.getPointOnCircumference (r * 0.64f, a), c.getPointOnCircumference (r * 0.70f, a) }, 0.5f);
                }
                // the brushed gold top: a spun finish, bright and dark sectors like the real thing
                {
                    const float rc = r * 0.63f;
                    Graphics::ScopedSaveState ss (g);
                    Path cp; cp.addEllipse (circle (rc));
                    g.reduceClipRegion (cp);
                    g.setColour (Colour (0xffd9b45c));
                    g.fillEllipse (circle (rc));
                    const int sectors = 90;
                    for (int i = 0; i < sectors; ++i)
                    {
                        const float a0 = (float) i * MathConstants<float>::twoPi / sectors, a1 = a0 + MathConstants<float>::twoPi / sectors;
                        const float am = (a0 + a1) * 0.5f;
                        const float v = 0.5f + 0.5f * std::cos (2.0f * (am - MathConstants<float>::pi * 1.25f));   // two bright, two dark sectors
                        Path w;
                        w.startNewSubPath (c);
                        w.lineTo (c.getPointOnCircumference (rc * 1.1f, a0));
                        w.lineTo (c.getPointOnCircumference (rc * 1.1f, a1));
                        w.closeSubPath();
                        g.setColour (Colour (0xff9a7430).interpolatedWith (Colour (0xfff7e3a0), v));
                        g.fillPath (w);
                    }
                    Random rng (21);
                    for (int i = 0; i < 70; ++i)   // brushing streaks
                    {
                        const float a = rng.nextFloat() * MathConstants<float>::twoPi;
                        g.setColour ((rng.nextBool() ? Colours::white : Colours::black).withAlpha (0.05f));
                        g.drawLine ({ c.getPointOnCircumference (rc * 0.1f, a), c.getPointOnCircumference (rc, a) }, 0.6f);
                    }
                    // a worn-in dullness, a little dust
                    g.setColour (Colour (0xff6b5a3a).withAlpha (0.10f));
                    g.fillEllipse (circle (rc));
                }
                g.setColour (Colour (0xffffeeb0).withAlpha (0.55f));
                g.drawEllipse (circle (r * 0.63f - 0.5f, { 0.5f, 0.8f }), 0.8f);
                g.setColour (Colours::black.withAlpha (0.45f));
                g.drawEllipse (circle (r * 0.63f), 0.8f);
                // the black slot
                {
                    Path slot;
                    slot.addRoundedRectangle (c.x + r * 0.16f, c.y - r * 0.055f, r * 0.42f, r * 0.11f, 0.8f);
                    // slot points up at zero rotation: turn it a quarter so it matches the pointer direction
                    const auto q = AffineTransform::rotation (-MathConstants<float>::halfPi, c.x, c.y);
                    g.setColour (Colour (0xff17130c));
                    g.fillPath (slot, q.followedBy (rot));
                    g.setColour (Colours::white.withAlpha (0.18f));
                    g.strokePath (slot, PathStrokeType (0.5f), q.followedBy (rot).translated (0.3f, 0.5f));
                }
                break;
            }
            case 2:   // the 50s to 70s: glossy black bakelite, a domed cap on a flared flange with a ridged pointer fin and a curved white inlay
            {
                const float r = R * 0.99f;
                // the flange, faceted in wedges
                g.setGradientFill (ColourGradient (Colour (0xff35383c), c.x - r * 0.6f, c.y - r * 0.7f, Colour (0xff060708), c.x + r, c.y + r, true));
                g.fillEllipse (circle (r));
                for (int i = 0; i < 14; ++i)
                {
                    const float a0 = (float) i * MathConstants<float>::twoPi / 14.0f, a1 = a0 + MathConstants<float>::twoPi / 14.0f;
                    Path wedge;
                    wedge.startNewSubPath (c.getPointOnCircumference (r * 0.60f, a0));
                    wedge.lineTo (c.getPointOnCircumference (r * 0.985f, a0));
                    wedge.lineTo (c.getPointOnCircumference (r * 0.985f, a1));
                    wedge.lineTo (c.getPointOnCircumference (r * 0.60f, a1));
                    wedge.closeSubPath();
                    // facets facing the light are lifted, the others sink
                    const float facing = std::cos ((a0 + a1) * 0.5f - MathConstants<float>::pi * 1.25f);
                    g.setColour ((facing > 0 ? Colours::white : Colours::black).withAlpha (std::abs (facing) * (facing > 0 ? 0.09f : 0.28f)));
                    g.fillPath (wedge);
                }
                g.setColour (Colours::white.withAlpha (0.16f));
                g.drawEllipse (circle (r - 1.0f, { 0.4f, 0.7f }), 0.9f);
                g.setColour (Colours::black.withAlpha (0.8f));
                g.drawEllipse (circle (r), 1.0f);
                // the pointer fin: a raised wedge on the flange, running out from the foot of the cap
                {
                    Path fin;
                    fin.startNewSubPath (c.x - 0.02f * r, c.y - 0.70f * r);
                    fin.lineTo (c.x - 0.14f * r, c.y - 0.97f * r);
                    fin.lineTo (c.x + 0.12f * r, c.y - 0.97f * r);
                    fin.closeSubPath();
                    g.setColour (Colours::black.withAlpha (0.55f));
                    g.fillPath (fin, rot.translated (1.0f, 1.6f));
                    g.setGradientFill (ColourGradient (Colour (0xff3d4146), c.x - 0.14f * r, c.y - 0.97f * r, Colour (0xff0a0b0c), c.x + 0.12f * r, c.y - 0.80f * r, false));
                    g.fillPath (fin, rot);
                    g.setColour (Colours::white.withAlpha (0.18f));
                    g.strokePath (fin, PathStrokeType (0.7f), rot);
                }
                // the domed cap, with a scalloped edge: smooth and glossy, blue-black
                {
                    Path cap;
                    for (int i = 0; i <= 140; ++i)
                    {
                        const float a2 = (float) i * MathConstants<float>::twoPi / 140.0f;
                        const float rb = r * 0.74f * (1.0f + 0.022f * std::cos (7.0f * a2));
                        const auto pt = c.getPointOnCircumference (rb, a2);
                        if (i == 0) cap.startNewSubPath (pt); else cap.lineTo (pt);
                    }
                    cap.closeSubPath();
                    g.setColour (Colours::black.withAlpha (0.55f));
                    g.fillPath (cap, AffineTransform::translation (1.0f, 1.8f));
                    ColourGradient cg (Colour (0xff4a525c), c.x - r * 0.35f, c.y - r * 0.40f, Colour (0xff05070a), c.x + r * 0.7f, c.y + r * 0.75f, true);
                    cg.addColour (0.45, Colour (0xff15191e));
                    g.setGradientFill (cg);
                    g.fillPath (cap);
                    g.setColour (Colours::black.withAlpha (0.85f));
                    g.strokePath (cap, PathStrokeType (1.0f));
                    // a window reflected in the gloss: two bright panes with a dark bar between them
                    Graphics::ScopedSaveState ss (g);
                    g.reduceClipRegion (cap);
                    Path pane1, pane2;
                    pane1.addQuadrilateral (c.x - r * 0.52f, c.y - r * 0.50f, c.x - r * 0.10f, c.y - r * 0.56f, c.x - r * 0.12f, c.y - r * 0.18f, c.x - r * 0.50f, c.y - r * 0.14f);
                    pane2.addQuadrilateral (c.x - r * 0.02f, c.y - r * 0.56f, c.x + r * 0.34f, c.y - r * 0.46f, c.x + r * 0.26f, c.y - r * 0.12f, c.x - r * 0.04f, c.y - r * 0.18f);
                    g.setGradientFill (ColourGradient (Colour (0xff9fb0c2).withAlpha (0.42f), c.x - r * 0.5f, c.y - r * 0.5f, Colour (0xff9fb0c2).withAlpha (0.10f), c.x - r * 0.1f, c.y - r * 0.15f, false));
                    g.fillPath (pane1);
                    g.setGradientFill (ColourGradient (Colour (0xffb6c4d2).withAlpha (0.35f), c.x, c.y - r * 0.55f, Colour (0xffb6c4d2).withAlpha (0.06f), c.x + r * 0.2f, c.y - r * 0.1f, false));
                    g.fillPath (pane2);
                    g.setColour (Colours::white.withAlpha (0.10f));   // soft rim light along the lower right
                    g.drawEllipse (circle (r * 0.74f - 2.0f, { -0.5f, -0.8f }), 1.4f);
                    Random rng (5);
                    for (int i = 0; i < 24; ++i)   // dust and tiny pits in the polish
                    {
                        g.setColour (Colours::white.withAlpha (0.12f + 0.15f * rng.nextFloat()));
                        g.fillEllipse (Rectangle<float> (0.7f, 0.7f).withCentre (c.getPointOnCircumference (r * 0.7f * std::sqrt (rng.nextFloat()), rng.nextFloat() * MathConstants<float>::twoPi)));
                    }
                }
                // the white inlay: a curved line from the top of the cap, over its edge and down onto the fin
                {
                    Path inlay;
                    inlay.startNewSubPath (c.x, c.y - 0.16f * r);
                    inlay.quadraticTo (c.x + 0.16f * r, c.y - 0.62f * r, c.x + 0.01f * r, c.y - 0.97f * r);
                    g.setColour (Colours::black.withAlpha (0.6f));
                    g.strokePath (inlay, PathStrokeType (3.8f, PathStrokeType::curved, PathStrokeType::rounded), rot.translated (0.6f, 1.0f));
                    g.setColour (Colour (0xfff3f1ea));
                    g.strokePath (inlay, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded), rot);
                }
                break;
            }
            default:  // the oldest: turned wood, brass pointer
            {
                const float r = R * 0.98f;
                Graphics::ScopedSaveState ss (g);
                clipTo (g, r);
                ColourGradient wg (Colour (0xff8b5a2c), c.x - r * 0.25f, c.y - r * 0.3f, Colour (0xff2e1809), c.x + r, c.y + r, true);
                wg.addColour (0.55, Colour (0xff5d3819));
                g.setGradientFill (wg);
                g.fillEllipse (circle (r));
                Random rng (91);
                const auto ringC = Point<float> (-r * 0.85f, r * 0.70f);
                float rr = r * 0.25f;
                while (rr < r * 2.9f)
                {
                    g.setColour ((rng.nextFloat() < 0.6f ? Colour (0xff2a1507) : Colour (0xffb98446)).withAlpha (0.14f + 0.20f * rng.nextFloat()));
                    g.drawEllipse (circle (rr, ringC), 0.6f + rng.nextFloat() * 1.3f);
                    rr += 1.6f + rng.nextFloat() * 3.6f;
                }
                for (int i = 0; i < 26; ++i)
                {
                    const float yy = c.y - r + rng.nextFloat() * 2.0f * r;
                    g.setColour (Colour (0xff1f0f04).withAlpha (0.05f + 0.10f * rng.nextFloat()));
                    g.drawLine (c.x - r, yy, c.x + r, yy + (rng.nextFloat() - 0.5f) * 5.0f, 0.5f + rng.nextFloat());
                }
                for (float r2 = r * 0.22f; r2 < r * 0.97f; r2 += 2.4f)
                {
                    g.setColour (Colours::black.withAlpha (0.06f));
                    g.drawEllipse (circle (r2), 0.5f);
                }
                g.setColour (Colour (0xff1e0e04).withAlpha (0.55f));
                g.drawEllipse (circle (r * 0.66f), 1.0f);
                g.setColour (Colour (0xffe0a766).withAlpha (0.30f));
                g.drawEllipse (circle (r * 0.66f - 1.0f, { 0.5f, 0.8f }), 0.7f);
                g.setGradientFill (ColourGradient (Colour (0xffe6b777).withAlpha (0.34f), c.x - r * 0.7f, c.y - r * 0.6f, Colour (0xffe6b777).withAlpha (0.0f), c.x, c.y, true));
                g.fillEllipse (circle (r));
                for (int i = 0; i < 22; ++i)
                {
                    const float a = rng.nextFloat() * MathConstants<float>::twoPi, r3 = r * (0.2f + 0.78f * std::sqrt (rng.nextFloat()));
                    g.setColour (Colour (0xff1b0c03).withAlpha (0.25f + 0.25f * rng.nextFloat()));
                    g.fillEllipse (Rectangle<float> (0.8f + rng.nextFloat() * 1.8f, 0.7f + rng.nextFloat() * 1.2f).withCentre (c.getPointOnCircumference (r3, a)));
                }
                g.setColour (Colour (0xffd9a468).withAlpha (0.55f));
                g.drawEllipse (circle (r - 1.0f, { 0.3f, 0.5f }), 1.0f);
                // polished brass pointer
                const auto line = pointer (Colour (0xfff4d675), r * 0.38f, r * 0.90f, 3.2f, 0.5f);
                Path glint; glint.addRoundedRectangle (c.x - 0.5f, c.y - r * 0.88f, 1.0f, r * 0.50f, 0.5f);
                g.setColour (Colour (0xffffffe8).withAlpha (0.85f));
                g.fillPath (glint, rot.translated (-0.4f, 0.0f));
                juce::ignoreUnused (line);
                break;
            }
        }
    };

    if (! s.isEnabled()) g.beginTransparencyLayer (0.45f);

    // the shadow the knob throws, whichever era it is
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.08f));
        g.fillEllipse (circle (R + i * 0.5f, { 1.5f + i * 0.5f, 2.6f + i * 0.8f }));
    }

    // four positions, four knobs; a quick cross-fade as the knob passes from one era to the next
    const float p = pos * 3.0f;
    const int lower = jlimit (0, 3, (int) std::floor (p));
    const float mixUp = lower >= 3 ? 0.0f : smooth (0.42f, 0.58f, p - (float) lower);
    if (mixUp < 0.999f) era (lower);
    if (mixUp > 0.001f)
    {
        g.beginTransparencyLayer (mixUp);
        era (lower + 1);
        g.endTransparencyLayer();
    }

    // and the years: brand new at the start, steadily more worn, dulled and grimy towards the end
    if (s.getProperties().getWithDefault ("wearWithAge", false))
    {
        const float wear = jlimit (0.0f, 1.0f, pos);
        if (wear > 0.01f)
        {
            Graphics::ScopedSaveState ss (g);
            Path cp; cp.addEllipse (circle (R));
            g.reduceClipRegion (cp);
            // the gloss goes: a warm, dusty haze, heavier towards the rim where hands have been
            {
                ColourGradient hz (Colour (0xff7a6a4a).withAlpha (0.10f * wear), c.x, c.y, Colour (0xff3a2c18).withAlpha (0.46f * wear), c.x + R, c.y, true);
                g.setGradientFill (hz);
                g.fillEllipse (circle (R));
            }
            g.setColour (Colour (0xff2a1e10).withAlpha (0.38f * wear));   // grime packed into the edge
            g.drawEllipse (circle (R - 1.2f), 2.4f);
            Random rng (77);
            const float late = smooth (0.55f, 0.85f, wear);   // the last knob is worn by use, not scratched
            const int scratches = 2 + (int) (7 * wear * (1.0f - late));
            for (int i = 0; i < scratches; ++i)   // a few short, fine scratches
            {
                const float a = rng.nextFloat() * MathConstants<float>::twoPi, rr = R * (0.3f + 0.7f * rng.nextFloat());
                const auto p0 = c.getPointOnCircumference (rr, a);
                const float ln = 2.0f + 4.0f * rng.nextFloat(), da = (rng.nextFloat() - 0.5f) * 3.0f;
                const Point<float> p1 (p0.x + ln * std::cos (da), p0.y + ln * std::sin (da));
                g.setColour (Colours::white.withAlpha (0.10f + 0.12f * rng.nextFloat()));
                g.drawLine ({ p0, p1 }, 0.5f);
            }
            const int specks = 8 + (int) (45 * wear);
            for (int i = 0; i < specks; ++i)   // dust and dirt
            {
                const auto pt = c.getPointOnCircumference (R * std::sqrt (rng.nextFloat()), rng.nextFloat() * MathConstants<float>::twoPi);
                g.setColour ((rng.nextInt (4) == 0 ? Colour (0xffcbbf9f) : Colour (0xff1c140a)).withAlpha (0.18f + 0.25f * rng.nextFloat()));
                const float sz = 0.6f + 0.9f * rng.nextFloat();
                g.fillEllipse (Rectangle<float> (sz, sz).withCentre (pt));
            }
            if (late > 0.0f)   // years of hands: soft polished patches where it is gripped, darker grime in between, a few dings
            {
                for (int side = 0; side < 2; ++side)
                {
                    const float ga = side == 0 ? MathConstants<float>::pi * 0.15f : MathConstants<float>::pi * 1.15f;   // where thumb and finger grip
                    for (int k = 0; k < 5; ++k)
                    {
                        const auto pt = c.getPointOnCircumference (R * (0.62f + 0.06f * k), ga + (k - 2) * 0.07f);
                        g.setColour (Colour (0xffe8c98a).withAlpha (0.028f * late));
                        g.fillEllipse (Rectangle<float> (R * 0.40f, R * 0.30f).withCentre (pt));
                    }
                }
                for (int i = 0; i < 7; ++i)
                {
                    const auto pt = c.getPointOnCircumference (R * 0.8f * std::sqrt (rng.nextFloat()), rng.nextFloat() * MathConstants<float>::twoPi);
                    g.setColour (Colour (0xff2a1c0c).withAlpha (0.05f * late));
                    g.fillEllipse (Rectangle<float> (R * (0.2f + 0.3f * rng.nextFloat()), R * (0.2f + 0.3f * rng.nextFloat())).withCentre (pt));
                }
                for (int i = 0; i < 4; ++i)   // small dings
                {
                    const auto pt = c.getPointOnCircumference (R * (0.5f + 0.45f * rng.nextFloat()), rng.nextFloat() * MathConstants<float>::twoPi);
                    g.setColour (Colours::black.withAlpha (0.35f * late));
                    g.fillEllipse (Rectangle<float> (2.0f, 1.6f).withCentre (pt));
                    g.setColour (Colours::white.withAlpha (0.25f * late));
                    g.fillEllipse (Rectangle<float> (1.2f, 0.8f).withCentre (pt + Point<float> (0.4f, 0.7f)));
                }
            }
            g.setColour (Colour (0xff8a7a58).withAlpha (0.12f * wear));   // overall dulling
            g.fillEllipse (circle (R));
        }
    }

    if (! s.isEnabled()) g.endTransparencyLayer();
}

// Samadhi's hero, Effort ("right effort gives samadhi"): a dome of smoked amber glass in a brass bezel, a lamp behind it.
//   bypassed: dark smoked glass. Engaged: a faint pilot glow. The lamp then follows the gain reduction of both stages
//   ("glow", 0..1), pulsing with the voice: amber at the sweet spot (12 o'clock). Past about 2 o'clock ("heat", 0..1) the
//   glass runs hotter and brighter - a warning that the vocal is being overcooked (fine as an effect). The cream line
//   on the glass is the pointer.
void KintsugiLookAndFeel::drawStillnessKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    using namespace juce;
    const bool engaged = (bool) s.getProperties().getWithDefault ("engaged", true);
    const float heat = jlimit (0.0f, 1.0f, (float) (double) s.getProperties().getWithDefault ("heat", 0.0));
    const float glow = engaged ? jlimit (0.0f, 1.0f, 0.14f + 0.86f * (float) (double) s.getProperties().getWithDefault ("glow", 0.0)) : 0.0f;
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    auto circle = [&] (float rr) { return Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c); };
    // the light spilling onto the plate around it
    if (glow > 0.01f)
    {
        const auto haloC = Colour (0xffffa024).interpolatedWith (Colour (0xffff6a1a), heat);
        ColourGradient halo (haloC.withAlpha ((0.35f + 0.3f * heat) * glow), c.x, c.y, haloC.withAlpha (0.0f), c.x + r * (1.25f + 0.15f * heat), c.y, true);
        g.setGradientFill (halo); g.fillEllipse (circle (r * 1.25f));
    }
    // shadow and brass bezel (knurled)
    g.setColour (Colours::black.withAlpha (0.45f)); g.fillEllipse (circle (r).translated (1.5f, 2.5f));
    g.setGradientFill (ColourGradient (Colour (0xfff3d999), c.x - r, c.y - r, Colour (0xff6e4d1c), c.x + r, c.y + r, false));
    g.fillEllipse (circle (r));
    g.setColour (Colour (0xff3d2a10).withAlpha (0.55f));
    for (int i = 0; i < 72; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 72.0f;
        g.drawLine (c.x + std::sin (a) * r * 0.90f, c.y - std::cos (a) * r * 0.90f, c.x + std::sin (a) * r * 0.99f, c.y - std::cos (a) * r * 0.99f, 0.8f);
    }
    g.setGradientFill (ColourGradient (Colour (0xff5a3e16), c.x, c.y - r * 0.86f, Colour (0xffe8c983), c.x, c.y + r * 0.86f, false));
    g.fillEllipse (circle (r * 0.86f));
    // the glass: smoked when dark, amber as the lamp behind it comes up
    // (running hot: from amber towards a fierce orange with a near-white core)
    const auto dark = Colour (0xff1d1410), lit = Colour (0xffffa526).interpolatedWith (Colour (0xffffd9a0), 0.8f * heat);
    const auto mid = dark.interpolatedWith (Colour (0xffc8640e).interpolatedWith (Colour (0xffe8420c), heat), glow);
    const auto core = dark.interpolatedWith (lit, std::pow (glow, 0.8f)).brighter ((0.15f + 0.35f * heat) * glow);
    g.setGradientFill (ColourGradient (core, c.x, c.y + r * 0.1f, mid.darker (0.5f), c.x + r * 0.78f, c.y, true));
    g.fillEllipse (circle (r * 0.78f));
    // a filament ring inside the glass, faint
    g.setColour (lit.withAlpha (0.10f + 0.45f * glow));
    g.drawEllipse (circle (r * 0.44f), 1.2f);
    // the pointer: a cream line on the glass, from near the centre out to the bezel
    const Point<float> d (std::sin (angle), -std::cos (angle));
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawLine (Line<float> (c + d * (r * 0.30f), c + d * (r * 0.74f)).withShortenedStart (0.0f), 4.2f);
    g.setColour (Colour (0xfff2e8cc).withAlpha (s.isEnabled() ? 0.95f : 0.5f));
    g.drawLine (Line<float> (c + d * (r * 0.30f), c + d * (r * 0.74f)), 2.6f);
    // the glass's reflection
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.28f), c.x - r * 0.3f, c.y - r * 0.6f, Colours::white.withAlpha (0.0f), c.x, c.y, false));
    g.fillEllipse (Rectangle<float> (r * 1.0f, r * 0.62f).withCentre (c.translated (-r * 0.12f, -r * 0.36f)));
}

// Mettā's hero, Love: rose glass in a polished copper ring, with a mala of 108 small beads around it. Dark plum when
// off; a soft rose light as it takes the harshness away (the sweet spot a warm rose-gold); too much, and it runs to a
// hot crimson with a bright core. No pointer: its amount, 0 to 100, is written in the glass.
void KintsugiLookAndFeel::drawLoveKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    using namespace juce;
    const bool engaged = (bool) s.getProperties().getWithDefault ("engaged", true);
    const float heat = jlimit (0.0f, 1.0f, (float) (double) s.getProperties().getWithDefault ("heat", 0.0));
    const float glow = engaged ? jlimit (0.0f, 1.0f, 0.14f + 0.86f * (float) (double) s.getProperties().getWithDefault ("glow", 0.0)) : 0.0f;
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    auto circle = [&] (float rr) { return Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c); };
    const Colour rose (0xffff8f86), roseGold (0xffffb48a), crimson (0xffe8263c);
    const auto litC = rose.interpolatedWith (roseGold, 0.45f).interpolatedWith (crimson, heat);
    if (glow > 0.01f)   // the light on the plate around it
    {
        ColourGradient halo (litC.withAlpha ((0.32f + 0.3f * heat) * glow), c.x, c.y, litC.withAlpha (0.0f), c.x + r * 1.3f, c.y, true);
        g.setGradientFill (halo); g.fillEllipse (circle (r * 1.3f));
    }
    // the copper ring: smooth, polished, no knurl
    g.setColour (Colours::black.withAlpha (0.45f)); g.fillEllipse (circle (r).translated (1.5f, 2.5f));
    g.setGradientFill (ColourGradient (Colour (0xfff6c4a4), c.x - r, c.y - r, Colour (0xff5e2a18), c.x + r, c.y + r, false));
    g.fillEllipse (circle (r));
    g.setGradientFill (ColourGradient (Colour (0xff6a3020), c.x - r * 0.9f, c.y - r * 0.9f, Colour (0xffe9a785), c.x + r * 0.9f, c.y + r * 0.9f, false));
    g.fillEllipse (circle (r * 0.93f));
    // the mala: 108 beads in the ring, each catching the light from the upper left
    for (int i = 0; i < 108; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 108.0f;
        const Point<float> p (c.x + std::sin (a) * r * 0.855f, c.y - std::cos (a) * r * 0.855f);
        const float lit = 0.5f + 0.5f * std::cos (a + MathConstants<float>::pi * 0.25f);
        const float br = r * 0.024f + 0.5f;
        g.setColour (Colour (0xff3a160c).withAlpha (0.6f));
        g.fillEllipse (Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (p.translated (0.4f, 0.5f)));
        g.setColour (Colour (0xffb86a4a).interpolatedWith (Colour (0xfffbd6bd), lit));
        g.fillEllipse (Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (p));
    }
    g.setColour (Colour (0xff3a160c).withAlpha (0.7f));
    g.drawEllipse (circle (r * 0.79f), 1.0f);
    // the glass: plum and smoky when dark, rose as the light behind it comes up
    const auto dark = Colour (0xff1e0f14);
    const auto mid = dark.interpolatedWith (Colour (0xffb8424e).interpolatedWith (Colour (0xffc0142c), heat), glow);
    const auto core = dark.interpolatedWith (litC.interpolatedWith (Colour (0xffffe6dc), 0.6f * heat), std::pow (glow, 0.8f)).brighter ((0.12f + 0.35f * heat) * glow);
    g.setGradientFill (ColourGradient (core, c.x, c.y + r * 0.08f, mid.darker (0.55f), c.x + r * 0.76f, c.y, true));
    g.fillEllipse (circle (r * 0.76f));
    // a lotus in the glass, faint: eight petals
    {
        Path lotus;
        for (int k = 0; k < 8; ++k)
        {
            Path petal;
            petal.addEllipse (-r * 0.07f, -r * 0.40f, r * 0.14f, r * 0.34f);
            petal.applyTransform (AffineTransform::rotation (MathConstants<float>::twoPi * (float) k / 8.0f).translated (c));
            lotus.addPath (petal);
        }
        g.setColour (litC.brighter (0.3f).withAlpha (0.06f + 0.30f * glow));
        g.strokePath (lotus, PathStrokeType (0.9f));
    }
    // no pointer: the amount of love is a number in the glass, 0 to 100, lit by the same light
    {
        juce::ignoreUnused (angle);
        const int v = roundToInt (100.0 * s.valueToProportionOfLength (s.getValue()));
        const auto box = Rectangle<float> (r * 1.1f, r * 0.62f).withCentre (c.translated (0.0f, r * 0.04f));
        g.setFont (KintsugiFonts::serif (r * 0.50f).withExtraKerningFactor (0.04f));
        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawText (String (v), box.translated (0.8f, 1.2f), Justification::centred);
        g.setColour (Colour (0xfff6e9d8).interpolatedWith (Colour (0xffffe2d6), glow).withAlpha (s.isEnabled() ? 0.55f + 0.4f * glow : 0.35f));
        g.drawText (String (v), box, Justification::centred);
    }
    // the glass's reflection
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.24f), c.x - r * 0.3f, c.y - r * 0.6f, Colours::white.withAlpha (0.0f), c.x, c.y, false));
    g.fillEllipse (Rectangle<float> (r * 0.96f, r * 0.58f).withCentre (c.translated (-r * 0.12f, -r * 0.35f)));
}

void KintsugiLookAndFeel::drawBrassKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    using namespace juce;
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.74f;
    const float lightAngle = -MathConstants<float>::pi * 0.25f;
    auto circle = [c] (float r, Point<float> off = {}) { return Rectangle<float> (r * 2, r * 2).withCentre (c + off); };
    auto polar  = [c] (float r, float a) { return c.getPointOnCircumference (r, a); };
    Random rng (s.getName().hashCode());
    const Colour dark (0xff5e4518), mid (0xffb8913f), lite (0xfff4dc96);

    if (! s.isEnabled())
        g.beginTransparencyLayer (0.45f);

    for (int i = 0; i < 7; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.07f));
        g.fillEllipse (circle (R + (float) i * 0.9f, { 1.8f, 3.0f }));
    }

    // knurled skirt: fine straight knurl, teeth catching the light on the upper-left
    g.setGradientFill (ColourGradient (mid, c.x - R, c.y - R, dark, c.x + R, c.y + R, false));
    g.fillEllipse (circle (R));
    constexpr int teeth = 64;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / (float) teeth;
        const float lit = std::pow (0.5f + 0.5f * std::cos (a - lightAngle), 2.0f);
        g.setColour (lite.withAlpha (jlimit (0.0f, 1.0f, 0.15f + 0.7f * lit)));
        g.drawLine ({ polar (R * 0.86f, a), polar (R * 0.995f, a) }, 1.0f);
        g.setColour (dark.darker (0.6f).withAlpha (0.55f));
        g.drawLine ({ polar (R * 0.86f, a + 0.045f), polar (R * 0.995f, a + 0.045f) }, 0.7f);
    }
    g.setColour (dark.darker (0.8f));
    g.drawEllipse (circle (R), 0.9f);

    // polished chamfer between skirt and top
    const float Rt = R * 0.84f;
    g.setGradientFill (ColourGradient (lite, c.x - Rt, c.y - Rt, dark, c.x + Rt, c.y + Rt, false));
    g.fillEllipse (circle (Rt));

    // spun top: the lathe reflection forms a bow tie that stays put while the knob turns
    const float Rs = R * 0.76f;
    constexpr int seg = 72;
    for (int i = 0; i < seg; ++i)
    {
        const float a0 = (float) i * MathConstants<float>::twoPi / seg;
        const float a1 = a0 + MathConstants<float>::twoPi / seg * 1.8f;
        const float b = std::pow (0.5f + 0.5f * std::cos (2.0f * (a0 - lightAngle)), 1.5f);
        Path wedge;
        wedge.addPieSegment (circle (Rs), a0, a1, 0.0f);
        g.setColour (Colour (0xff8c6c2c).interpolatedWith (Colour (0xfff7e3a8), b));
        g.fillPath (wedge);
    }
    for (int k = 2; k <= 16; ++k)
    {
        g.setColour ((k % 2 ? Colours::white : Colours::black).withAlpha (0.04f));
        g.drawEllipse (circle (Rs * (float) k / 16.0f), 0.6f);
    }
    // a soft, even patina toward the rim; polished brighter where fingers touch it
    g.setGradientFill (ColourGradient (Colours::transparentBlack, c.x, c.y, Colour (0x55402c0c), c.x + Rs, c.y, true));
    g.fillEllipse (circle (Rs));
    g.setColour (dark.withAlpha (0.8f));
    g.drawEllipse (circle (Rs), 0.7f);
    for (int i = 0; i < 4; ++i)
    {
        const auto p0 = polar (rng.nextFloat() * Rs * 0.8f, rng.nextFloat() * MathConstants<float>::twoPi);
        const auto p1 = p0.getPointOnCircumference (2.0f + rng.nextFloat() * Rs * 0.4f, rng.nextFloat() * MathConstants<float>::twoPi);
        g.setColour ((i % 2 ? Colours::white : dark).withAlpha (0.15f));
        g.drawLine ({ p0, p1 }, 0.45f);
    }

    // engraved pointer line, filled black, with a bright lower lip
    g.setColour (lite.withAlpha (0.7f));
    g.drawLine ({ polar (Rs * 0.25f, angle).translated (0.5f, 0.6f), polar (R * 0.97f, angle).translated (0.5f, 0.6f) }, 1.0f);
    g.setColour (Colour (0xff15110a));
    g.drawLine ({ polar (Rs * 0.25f, angle), polar (R * 0.97f, angle) }, 1.8f);

    if (! s.isEnabled())
        g.endTransparencyLayer();
}

void KintsugiLookAndFeel::drawCreamKnob (juce::Graphics& g, int x, int y, int w, int h, float angle, juce::Slider& s)
{
    // Aged cream plastic knob, seen from above: round skirt with a black dot, seven-sided faceted body,
    // flat top with a black indicator line (the classic "jazz bass" shape)
    using namespace juce;
    const auto c = Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float R = jmin (w, h) * 0.5f * 0.80f;
    const float lightAngle = -MathConstants<float>::pi * 0.25f;   // light from the upper left
    const Colour creamLight (0xfffaf2dc), creamMid (0xffeadcb6), creamDark (0xffbfa97c);
    auto circle = [c] (float r, Point<float> off = {}) { return Rectangle<float> (r * 2, r * 2).withCentre (c + off); };
    constexpr int sides = 7;
    const float faceStep = MathConstants<float>::twoPi / sides;

    // radius of the softly rounded heptagon at direction a (polygon blended with a circle)
    auto heptRadius = [&] (float r, float a)
    {
        float rel = std::fmod (a - angle, faceStep);
        if (rel < 0) rel += faceStep;
        const float poly = std::cos (faceStep * 0.5f) / std::cos (rel - faceStep * 0.5f);
        return r * (0.72f * poly + 0.28f);
    };
    auto heptPath = [&] (float r)
    {
        Path p;
        const int n = sides * 16;   // (const, not constexpr: MSVC will not read a captured constant at compile time)
        for (int i = 0; i <= n; ++i)
        {
            const float a = (float) i / n * MathConstants<float>::twoPi;
            const auto pt = c.getPointOnCircumference (heptRadius (r, a), a);
            i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
        }
        p.closeSubPath();
        return p;
    };

    if (! s.isEnabled()) g.beginTransparencyLayer (0.45f);

    // Shadow
    for (int i = 0; i < 7; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.065f));
        g.fillEllipse (circle (R + (float) i * 0.9f, { 1.8f, 3.0f }));
    }

    // Skirt
    g.setGradientFill (ColourGradient (creamLight, c.x - R, c.y - R, creamDark, c.x + R, c.y + R, false));
    g.fillEllipse (circle (R));
    g.setGradientFill (ColourGradient (Colours::transparentBlack, c.x, c.y, Colour (0x30503c18), c.x + R, c.y, true));
    g.fillEllipse (circle (R));   // a little age towards the rim
    g.setColour (Colour (0xff5a4a2c).withAlpha (0.7f));
    g.drawEllipse (circle (R), 0.9f);
    {
        // glossy plastic: a bright rim where the skirt catches the light, and a soft sheen across it
        Path rim;
        rim.addCentredArc (c.x, c.y, R - 1.2f, R - 1.2f, 0.0f, lightAngle - 1.1f, lightAngle + 1.1f, true);
        g.setColour (Colours::white.withAlpha (0.70f));
        g.strokePath (rim, PathStrokeType (1.3f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.35f), c.x - R * 0.62f, c.y - R * 0.62f,
                                           Colours::white.withAlpha (0.0f), c.x - R * 0.62f + R * 0.45f, c.y - R * 0.62f, true));
        g.fillEllipse (circle (R));
    }

    // Black position dot on the skirt
    g.setColour (Colour (0xff1a1714));
    g.fillEllipse (Rectangle<float> (3.4f, 3.4f).withCentre (c.getPointOnCircumference (R * 0.905f, angle)));

    // Faceted sides: each of the seven faces is lit by how it faces the light
    const float Ro = R * 0.80f, Ri = R * 0.64f;
    g.setColour (Colours::black.withAlpha (0.30f));
    g.fillPath (heptPath (Ro), AffineTransform::translation (0.8f, 1.6f));
    {
        const int n = sides * 16;
        for (int i = 0; i < n; ++i)
        {
            const float a0 = (float) i / n * MathConstants<float>::twoPi;
            const float a1 = (float) (i + 1) / n * MathConstants<float>::twoPi + 0.02f;   // overlap hides seams
            const float am = 0.5f * (a0 + a1);
            float rel = std::fmod (am - angle, faceStep);
            if (rel < 0) rel += faceStep;
            const float faceNormal = am - rel + faceStep * 0.5f;
            const float lit = 0.5f + 0.5f * (0.75f * std::cos (faceNormal - lightAngle - MathConstants<float>::halfPi)
                                             + 0.25f * std::cos (am - lightAngle - MathConstants<float>::halfPi));
            Path seg;
            seg.startNewSubPath (c.getPointOnCircumference (heptRadius (Ro, a0), a0));
            seg.lineTo (c.getPointOnCircumference (heptRadius (Ro, a1), a1));
            seg.lineTo (c.getPointOnCircumference (heptRadius (Ri, a1), a1));
            seg.lineTo (c.getPointOnCircumference (heptRadius (Ri, a0), a0));
            seg.closeSubPath();
            g.setColour (creamDark.interpolatedWith (creamLight, jlimit (0.0f, 1.0f, lit)));
            g.fillPath (seg);
            const float spec = std::pow (jlimit (0.0f, 1.0f, lit), 8.0f);   // glossy reflection
            if (spec > 0.02f)
            {
                g.setColour (Colours::white.withAlpha (0.75f * spec));
                g.fillPath (seg);
            }
        }
    }
    g.setColour (Colour (0xff5a4a2c).withAlpha (0.6f));
    g.strokePath (heptPath (Ro), PathStrokeType (0.8f));

    // Flat top
    const auto top = heptPath (Ri);
    g.setGradientFill (ColourGradient (creamLight, c.x - Ri, c.y - Ri, creamMid, c.x + Ri, c.y + Ri, false));
    g.fillPath (top);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.22f), c.x - Ri * 0.4f, c.y - Ri * 0.45f,
                                       Colours::white.withAlpha (0.0f), c.x + Ri * 0.2f, c.y + Ri * 0.2f, true));
    g.fillPath (top);
    {
        // crisp window-light reflection on the glossy top
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (top);
        // a soft glow plus a small, sharp hot spot: that contrast is what reads as gloss
        const auto glow = Rectangle<float> (Ri * 1.05f, Ri * 0.70f).withCentre (c.translated (-Ri * 0.28f, -Ri * 0.36f));
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.45f), glow.getCentreX(), glow.getCentreY(),
                                           Colours::white.withAlpha (0.0f), glow.getRight(), glow.getCentreY(), true));
        g.fillEllipse (glow);
        const auto hot = Rectangle<float> (Ri * 0.42f, Ri * 0.22f).withCentre (c.translated (-Ri * 0.36f, -Ri * 0.46f));
        g.setColour (Colours::white.withAlpha (0.92f));
        {
            Path hotSpot;
            hotSpot.addEllipse (hot);
            g.fillPath (hotSpot, AffineTransform::rotation (-0.6f, hot.getCentreX(), hot.getCentreY()));
        }
        g.fillEllipse (Rectangle<float> (Ri * 0.10f, Ri * 0.10f).withCentre (c.translated (-Ri * 0.05f, -Ri * 0.62f)));
        // faint reflected light along the lower right of the top
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), c.x, c.y,
                                           Colours::white.withAlpha (0.18f), c.x + Ri * 0.7f, c.y + Ri * 0.7f, false));
        g.fillPath (top);
    }
    g.setColour (Colour (0xff6a5834).withAlpha (0.45f));
    g.strokePath (top, PathStrokeType (0.6f));
    {
        // bright edge where the top meets the lit faces
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (Rectangle<float> (c.x - Ri * 1.2f, c.y - Ri * 1.2f, Ri * 1.5f, Ri * 1.5f).toNearestInt());
        g.setColour (Colours::white.withAlpha (0.65f));
        g.strokePath (top, PathStrokeType (0.9f));
    }

    // Decades of use: each original knob has yellowed by its own amount, picked up stains, grime in
    // the crevices and a few chips and scratches. All of it turns with the knob.
    {
        Random rng (s.getName().hashCode() * 31 + 7);
        const Colour nicotine (0xff9a7434), grime (0xff3d3018);
        Path whole;
        whole.addEllipse (circle (R));
        g.setColour (nicotine.withAlpha (0.07f + 0.11f * rng.nextFloat()));
        g.fillPath (whole);
        // grime packed into the crevice between skirt and faceted body, and around the top
        g.setColour (grime.withAlpha (0.38f));
        g.strokePath (heptPath (Ro + 0.6f), PathStrokeType (1.5f));
        g.setColour (grime.withAlpha (0.22f));
        g.strokePath (top, PathStrokeType (1.1f));
        // stains: soft brownish blotches
        const int stains = 1 + rng.nextInt (3);
        for (int i = 0; i < stains; ++i)
        {
            const auto o = c.getPointOnCircumference (rng.nextFloat() * R * 0.85f, angle + rng.nextFloat() * MathConstants<float>::twoPi);
            const float r = R * (0.15f + 0.25f * rng.nextFloat());
            g.setGradientFill (ColourGradient (nicotine.withAlpha (0.16f + 0.12f * rng.nextFloat()), o.x, o.y,
                                               nicotine.withAlpha (0.0f), o.x + r, o.y, true));
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (whole);
            g.fillEllipse (Rectangle<float> (r * 2, r * 1.5f).withCentre (o));
        }
        // a chip or two out of the skirt edge
        const int chips = rng.nextInt (3);
        for (int i = 0; i < chips; ++i)
        {
            const float a = angle + rng.nextFloat() * MathConstants<float>::twoPi;
            const float sz = 1.4f + rng.nextFloat() * 1.8f;
            Path chip;
            chip.startNewSubPath (c.getPointOnCircumference (R + 0.6f, a - sz / R));
            chip.lineTo (c.getPointOnCircumference (R - sz * (0.8f + 0.4f * rng.nextFloat()), a + 0.2f * sz / R));
            chip.lineTo (c.getPointOnCircumference (R + 0.6f, a + sz / R));
            chip.closeSubPath();
            g.setColour (Colour (0xffd9c99f));
            g.fillPath (chip);
            g.setColour (grime.withAlpha (0.5f));
            g.strokePath (chip, PathStrokeType (0.4f));
        }
        // scratches across the top and skirt
        for (int i = 0; i < 4 + rng.nextInt (4); ++i)
        {
            const auto p0 = c.getPointOnCircumference (rng.nextFloat() * R * 0.9f, angle + rng.nextFloat() * MathConstants<float>::twoPi);
            const auto p1 = p0.getPointOnCircumference (2.0f + rng.nextFloat() * R * 0.5f, rng.nextFloat() * MathConstants<float>::twoPi);
            g.setColour ((rng.nextBool() ? grime.withAlpha (0.22f) : Colours::white.withAlpha (0.3f)));
            g.drawLine ({ p0, p1 }, 0.4f);
        }
    }

    // Black indicator line on the top, its paint worn thin in places
    Path line;
    line.startNewSubPath (c.getPointOnCircumference (Ri * 0.30f, angle));
    line.lineTo (c.getPointOnCircumference (Ri * 0.88f, angle));
    g.setColour (Colour (0xff1a1714));
    g.strokePath (line, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    {
        Random rng (s.getName().hashCode() + 3);
        for (int i = 0; i < 5; ++i)
        {
            const auto pt = c.getPointOnCircumference (Ri * (0.32f + 0.55f * rng.nextFloat()), angle);
            g.setColour (creamMid.withAlpha (0.35f + 0.3f * rng.nextFloat()));
            g.fillEllipse (Rectangle<float> (1.2f, 1.0f).withCentre (pt.translated (rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f)));
        }
    }

    if (! s.isEnabled()) g.endTransparencyLayer();
}


//==============================================================================
//==============================================================================
namespace
{
    // Draws everything that is "printed" on the plate into an image, so it can be worn down
    void drawPrint (juce::Graphics& g, const std::vector<std::pair<juce::Rectangle<int>, juce::Slider*>>& knobRects,
                    const std::vector<juce::String>& knobNames, const std::vector<juce::StringArray>& stepLabels,
                    const std::vector<int>& steps)
    {
        using namespace juce;
        g.setColour (Palette::cream);

        for (size_t i = 0; i < knobRects.size(); ++i)
        {
            auto [r, s] = knobRects[i];
            const auto c = r.toFloat().getCentre();
            const float R = (float) r.getWidth() * 0.5f * 0.80f;
            const auto rp = s->getRotaryParameters();
            const int n = steps[i] > 1 ? steps[i] : 11;

            for (int t = 0; t < n; ++t)
            {
                const float a = rp.startAngleRadians + (float) t / (float) (n - 1) * (rp.endAngleRadians - rp.startAngleRadians);
                const bool major = (t == 0 || t == n - 1 || (steps[i] <= 1 && t == n / 2));
                g.drawLine ({ c.getPointOnCircumference (R + 4.0f, a), c.getPointOnCircumference (R + (major ? 10.5f : 8.0f), a) },
                            major ? 1.9f : 1.3f);
            }

            if (const int nl = stepLabels[i].size(); nl >= 2)
            {
                g.setFont (KintsugiFonts::serif (nl >= 4 ? 8.5f : 9.5f).withExtraKerningFactor (0.06f));
                for (int e = 0; e < nl; ++e)
                {
                    const float a = rp.startAngleRadians + (float) e / (float) (nl - 1) * (rp.endAngleRadians - rp.startAngleRadians);
                    if (nl < 4)
                    {
                        const auto pt = c.getPointOnCircumference (R + 19.0f, a);
                        g.drawFittedText (stepLabels[i][e], Rectangle<float> (58, 13).withCentre (pt).toNearestInt(), Justification::centred, 1, 0.7f);
                        continue;
                    }
                    // (four or more: each label reads away from the knob from its tick, so neighbours never overlap)
                    const auto pt = c.getPointOnCircumference (R + 14.0f, a);
                    const bool left = pt.x < c.x - 1.0f;
                    const Rectangle<float> box (left ? pt.x - 70.0f : pt.x, pt.y - 6.5f, 70.0f, 13.0f);
                    g.drawFittedText (stepLabels[i][e], box.toNearestInt(), left ? Justification::centredRight : Justification::centredLeft, 1, 0.8f);
                }
            }

            g.setFont (KintsugiFonts::serif (11.5f).withExtraKerningFactor (0.08f));
            g.drawFittedText (knobNames[i].toUpperCase(), Rectangle<int> (r.getCentreX() - 55, r.getBottom() + 1, 110, 16),
                              Justification::centred, 1, 0.72f);   // never wider than its column, even with larger writing
        }
    }

    void wearPrint (juce::Image& img, int seed, float strength)
    {
        juce::Random rng (seed);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < bd.height; ++y)
            for (int x = 0; x < bd.width; ++x)
            {
                auto px = bd.getPixelColour (x, y);
                if (px.getAlpha() == 0) continue;
                float f = 1.0f - strength * 0.35f * rng.nextFloat();
                // soft, irregular worn-off patches (value noise, so no blocky squares)
                const float b = 0.65f * valueNoise ((float) x * 0.11f, (float) y * 0.11f, seed)
                              + 0.35f * valueNoise ((float) x * 0.37f, (float) y * 0.37f, seed + 1);
                if (b < 0.16f * strength) f *= 0.25f;
                else if (b < 0.24f * strength) f *= 0.65f;
                bd.setPixelColour (x, y, px.withMultipliedAlpha (f));
            }
    }
}


void ArtifactsEditor::PlateArea::paint (juce::Graphics& g)
{
    if (image != nullptr)
        g.drawImage (*image, getLocalBounds().toFloat());
}

void ArtifactsEditor::paintOverChildren (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale (uiScale));
    // The wooden frame casts a soft shadow onto the plate's top and left edges
    using namespace juce;
    const auto p = plateArea.getBounds().toFloat();
    for (int i = 0; i < 7; ++i)
    {
        const float a = 0.22f * (1.0f - (float) i / 7.0f);
        g.setColour (Colours::black.withAlpha (a));
        g.fillRect (p.getX(), p.getY() + (float) i, p.getWidth(), 1.0f);
        g.fillRect (p.getX() + (float) i, p.getY(), 1.0f, p.getHeight());
    }
    g.setColour (Colours::black.withAlpha (0.12f));
    g.fillRect (p.getX(), p.getBottom() - 1.0f, p.getWidth(), 1.0f);
    g.fillRect (p.getRight() - 1.0f, p.getY(), 1.0f, p.getHeight());
}

namespace
{
    // Satin-finished cherry at a point; 'across' runs across the grain, 'along' runs with it.
    // Fine, straight, dense grain with long streaks and only a gentle colour drift.
    juce::Colour cherry (float across, float along, int seed)
    {
        using namespace juce;
        const float warp   = 6.0f * fbm (across * 0.004f, along * 0.0008f, seed);           // grain is nearly straight
        const float coarse = fbm ((across + warp) * 0.045f, along * 0.0009f, seed + 1);     // wide light/dark streaks
        const float lines  = fbm ((across + warp) * 0.42f, along * 0.0045f, seed + 2);      // dense fine grain
        const float drift  = fbm (across * 0.006f, along * 0.0005f, seed + 3);              // slow colour change along the board
        const float pores  = valueNoise (across * 2.2f, along * 0.13f, seed + 4);
        float t = 0.52f + 0.30f * (coarse - 0.5f) + 0.30f * (lines - 0.5f) + 0.18f * (drift - 0.5f);
        if (pores > 0.9f) t -= 0.10f * (pores - 0.9f) / 0.1f;
        t = jlimit (0.0f, 1.0f, t);
        const Colour dark (0xff2a170d), mid (0xff482a1a), light (0xff66412b);
        return t < 0.5f ? dark.interpolatedWith (mid, t * 2.0f) : mid.interpolatedWith (light, (t - 0.5f) * 2.0f);
    }
}

void ArtifactsEditor::renderHousingCherry()
{
    using namespace juce;
    using namespace Layout;
    const float scale = 2.0f;
    const int tw = W + 2 * sideW, th = H + 2 * railH;
    const int iw = (int) (tw * scale), ih = (int) (th * scale);
    housing = Image (Image::RGB, iw, ih, true);

    const float sx = sideW * scale, ry = railH * scale;
    constexpr float chamferStart = 0.80f;   // last 20 % of each piece is the inner chamfer down to the plate

    {
        Image::BitmapData bd (housing, Image::BitmapData::writeOnly);
        for (int y = 0; y < ih; ++y)
            for (int x = 0; x < iw; ++x)
            {
                // distance into each of the four frame pieces (0 = outer edge, 1 = plate edge)
                const float dl = (float) x / sx, dr = (float) (iw - 1 - x) / sx;
                const float dt = (float) y / ry, db = (float) (ih - 1 - y) / ry;
                const float d = jmin (jmin (dl, dr), jmin (dt, db));
                if (d >= 1.0f) continue;

                // the smallest distance decides the piece -> clean 45-degree mitres
                int piece; // 0 left, 1 right, 2 top, 3 bottom
                if (d == dl) piece = 0; else if (d == dr) piece = 1; else if (d == dt) piece = 2; else piece = 3;

                const bool vertical = piece < 2;
                Colour c = vertical ? cherry ((float) x + piece * 1500.0f, (float) y, 31 + piece)
                                    : cherry ((float) y + piece * 1500.0f, (float) x, 31 + piece);

                // flat satin face, lit evenly from the upper left
                const float faceLight[]    = { 1.00f, 0.95f, 1.03f, 0.93f };
                // the inner chamfer faces the plate: bottom and right chamfers face the light, top and left face away
                const float chamferLight[] = { 0.80f, 1.12f, 0.76f, 1.16f };
                float shade = d < chamferStart ? faceLight[piece] : chamferLight[piece];

                // softly eased outer edge
                shade *= 0.86f + 0.14f * jlimit (0.0f, 1.0f, d / 0.06f);
                // faint satin sheen across the face
                if (d < chamferStart)
                    shade *= 1.0f + 0.035f * std::sin (d / chamferStart * MathConstants<float>::pi);

                bd.setPixelColour (x, y, Colour::fromFloatRGBA (jmin (1.0f, c.getFloatRed() * shade),
                                                                jmin (1.0f, c.getFloatGreen() * shade),
                                                                jmin (1.0f, c.getFloatBlue() * shade), 1.0f));
            }
    }

    Graphics g (housing);
    g.addTransform (AffineTransform::scale (scale));

    const Rectangle<float> pr ((float) sideW, (float) railH, (float) W, (float) H);
    const Rectangle<float> outer (0, 0, (float) tw, (float) th);

    // Crease where the flat face turns into the chamfer
    const auto creaseRect = outer.getProportion (Rectangle<float> (0, 0, 1, 1))
                                 .withTrimmedLeft  ((float) sideW * chamferStart).withTrimmedRight  ((float) sideW * chamferStart)
                                 .withTrimmedTop   ((float) railH * chamferStart).withTrimmedBottom ((float) railH * chamferStart);
    g.setColour (Colour (0xff3a1608).withAlpha (0.35f));
    g.drawRect (creaseRect, 0.8f);

    // Mitre joints: fine lines from each outer corner to the plate corner
    for (auto [o, i] : { std::pair { outer.getTopLeft(), pr.getTopLeft() }, std::pair { outer.getTopRight(), pr.getTopRight() },
                         std::pair { outer.getBottomLeft(), pr.getBottomLeft() }, std::pair { outer.getBottomRight(), pr.getBottomRight() } })
    {
        g.setColour (Colour (0xff3a1608).withAlpha (0.45f));
        g.drawLine ({ o, i }, 0.7f);
    }

    // Outer edge and the dark seam where the wood meets the plate
    g.setColour (Colour (0xff2a1006).withAlpha (0.7f));
    g.drawRect (outer, 1.2f);
    g.setColour (Colour (0xff0d0603));
    g.drawRect (pr.expanded (1.2f), 1.8f);
}

namespace
{
    // Cellular noise: distance to the nearest of a scatter of points (pebble grain, hammered dimples)
    float worley (float x, float y, int seed)
    {
        const int xi = (int) std::floor (x), yi = (int) std::floor (y);
        float best = 9.0f;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int cx = xi + dx, cy = yi + dy;
                uint32_t h = (uint32_t) (cx * 374761393 + cy * 668265263 + seed * 1442695041);
                h = (h ^ (h >> 13)) * 1274126177u;
                h ^= h >> 16;
                const float px = (float) cx + (float) (h & 0xffff) / 65536.0f;
                const float py = (float) cy + (float) ((h >> 16) & 0xffff) / 65536.0f;
                best = std::min (best, (px - x) * (px - x) + (py - y) * (py - y));
            }
        return std::sqrt (best);
    }

    juce::Colour woodAt (float across, float along, int seed, juce::Colour dark, juce::Colour mid, juce::Colour light, float figure)
    {
        using namespace juce;
        const float warp   = (6.0f + 30.0f * figure) * fbm (across * 0.004f, along * 0.0012f, seed);
        const float coarse = fbm ((across + warp) * 0.04f, along * 0.0011f, seed + 1);
        const float lines  = fbm ((across + warp) * 0.40f, along * 0.005f, seed + 2);
        const float drift  = fbm (across * 0.006f, along * 0.0006f, seed + 3);
        const float pores  = valueNoise (across * 2.4f, along * 0.12f, seed + 4);
        float t = 0.50f + 0.34f * (coarse - 0.5f) + 0.28f * (lines - 0.5f) + 0.2f * (drift - 0.5f);
        if (pores > 0.88f) t -= 0.14f * (pores - 0.88f) / 0.12f;
        t = jlimit (0.0f, 1.0f, t);
        return t < 0.5f ? dark.interpolatedWith (mid, t * 2.0f) : mid.interpolatedWith (light, (t - 0.5f) * 2.0f);
    }

    // Height of a frame's cross-section at a (0 = outer edge, 1 = where it meets the plate)
    float caseProfile (int style, bool cheek, float a)
    {
        auto roundOver = [] (float x, float r) { const float u = 1.0f - x / r; return r * std::sqrt (std::max (0.0f, 1.0f - u * u)); };
        auto smooth = [] (float e0, float e1, float x) { const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0)); return t * t * (3.0f - 2.0f * t); };
        switch (style)
        {
            case 1:   // walnut: rounded outer edge, flat, a fine bead, then a cove down to the plate
            {
                float h = a < 0.22f ? roundOver (a, 0.22f) : 0.22f;
                h += 0.025f * std::exp (-std::pow ((a - 0.72f) / 0.025f, 2.0f));
                h -= 0.15f * smooth (0.78f, 1.0f, a);
                return h;
            }
            case 2:
                if (cheek)   // teak cheek: generously rounded both sides
                    return 0.30f * std::pow (std::max (0.0f, 1.0f - std::pow (2.0f * a - 1.0f, 2.0f)), 0.35f);
                return a < 0.10f ? roundOver (a, 0.10f) : 0.10f - 0.08f * smooth (0.93f, 1.0f, a);   // steel rail
            case 3:   // tolex: big soft roundover, flat, then the piping cord
            {
                float h = a < 0.34f ? roundOver (a, 0.34f) : 0.34f;
                const float pc = 0.90f, pr = 0.055f;
                if (std::abs (a - pc) < pr)
                    h += 0.06f * std::sqrt (1.0f - std::pow ((a - pc) / pr, 2.0f));
                if (a > pc + pr) h -= 0.05f;
                return h;
            }
            default:  // hammertone steel: folded sheet with a tight outer radius and a sharp fold down to the plate
                return (a < 0.12f ? roundOver (a, 0.12f) : 0.12f) - 0.10f * smooth (0.90f, 0.97f, a);
        }
    }
}

void ArtifactsEditor::renderHousing()
{
    if (caseStyle == 0) renderHousingCherry();
    else if (caseStyle == 5) renderHousingCeramic();
    else renderHousingStyled (caseStyle);
}

// The case around the plate, for any size: tw x th points, the plate at 'pr' inside it (the frame may be wider on one side)
juce::Image buildHousingImage (int style, int tw, int th, juce::Rectangle<float> pr, float scale, bool screws = true)
{
    using namespace juce;
    const int iw = (int) (tw * scale), ih = (int) (th * scale);
    Image housing (Image::RGB, iw, ih, true);
    const float sxL = pr.getX() * scale, sxR = ((float) tw - pr.getRight()) * scale;
    const float ryT = pr.getY() * scale, ryB = ((float) th - pr.getBottom()) * scale;
    const float sx = sxL, ry = ryT;
    const int sideW = (int) pr.getX(), railH = (int) pr.getY();

    // light from the upper left and a little in front, as for every part of the panel
    const float Lx = -0.48f, Ly = -0.56f, Lz = 0.68f;
    const float hx = Lx, hy = Ly, hz = Lz + 1.0f, hl = std::sqrt (hx * hx + hy * hy + hz * hz);

    {
        Image::BitmapData bd (housing, Image::BitmapData::writeOnly);
        for (int y = 0; y < ih; ++y)
            for (int x = 0; x < iw; ++x)
            {
                const float dl = (float) x / sxL, dr = (float) (iw - 1 - x) / sxR;
                const float dt = (float) y / ryT, db = (float) (ih - 1 - y) / ryB;
                const float d = jmin (jmin (dl, dr), jmin (dt, db));
                if (d >= 1.0f) continue;

                int piece;   // 0 left, 1 right, 2 top, 3 bottom
                if (style == 2 && (dl < 1.0f || dr < 1.0f)) piece = dl < dr ? 0 : 1;   // the cheeks run full height
                else if (d == dl) piece = 0; else if (d == dr) piece = 1; else if (d == dt) piece = 2; else piece = 3;
                const float a = piece == 0 ? dl : piece == 1 ? dr : piece == 2 ? dt : db;
                const bool cheek = style == 2 && piece < 2;
                const float dirX = piece == 0 ? 1.0f : piece == 1 ? -1.0f : 0.0f;
                const float dirY = piece == 2 ? 1.0f : piece == 3 ? -1.0f : 0.0f;
                const float width = piece == 0 ? sxL : piece == 1 ? sxR : piece == 2 ? ryT : ryB; (void) width; (void) sx; (void) ry;

                // surface normal from the profile's slope (in pixels of height per pixel across)
                const float da = 0.004f;
                const float slope = (caseProfile (style, cheek, jmin (1.0f, a + da)) - caseProfile (style, cheek, jmax (0.0f, a - da))) / (2.0f * da);
                float nx = -slope * dirX, ny = -slope * dirY;

                // material colour, texture bumps, sheen
                Colour base;
                float specStrength = 0.06f, shininess = 8.0f;
                const float fx = (float) x, fy = (float) y;
                const bool vertical = piece < 2;
                if (style == 1)
                {
                    base = vertical ? woodAt (fx + piece * 1500.0f, fy, 41 + piece, Colour (0xff1c110a), Colour (0xff3b2415), Colour (0xff6b4a2e), 0.6f)
                                    : woodAt (fy + piece * 1500.0f, fx, 41 + piece, Colour (0xff1c110a), Colour (0xff3b2415), Colour (0xff6b4a2e), 0.6f);
                    specStrength = 0.10f; shininess = 10.0f;
                }
                else if (style == 2)
                {
                    if (cheek)
                    {
                        base = woodAt (fx + piece * 1500.0f, fy, 51 + piece, Colour (0xff4a2d14), Colour (0xff7d4f26), Colour (0xffae7a42), 0.25f);
                        specStrength = 0.07f; shininess = 9.0f;
                    }
                    else
                    {
                        const float grain = valueNoise (fx * 0.9f, fy * 0.9f, 61) - 0.5f;
                        base = Colour (0xff17181a).interpolatedWith (Colour (0xff222325), grain + 0.5f);
                        nx += 0.06f * grain; ny += 0.06f * (valueNoise (fx * 0.9f + 7.0f, fy * 0.9f, 62) - 0.5f);
                        specStrength = 0.10f; shininess = 14.0f;
                    }
                }
                else if (style == 3)
                {
                    const float pc = 0.90f, pr = 0.055f;
                    if (std::abs (a - pc) < pr)
                    {
                        base = Colour (0xffe6d7b0);   // cream piping, like the knobs
                        specStrength = 0.18f; shininess = 16.0f;
                    }
                    else if (a > pc + pr) base = Colour (0xff0b0a09);
                    else
                    {
                        // pebble grain: small domes, each catching the light on its upper left
                        const float f = 0.38f;
                        const float hC = worley (fx * f, fy * f, 71), hX = worley ((fx + 1.0f) * f, fy * f, 71), hY = worley (fx * f, (fy + 1.0f) * f, 71);
                        nx += jlimit (-0.6f, 0.6f, (hX - hC) * 1.0f); ny += jlimit (-0.6f, 0.6f, (hY - hC) * 1.0f);
                        base = Colour (0xff141210).interpolatedWith (Colour (0xff2c2824), jlimit (0.0f, 1.0f, 1.0f - hC));
                        specStrength = 0.16f; shininess = 11.0f;
                    }
                }
                else
                {
                    // hammertone: shallow hammered dimples under a metallic grey-green paint
                    const float f = 0.075f;
                    const float hC = worley (fx * f, fy * f, 81), hX = worley ((fx + 1.0f) * f, fy * f, 81), hY = worley (fx * f, (fy + 1.0f) * f, 81);
                    nx -= jlimit (-0.5f, 0.5f, (hX - hC) * 1.2f); ny -= jlimit (-0.5f, 0.5f, (hY - hC) * 1.2f);
                    const float flake = valueNoise (fx * 1.7f, fy * 1.7f, 82);
                    base = Colour (0xff2c3532).interpolatedWith (Colour (0xff3e4945), flake);
                    specStrength = 0.24f + 0.12f * (flake > 0.85f ? 1.0f : 0.0f); shininess = 22.0f;
                    if (a < 0.05f) base = base.interpolatedWith (Colour (0xff9aa09c), 0.35f * (1.0f - a / 0.05f));   // edges worn to bright steel
                }

                const float nl = std::sqrt (nx * nx + ny * ny + 1.0f);
                const float ndl = jmax (0.0f, (nx * Lx + ny * Ly + Lz) / nl);
                const float shade = 0.42f + 0.58f * ndl / Lz;
                const float ndh = jmax (0.0f, (nx * hx + ny * hy + hz) / (nl * hl));
                const float spec = specStrength * std::pow (ndh, shininess);

                // a little edge wear on the outer corners of the frame
                const float r = jlimit (0.0f, 1.0f, base.getFloatRed() * shade + spec);
                const float gg = jlimit (0.0f, 1.0f, base.getFloatGreen() * shade + spec * 0.97f);
                const float b = jlimit (0.0f, 1.0f, base.getFloatBlue() * shade + spec * 0.9f);
                bd.setPixelColour (x, y, Colour::fromFloatRGBA (r, gg, b, 1.0f));
            }
    }

    Graphics g (housing);
    g.addTransform (AffineTransform::scale (scale));
    const Rectangle<float> outer (0, 0, (float) tw, (float) th);

    if (style == 1)
    {
        // fine mitre joints
        for (auto [o, i] : { std::pair { outer.getTopLeft(), pr.getTopLeft() }, std::pair { outer.getTopRight(), pr.getTopRight() },
                             std::pair { outer.getBottomLeft(), pr.getBottomLeft() }, std::pair { outer.getBottomRight(), pr.getBottomRight() } })
        {
            g.setColour (Colour (0xff120a05).withAlpha (0.55f));
            g.drawLine ({ o, i }, 0.6f);
        }
    }
    else if (style == 2)
    {
        // joints between rails and cheeks, and the screws holding the rails
        for (float xj : { (float) sideW, (float) (tw - sideW) })
        {
            g.setColour (Colour (0xff050505).withAlpha (0.8f));
            g.drawLine (xj, 0.0f, xj, (float) railH, 0.9f);
            g.drawLine (xj, (float) (th - railH), xj, (float) th, 0.9f);
        }
        for (float yc : { (float) railH * 0.5f, (float) th - (float) railH * 0.5f })
            for (float xc : { (float) sideW + 30.0f, (float) tw * 0.5f, (float) (tw - sideW) - 30.0f })
            {
                const Point<float> c (xc, yc);
                g.setColour (Colours::black.withAlpha (0.5f));
                g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (c.translated (0.4f, 0.7f)));
                g.setGradientFill (ColourGradient (Colour (0xffd9dad6), c.x - 3, c.y - 3, Colour (0xff4b4d4a), c.x + 4, c.y + 4, false));
                g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (c));
                g.setColour (Colour (0xff222222));
                g.drawLine ({ c.translated (-2.6f, 0.0f), c.translated (2.6f, 0.0f) }, 1.0f);
                g.drawLine ({ c.translated (0.0f, -2.6f), c.translated (0.0f, 2.6f) }, 1.0f);
            }
    }
    else if (style == 3)
    {
        // chrome corner protectors, riveted
        for (int k = 0; k < 4; ++k)
        {
            const bool right = k == 1 || k == 3, bottom = k >= 2;
            const float s = 38.0f;
            Path cap;
            cap.startNewSubPath (0, 0);
            cap.lineTo (s, 0);
            cap.quadraticTo (s * 0.92f, s * 0.42f, s * 0.42f, s * 0.42f);
            cap.quadraticTo (s * 0.42f, s * 0.92f, 0, s);
            cap.closeSubPath();
            const auto xf = AffineTransform::scale (right ? -1.0f : 1.0f, bottom ? -1.0f : 1.0f)
                                .translated (right ? (float) tw : 0.0f, bottom ? (float) th : 0.0f);
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillPath (cap, xf.translated (1.2f, 2.0f));
            const auto cb = cap.getBounds().transformedBy (xf);
            g.setGradientFill (ColourGradient (Colour (0xfff4f5f2), cb.getX(), cb.getY(), Colour (0xff3d3f3c), cb.getRight(), cb.getBottom(), false));
            g.fillPath (cap, xf);
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.55f), cb.getCentreX() - 6, cb.getCentreY() - 8,
                                               Colours::white.withAlpha (0.0f), cb.getCentreX() + 4, cb.getCentreY() + 2, false));
            g.fillPath (cap, xf);
            g.setColour (Colour (0xff1e1f1d).withAlpha (0.8f));
            g.strokePath (cap, PathStrokeType (0.7f), xf);
            for (auto rp : { Point<float> (s * 0.22f, s * 0.22f), Point<float> (s * 0.66f, s * 0.13f), Point<float> (s * 0.13f, s * 0.66f) })
            {
                const auto c = rp.transformedBy (xf);
                g.setGradientFill (ColourGradient (Colours::white, c.x - 1.5f, c.y - 1.5f, Colour (0xff505250), c.x + 2.0f, c.y + 2.0f, false));
                g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (c));
            }
        }
    }
    else if (screws)
    {
        // hammertone: four screws in the corners of the folded frame
        const float sL = pr.getX(), sR = (float) tw - pr.getRight(), rT = pr.getY(), rB = (float) th - pr.getBottom();
        for (auto c : { Point<float> (sL * 0.45f, rT * 0.45f), Point<float> ((float) tw - sR * 0.45f, rT * 0.45f),
                        Point<float> (sL * 0.45f, (float) th - rB * 0.45f), Point<float> ((float) tw - sR * 0.45f, (float) th - rB * 0.45f) })
        {
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (c.translated (0.5f, 0.8f)));
            g.setGradientFill (ColourGradient (Colour (0xffe2e3df), c.x - 4, c.y - 4, Colour (0xff4c4e4a), c.x + 4, c.y + 4, false));
            g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (c));
            g.setColour (Colour (0xff222222));
            g.drawLine ({ c.translated (-3.0f, 0.0f), c.translated (3.0f, 0.0f) }, 1.1f);
            g.drawLine ({ c.translated (0.0f, -3.0f), c.translated (0.0f, 3.0f) }, 1.1f);
        }
    }

    // the dark seam where the case meets the plate
    g.setColour (Colour (0xff070605));
    g.drawRect (pr.expanded (1.2f), 1.8f);
    return housing;
}

void ArtifactsEditor::renderHousingStyled (int style)
{
    using namespace Layout;
    housing = buildHousingImage (style, W + 2 * sideW, H + 2 * railH, { (float) sideW, (float) railH, (float) W, (float) H }, 2.0f);
}

void ArtifactsEditor::renderHousingCeramic()
{
    // A glazed stoneware case, cast in one piece with soft corners. It broke, and was mended
    // the kintsugi way: the fractures filled with gold, one lost corner chip rebuilt in solid gold.
    using namespace juce;
    using namespace Layout;
    const float scale = 2.0f;
    const int tw = W + 2 * sideW, th = H + 2 * railH;
    const int iw = (int) (tw * scale), ih = (int) (th * scale);
    housing = Image (Image::RGB, iw, ih, true);
    const float fw = (float) sideW * scale;              // frame width in pixels
    const float rc = 22.0f * scale;                      // outer corner radius
    const float cx = iw * 0.5f, cy = ih * 0.5f, hx = iw * 0.5f, hy = ih * 0.5f;
    const float Lx = -0.48f, Ly = -0.56f, Lz = 0.68f;
    const float Hx = Lx, Hy = Ly, Hz = Lz + 1.0f, Hl = std::sqrt (Hx * Hx + Hy * Hy + Hz * Hz);

    auto profile = [] (float a)
    {
        // thick, softly rounded body; the glaze dips into a shallow cove where it meets the plate
        const float r = 0.42f;
        const float u = 1.0f - jmin (a, r) / r;
        float h = r * std::sqrt (jmax (0.0f, 1.0f - u * u));
        const float t = jlimit (0.0f, 1.0f, (a - 0.82f) / 0.18f);
        return h - 0.12f * t * t * (3.0f - 2.0f * t);
    };

    {
        Image::BitmapData bd (housing, Image::BitmapData::writeOnly);
        for (int y = 0; y < ih; ++y)
            for (int x = 0; x < iw; ++x)
            {
                // distance in from the outer rounded rectangle, and the inward direction
                const float px = (float) x + 0.5f - cx, py = (float) y + 0.5f - cy;
                const float qx = std::abs (px) - (hx - rc), qy = std::abs (py) - (hy - rc);
                float dist, dx, dy;
                if (qx > 0.0f && qy > 0.0f)
                {
                    const float l = std::sqrt (qx * qx + qy * qy);
                    dist = rc - l;
                    dx = -(qx / jmax (0.001f, l)) * (px < 0 ? -1.0f : 1.0f);
                    dy = -(qy / jmax (0.001f, l)) * (py < 0 ? -1.0f : 1.0f);
                }
                else if (qx > qy) { dist = rc - qx; dx = px < 0 ? 1.0f : -1.0f; dy = 0.0f; }
                else              { dist = rc - qy; dx = 0.0f; dy = py < 0 ? 1.0f : -1.0f; }

                if (dist < 0.0f) { bd.setPixelColour (x, y, Colour (0xff0e0f10)); continue; }   // outside the rounded corner
                // inside the plate opening?
                if (std::abs (px) < hx - fw && std::abs (py) < hy - fw) continue;
                const float a = jlimit (0.0f, 1.0f, dist / fw);

                const float da = 0.004f;
                const float slope = (profile (jmin (1.0f, a + da)) - profile (jmax (0.0f, a - da))) / (2.0f * da);
                float nx = -slope * dx, ny = -slope * dy;
                // the glaze is never perfectly flat: a gentle, slow ripple
                nx += 0.05f * (fbm ((float) x * 0.02f, (float) y * 0.02f, 91) - 0.5f);
                ny += 0.05f * (fbm ((float) x * 0.02f + 9.0f, (float) y * 0.02f, 92) - 0.5f);

                // speckled blue-grey stoneware glaze; it pools darker in the cove and breaks pale over the edges
                // deep green-blue stoneware: layered mottling like stone, fine mineral grain, speckles
                const float fxp = (float) x, fyp = (float) y;
                const float broad = fbm (fxp * 0.006f, fyp * 0.006f, 93);
                const float mottle = fbm (fxp * 0.035f, fyp * 0.035f, 95);
                const float grain = valueNoise (fxp * 0.9f, fyp * 0.9f, 96);
                const float vein = std::abs (fbm (fxp * 0.012f + 30.0f, fyp * 0.02f, 97) - 0.5f);
                float tone = 0.45f * broad + 0.35f * mottle + 0.12f * grain;
                Colour base = Colour (0xff061214).interpolatedWith (Colour (0xff17323a), jlimit (0.0f, 1.0f, tone));
                base = base.interpolatedWith (Colour (0xff22393d), 0.25f * jlimit (0.0f, 1.0f, 1.0f - vein * 8.0f));   // soft cloudy depth, no hard lines
                const float pool = jlimit (0.0f, 1.0f, (a - 0.80f) / 0.2f);
                base = base.interpolatedWith (Colour (0xff030a0b), 0.55f * pool);
                const float brk = jlimit (0.0f, 1.0f, (std::abs (slope) - 0.6f) * 0.5f) * (a < 0.5f ? 1.0f : 0.0f);
                base = base.interpolatedWith (Colour (0xff6b6a5c), 0.35f * brk);   // the clay body shows faintly through thin glaze
                const float sp = valueNoise (fxp * 0.55f, fyp * 0.55f, 94);
                if (sp > 0.965f) base = base.interpolatedWith (Colour (0xff060c0c), 0.45f);         // sparse, soft iron speckles
                else if (sp < 0.02f) base = base.interpolatedWith (Colour (0xff5f7b78), 0.3f);     // the odd pale fleck
                // rough, stony surface: fine grit plus a coarser pitted texture
                const float pit = fbm (fxp * 0.18f, fyp * 0.18f, 99);
                nx += 0.22f * (grain - 0.5f) + 0.35f * (fbm (fxp * 0.18f + 0.6f, fyp * 0.18f, 99) - pit);
                ny += 0.22f * (valueNoise (fxp * 0.9f + 3.0f, fyp * 0.9f, 98) - 0.5f) + 0.35f * (fbm (fxp * 0.18f, fyp * 0.18f + 0.6f, 99) - pit);
                if (valueNoise (fxp * 0.3f, fyp * 0.3f, 100) > 0.94f) base = base.darker (0.5f);   // tiny pinholes in the glaze

                const float nl = std::sqrt (nx * nx + ny * ny + 1.0f);
                const float ndl = jmax (0.0f, (nx * Lx + ny * Ly + Lz) / nl);
                const float shade = 0.45f + 0.55f * ndl / Lz;
                const float ndh = jmax (0.0f, (nx * Hx + ny * Hy + Hz) / (nl * Hl));
                const float spec = 0.18f * std::pow (ndh, 30.0f) + 0.05f * std::pow (ndh, 4.0f);   // a rougher, more matte glaze
                bd.setPixelColour (x, y, Colour::fromFloatRGBA (jlimit (0.0f, 1.0f, base.getFloatRed() * shade + spec),
                                                                jlimit (0.0f, 1.0f, base.getFloatGreen() * shade + spec),
                                                                jlimit (0.0f, 1.0f, base.getFloatBlue() * shade + spec * 0.95f), 1.0f));
            }
    }

    Graphics g (housing);
    g.addTransform (AffineTransform::scale (scale));
    const float W_ = (float) tw, H_ = (float) th, f = (float) sideW;
    const Rectangle<float> pr (f, (float) railH, (float) W, (float) H);

    // clip all gold work to the frame itself
    Path frame;
    frame.addRoundedRectangle (0, 0, W_, H_, 22.0f);
    Path hole;
    hole.addRectangle (pr);
    frame.addPath (hole);
    frame.setUsingNonZeroWinding (false);
    {
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (frame);

    const Colour goldLite (0xfff1d98f), gold (0xffd1a94e), goldDark (0xff8a6526);
    // A real ceramic repair: the gold is never even. It thickens where small chips came away, thins to
    // almost nothing in places, and its edges are ragged, each side on its own. Hairlines taper out.
    auto seam = [&] (std::vector<Point<float>> pts, float width, int seed, bool taperEnd = false)
    {
        std::vector<Point<float>> c;
        for (size_t i = 0; i + 1 < pts.size(); ++i)
        {
            const float l = pts[i].getDistanceFrom (pts[i + 1]);
            const int n = jmax (2, (int) (l * 2.0f));
            for (int k = 0; k < n; ++k) c.push_back (pts[i] + (pts[i + 1] - pts[i]) * ((float) k / (float) n));
        }
        c.push_back (pts.back());
        std::vector<Point<float>> L (c.size()), R (c.size());
        float dist = 0.0f, total = 0.0f;
        for (size_t i = 1; i < c.size(); ++i) total += c[i].getDistanceFrom (c[i - 1]);
        for (size_t i = 0; i < c.size(); ++i)
        {
            if (i > 0) dist += c[i].getDistanceFrom (c[i - 1]);
            const auto d = c[jmin (i + 2, c.size() - 1)] - c[i >= 2 ? i - 2 : 0];
            const float dl = jmax (0.001f, d.getDistanceFromOrigin());
            const Point<float> n (-d.y / dl, d.x / dl);
            float w = width * (0.35f + 1.1f * fbm (dist * 0.05f, 0.5f, seed));       // thick and thin
            if (taperEnd) w *= jlimit (0.15f, 1.0f, (total - dist) / 30.0f);
            const float chipL = jmax (0.0f, valueNoise (dist * 0.09f, 1.5f, seed + 3) - 0.7f) * width * 3.5f;   // filled chips,
            const float chipR = jmax (0.0f, valueNoise (dist * 0.09f, 2.5f, seed + 4) - 0.7f) * width * 3.5f;   // one side at a time
            const float rl = (valueNoise (dist * 0.8f, 3.5f, seed + 5) - 0.5f) * 0.9f;                         // ragged edges
            const float rr = (valueNoise (dist * 0.8f, 4.5f, seed + 6) - 0.5f) * 0.9f;
            L[i] = c[i] + n * jmax (0.15f, w * 0.5f + chipL + rl);
            R[i] = c[i] - n * jmax (0.15f, w * 0.5f + chipR + rr);
        }
        Path p;
        p.startNewSubPath (L.front());
        for (auto& q : L) p.lineTo (q);
        for (auto it = R.rbegin(); it != R.rend(); ++it) p.lineTo (*it);
        p.closeSubPath();
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillPath (p, AffineTransform::translation (0.45f, 0.75f));
        const auto b = p.getBounds();
        g.setGradientFill (ColourGradient (goldLite, b.getX(), b.getY(), goldDark, b.getRight(), b.getBottom(), false));
        g.fillPath (p);
        {
            // satin gold powder: uneven, a little grainy
            Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (p);
            Random rng (seed + 50);
            for (int i = 0; i < (int) (total * width * 1.5f); ++i)
            {
                const Point<float> q (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * b.getHeight());
                g.setColour ((rng.nextBool() ? goldLite : goldDark).withAlpha (0.15f + 0.25f * rng.nextFloat()));
                g.fillRect (Rectangle<float> (0.5f, 0.5f).withCentre (q));
            }
        }
        g.setColour (Colour (0xfffbecc0).withAlpha (0.5f));
        g.strokePath (p, PathStrokeType (0.4f), AffineTransform::translation (-0.3f, -0.35f));
        g.setColour (goldDark.darker (0.5f).withAlpha (0.6f));
        g.strokePath (p, PathStrokeType (0.35f));
    };

    // Each break is its own: a Y on the top, a long run along the left, a short jagged break with a
    // dying hairline on the right, and a split on the bottom.
    const Point<float> j1 { W_ * 0.305f, 21.0f };
    seam ({ { W_ * 0.29f, -2.0f }, { W_ * 0.30f, 11.0f }, j1 }, 3.6f, 1);
    seam ({ j1, { W_ * 0.296f, 34.0f }, { W_ * 0.302f, f + 1.5f } }, 3.0f, 2);
    seam ({ j1, { W_ * 0.335f, 30.0f }, { W_ * 0.372f, 38.0f }, { W_ * 0.395f, f + 1.5f } }, 2.6f, 3);

    const Point<float> jl { 20.0f, H_ * 0.545f };
    seam ({ { -2.0f, H_ * 0.40f }, { 7.0f, H_ * 0.415f }, { 11.0f, H_ * 0.45f }, { 16.0f, H_ * 0.47f }, { 15.0f, H_ * 0.51f },
            jl, { 27.0f, H_ * 0.585f }, { 25.0f, H_ * 0.62f }, { 33.0f, H_ * 0.66f }, { f + 1.5f, H_ * 0.705f } }, 4.4f, 4);
    seam ({ jl, { 9.0f, H_ * 0.575f }, { 6.0f, H_ * 0.61f }, { -2.0f, H_ * 0.635f } }, 2.6f, 10);                // an extra strand out to the edge
    seam ({ { 27.0f, H_ * 0.585f }, { 34.0f, H_ * 0.575f }, { 39.0f, H_ * 0.585f } }, 1.4f, 11, true);          // and a short hairline
    g.setColour (gold);
    g.fillEllipse (Rectangle<float> (4.4f, 3.6f).withCentre (jl));

    const Point<float> jr { W_ - 20.0f, H_ * 0.315f };
    seam ({ { W_ + 2.0f, H_ * 0.29f }, { W_ - 9.0f, H_ * 0.30f }, jr, { W_ - 27.0f, H_ * 0.285f }, { W_ - 35.0f, H_ * 0.30f },
            { W_ - f - 1.5f, H_ * 0.292f } }, 3.2f, 5);
    seam ({ jr, { W_ - 24.0f, H_ * 0.35f }, { W_ - 27.0f, H_ * 0.38f } }, 1.8f, 7, true);   // hairline running out

    const Point<float> jb { W_ * 0.588f, H_ - 22.0f };
    seam ({ { W_ * 0.60f, H_ + 2.0f }, { W_ * 0.594f, H_ - 11.0f }, jb }, 4.0f, 6);
    seam ({ jb, { W_ * 0.582f, H_ - 34.0f }, { W_ * 0.577f, H_ - f - 1.5f } }, 3.0f, 8);
    seam ({ jb, { W_ * 0.605f, H_ - 31.0f }, { W_ * 0.618f, H_ - 40.0f }, { W_ * 0.624f, H_ - f - 1.5f } }, 2.4f, 9);

    for (auto j : { j1, jr, jb })   // lacquer pooled where cracks meet
    {
        g.setColour (gold);
        g.fillEllipse (Rectangle<float> (4.6f, 3.8f).withCentre (j));
    }

    // The bottom-right corner: a shard that broke off and was glued back with gold, a hairline branching
    // off it, and two small chips filled with gold, one on the outer rim, one along the crack.
    {
        seam ({ { W_ - 58.0f, H_ + 3.0f }, { W_ - 52.0f, H_ - 12.0f }, { W_ - 41.0f, H_ - 21.0f }, { W_ - 33.0f, H_ - 34.0f },
                { W_ - 19.0f, H_ - 40.0f }, { W_ - 10.0f, H_ - 52.0f }, { W_ + 3.0f, H_ - 57.0f } }, 3.4f, 31);
        seam ({ { W_ - 41.0f, H_ - 21.0f }, { W_ - 30.0f, H_ - 15.0f }, { W_ - 21.0f, H_ - 13.0f }, { W_ - 14.0f, H_ - 6.0f } }, 1.6f, 32, true);
        g.setColour (gold);
        g.fillEllipse (Rectangle<float> (4.0f, 3.4f).withCentre ({ W_ - 41.0f, H_ - 21.0f }));

        // small chips, filled with gold: irregular, angular, a little proud of the glaze
        auto chipAt = [&] (Point<float> c, float r, int seed)
        {
            Random rng (seed);
            Path p;
            const int n = 7;
            for (int k = 0; k < n; ++k)
            {
                const float a = (float) k / (float) n * MathConstants<float>::twoPi + (rng.nextFloat() - 0.5f) * 0.5f;
                const auto q = c.getPointOnCircumference (r * (0.55f + 0.6f * rng.nextFloat()), a);
                k == 0 ? p.startNewSubPath (q) : p.lineTo (q);
            }
            p.closeSubPath();
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillPath (p, AffineTransform::translation (0.4f, 0.7f));
            const auto b = p.getBounds();
            g.setGradientFill (ColourGradient (goldLite, b.getX(), b.getY(), goldDark, b.getRight(), b.getBottom(), false));
            g.fillPath (p);
            g.setColour (goldLite.withAlpha (0.6f));
            g.strokePath (p, PathStrokeType (0.5f), AffineTransform::translation (0.35f, 0.45f));
            g.setColour (goldDark.darker (0.5f).withAlpha (0.6f));
            g.strokePath (p, PathStrokeType (0.35f));
        };
        chipAt ({ W_ - 3.0f, H_ - 26.0f }, 5.5f, 41);    // a bite out of the outer rim
        chipAt ({ W_ - 33.0f, H_ - 33.0f }, 3.6f, 42);   // a flake lost along the crack
    }
    }   // end of clipped gold work

    // the dark seam where the case meets the plate
    g.setColour (Colour (0xff070605));
    g.drawRect (pr.expanded (1.2f), 1.8f);
}

int ArtifactsEditor::designW() { return Layout::W + 2 * Layout::sideW; }
int ArtifactsEditor::designH() { return Layout::H + 2 * Layout::railH; }

void ArtifactsEditor::paint (juce::Graphics& g)
{
    g.drawImage (housing, getLocalBounds().toFloat());
}

//==============================================================================
PilotLamp::PilotLamp()
{
    setInterceptsMouseClicks (false, false);   // an indicator only: the toggle switch beside it does the switching
}

void PilotLamp::setGlow (float g)
{
    g = juce::jlimit (0.0f, 1.0f, g);
    if (std::abs (g - glow) > 0.004f) { glow = g; repaint(); }
}

//==============================================================================
ToggleSwitch::ToggleSwitch()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ToggleSwitch::setOn (bool b)
{
    if (b != on) { on = b; repaint(); }
}

void ToggleSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && onClick)
        onClick();
}

void ToggleSwitch::setMode (int m)
{
    const bool newOn = m == 0, newMid = m == 1;
    if (newOn != on || newMid != mid) { on = newOn; mid = newMid; repaint(); }
}

void ToggleSwitch::paint (juce::Graphics& g)
{
    // Seen from the front: a knurled chrome bushing with a hex nut, and a tapered bat lever
    // tilted up (in) or down (out), throwing its shadow down-right onto the plate
    using namespace juce;
    const auto c = getLocalBounds().toFloat().getCentre();
    const float rb = 6.6f;

    // shadow of the bushing
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (rb * 2 + 2, rb * 2 + 2).withCentre (c.translated (0.9f, 1.5f)));
    // hex nut
    Path hex;
    hex.addPolygon (c, 6, rb, 0.0f);
    g.setGradientFill (ColourGradient (Colour (0xfff0f0ea), c.x - rb, c.y - rb, Colour (0xff53554f), c.x + rb, c.y + rb, false));
    g.fillPath (hex);
    g.setColour (Colour (0xff2a2a27).withAlpha (0.8f));
    g.strokePath (hex, PathStrokeType (0.6f));
    // threaded bushing
    const float rt = rb * 0.62f;
    g.setGradientFill (ColourGradient (Colour (0xffd9dad4), c.x - rt, c.y - rt, Colour (0xff3c3d39), c.x + rt, c.y + rt, false));
    g.fillEllipse (Rectangle<float> (rt * 2, rt * 2).withCentre (c));
    for (int k = 1; k <= 3; ++k)
    {
        g.setColour (Colours::black.withAlpha (0.18f));
        g.drawEllipse (Rectangle<float> (rt * 2 * (float) k / 3.6f, rt * 2 * (float) k / 3.6f).withCentre (c), 0.4f);
    }

    // the bat lever, foreshortened: base at the bushing, tip toward the top (in) or bottom (out)
    const float dir = (on || mid) ? -1.0f : 1.0f;   // the centre position: a shorter, upright lever
    const float len = mid ? 8.5f : 12.0f;
    const auto tip = c.translated (0.0f, dir * len);
    Path bat;
    bat.startNewSubPath (c.translated (-1.6f, 0.0f));
    bat.lineTo (tip.translated (-2.6f, 0.0f));
    bat.quadraticTo (tip.translated (0.0f, dir * 2.4f), tip.translated (2.6f, 0.0f));
    bat.lineTo (c.translated (1.6f, 0.0f));
    bat.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.32f));
    g.fillPath (bat, AffineTransform::translation (1.8f, on ? 2.6f : 3.4f));
    g.setGradientFill (ColourGradient (Colour (0xfff7f7f2), c.x - 2.6f, c.y, Colour (0xff4c4e49), c.x + 2.8f, c.y, false));
    g.fillPath (bat);
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawLine ({ c.translated (-0.9f, dir * 2.0f), tip.translated (-1.4f, -dir * 1.0f) }, 0.6f);
    g.setColour (Colour (0xff2a2a27).withAlpha (0.7f));
    g.strokePath (bat, PathStrokeType (0.5f));
    // the rounded end of the bat catches the light
    g.setGradientFill (ColourGradient (Colours::white, tip.x - 1.2f, tip.y - 1.0f, Colour (0xff6b6d68), tip.x + 2.5f, tip.y + 2.0f, true));
    g.fillEllipse (Rectangle<float> (5.4f, 4.0f).withCentre (tip.translated (0.0f, dir * 0.6f)));
}

void PilotLamp::paint (juce::Graphics& g)
{
    // Vintage jewel pilot light: knurled chrome bezel around a faceted amber lens
    using namespace juce;
    const auto c = getLocalBounds().toFloat().getCentre();
    const float rb = 9.5f, rl = 6.4f;
    const float lit = glow;

    if (lit > 0.01f)
    {
        const Colour glowC (red ? 0xffff3020 : 0xffffa040);
        g.setGradientFill (ColourGradient (glowC.withAlpha (0.42f * lit), c.x, c.y, glowC.withAlpha (0.0f), c.x + rb * 2.2f, c.y, true));
        g.fillEllipse (Rectangle<float> (rb * 4.4f, rb * 4.4f).withCentre (c));
    }

    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (rb * 2 + 2, rb * 2 + 2).withCentre (c.translated (0.8f, 1.4f)));
    g.setGradientFill (ColourGradient (Colour (0xfff2f2ee), c.x - rb, c.y - rb, Colour (0xff4a4c49), c.x + rb, c.y + rb, false));
    g.fillEllipse (Rectangle<float> (rb * 2, rb * 2).withCentre (c));
    for (int i = 0; i < 40; ++i)
    {
        const float a = (float) i * MathConstants<float>::twoPi / 40.0f;
        g.setColour (Colours::black.withAlpha (0.2f));
        g.drawLine ({ c.getPointOnCircumference (rb * 0.82f, a), c.getPointOnCircumference (rb, a) }, 0.6f);
    }
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawEllipse (Rectangle<float> (rl * 2 + 1.2f, rl * 2 + 1.2f).withCentre (c), 1.0f);

    const Colour lensDark  = red ? Colour (0xff3a0b0b).interpolatedWith (Colour (0xffd01a14), lit)
                                 : Colour (0xff3a160a).interpolatedWith (Colour (0xffd2560f), lit);
    const Colour lensLight = red ? Colour (0xff6e1a1a).interpolatedWith (Colour (0xffff8a70), lit)
                                 : Colour (0xff7a3418).interpolatedWith (Colour (0xffffd27a), lit);
    g.setGradientFill (ColourGradient (lensLight, c.x - 1.5f, c.y - 1.5f, lensDark, c.x + rl, c.y + rl, true));
    g.fillEllipse (Rectangle<float> (rl * 2, rl * 2).withCentre (c));
    for (int i = 0; i < 8; ++i)
    {
        const float a0 = (float) i * MathConstants<float>::twoPi / 8.0f, a1 = a0 + MathConstants<float>::twoPi / 8.0f;
        Path f;
        f.startNewSubPath (c.getPointOnCircumference (rl * 0.45f, (a0 + a1) * 0.5f));
        f.lineTo (c.getPointOnCircumference (rl, a0));
        f.lineTo (c.getPointOnCircumference (rl, a1));
        f.closeSubPath();
        g.setColour ((i % 2 ? Colours::white : Colours::black).withAlpha (0.14f - 0.04f * lit));
        g.fillPath (f);
    }
    g.setColour (Colours::white.withAlpha (0.4f + 0.35f * lit));
    g.fillEllipse (Rectangle<float> (2.6f, 2.0f).withCentre (c.translated (-2.2f, -2.4f)));
}

//==============================================================================
namespace
{
    // VU scale: needle position is proportional to voltage, so 0 VU sits at about 70 % of the arc
    float vuProportion (float vu)
    {
        return (std::pow (10.0f, vu / 20.0f) - 0.1f) / (std::pow (10.0f, 3.0f / 20.0f) - 0.1f);
    }
    constexpr float vuHalfArc = 0.82f;   // radians either side of straight up

    struct VUGeom
    {
        juce::Rectangle<float> bezel, face;
        juce::Point<float> pivot;
        float radius;
    };

    VUGeom vuGeometry (juce::Rectangle<float> b)
    {
        VUGeom g;
        g.bezel = b.reduced (1.0f);
        g.face = g.bezel.reduced (9.0f);   // a deeper bezel: the face sits down in a recess
        g.radius = g.face.getHeight() * 1.02f;
        g.pivot = { g.face.getCentreX(), g.face.getBottom() + g.face.getHeight() * 0.22f };
        return g;
    }

    float vuAngle (float p) { return -vuHalfArc + 2.0f * vuHalfArc * p; }
}

VUMeter::VUMeter (juce::String l, int v) : label (std::move (l)), variant (v)
{
    setInterceptsMouseClicks (false, false);
}

//==============================================================================
// Duality: the Words window
WordsWindow::WordsWindow()
{
    setMouseCursor (juce::MouseCursor::IBeamCursor);
    // a demo take until a vocal is analysed (ARA): one sung line, with effects on some of its words
    words = { { "I", 0.20f, 0.42f, "" }, { "keep", 0.46f, 0.84f, "" }, { "falling", 0.90f, 1.78f, "SPACE" },
              { "into", 1.86f, 2.16f, "" }, { "the", 2.20f, 2.36f, "" }, { "quiet", 2.42f, 3.50f, juce::String::fromUTF8 ("ECHO \xc2\xb7 EQ PHONE") },
              { "hold", 4.10f, 4.52f, "DOUBLE" }, { "on", 4.56f, 4.80f, "DOUBLE" }, { "to", 4.86f, 5.02f, "" },
              { "me", 5.06f, 5.70f, "ECHO 1/8" }, { "I'm", 5.98f, 6.24f, "" }, { "almost", 6.30f, 6.86f, "" },
              { "home", 6.96f, 8.05f, juce::String::fromUTF8 ("DOUBLE \xc2\xb7 SPACE \xc2\xb7 ECHO"), true },
              { "and", 8.70f, 8.92f, "" }, { "the", 8.96f, 9.10f, "" }, { "light", 9.16f, 9.70f, "" }, { "is", 9.78f, 9.98f, "" },
              { "on", 10.04f, 11.20f, juce::String::fromUTF8 ("ECHO \xc2\xb7 EQ RADIO") } };
}

// the live view: the vocal event's own waveform, ten seconds of it at a time, the song's place a third of the way in
void WordsWindow::paintLive (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    const Colour ink (0xff2a2210), oxblood (0xff8f2a1e);
    const float pad = 14.0f, x0 = r.getX() + pad, w = r.getWidth() - 2 * pad;
    auto clockText = [] (double t) { t = jmax (0.0, t); return String ((int) (t / 60.0)) + ":" + String ((int) std::fmod (t, 60.0)).paddedLeft ('0', 2); };
    g.setFont (KintsugiFonts::serif (9.0f, false).withExtraKerningFactor (0.12f));
    g.setColour (ink.withAlpha (0.75f));
    String name = view.track.isNotEmpty() ? view.track.toUpperCase() : String ("VOCAL");
    if (view.clip.isNotEmpty() && view.clip != view.track) name << String::fromUTF8 ("  \xc2\xb7  ") << view.clip.toUpperCase();
    g.drawText (name, Rectangle<float> (x0, r.getY() + 6.0f, w * 0.6f, 14.0f), Justification::centredLeft);
    const bool hasWords = ! view.words.empty() || view.progress >= 0.0f;
    // the two keys at the header's right: hear the words again, or give the lyrics as written
    float keysX = x0 + w;
    if (hasWords)
        for (auto* label : { "PASTE LYRICS", "TRANSCRIBE" })
        {
            const float kw = GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 14.0f;
            keysX -= kw;
            auto k = Rectangle<float> (keysX, r.getY() + 5.0f, kw, 15.0f);
            const bool busy = view.progress >= 0.0f && String (label) == "TRANSCRIBE";
            (String (label) == "TRANSCRIBE" ? transcribeKey : lyricsKey) = k;
            g.setColour (busy ? Colour (0xffc4561a).withAlpha (0.18f) : ink.withAlpha (0.06f));
            g.fillRoundedRectangle (k, 2.0f);
            g.setColour (ink.withAlpha (busy ? 0.35f : 0.55f));
            g.drawRoundedRectangle (k.reduced (0.5f), 2.0f, 0.8f);
            g.setColour (ink.withAlpha (busy ? 0.45f : 0.85f));
            g.drawText (label, k, Justification::centred);
            keysX -= 6.0f;
        }
    String st = "ARA  " + String::fromUTF8 ("\xc2\xb7  ") + (view.playhead >= 0.0 ? clockText (view.playhead) + " / " : String()) + clockText (view.length);
    if (view.status.isNotEmpty()) st << String::fromUTF8 ("  \xc2\xb7  ") << view.status;
    else if (view.progress >= 0.0f) st << String::fromUTF8 ("  \xc2\xb7  ") << "HEARING THE WORDS " << roundToInt (view.progress * 100.0f) << "%";
    else if (! view.words.empty()) st << String::fromUTF8 ("  \xc2\xb7  ") << (int) view.words.size() << " WORDS";
    else st << String::fromUTF8 ("  \xc2\xb7  ") << "WORDS: TRANSCRIPTION COMES NEXT";
    g.setColour (ink.withAlpha (0.75f));
    g.drawText (st, Rectangle<float> (x0 + w * 0.3f, r.getY() + 6.0f, keysX - 8.0f - (x0 + w * 0.3f), 14.0f), Justification::centredRight);
    g.setColour (ink.withAlpha (0.3f));
    g.fillRect (x0, r.getY() + 23.0f, w, 0.8f);
   #ifdef ARTIFACTS_BUILD
    {   // which build is running, small in the corner
        g.setColour (ink.withAlpha (0.35f));
        g.setFont (KintsugiFonts::serif (7.5f, false));
        g.drawText ("BUILD " ARTIFACTS_BUILD, Rectangle<float> (x0 + w - 120.0f, r.getBottom() - 12.0f, 120.0f, 10.0f), Justification::centredRight);
        if (knobsFor.isNotEmpty())
        {
            g.setColour (ink.withAlpha (0.6f));
            g.drawText (knobsFor, Rectangle<float> (x0, r.getBottom() - 12.0f, w - 130.0f, 10.0f), Justification::centredLeft);
        }
    }
   #endif
    if (view.progress >= 0.0f)   // how far the listening has come, along the header's rule
    {
        g.setColour (Colour (0xffc4561a).withAlpha (0.8f));
        g.fillRect (x0, r.getY() + 22.4f, w * jlimit (0.0f, 1.0f, view.progress), 2.0f);
    }

    const double span = zoomSpan, len = jmax (0.01, view.length);
    double t0 = 0.0;
    if (scrollT0 >= 0.0 && ! view.playing) t0 = scrollT0;   // scrolled by hand while the song is stopped
    else if (view.playhead >= 0.0) t0 = view.playhead - span * 0.3;
    t0 = jlimit (0.0, jmax (0.0, len - span), t0);
    shownT0 = t0; shownSpan = span; shownX0 = x0; shownW = w;
    hits.clear(); bands.clear();
    if (lyricsPage != nullptr) return;   // the lyrics page covers the rest
    auto xAt = [&] (double t) { return x0 + (float) ((t - t0) / span) * w; };
    const float wordsH = hasWords ? 40.0f : 0.0f;
    const float cy = r.getCentreY() + 8.0f + wordsH * 0.5f, maxA = (r.getHeight() - 40.0f - wordsH) * 0.45f;
    if (hasWords)
    {
        // the words, each over where it is sung; selected ones like selected text; one being retyped as a field;
        // a word the listening was unsure of gets a dotted underline, to check
        // two lanes: each word as near as it fits over where it is sung - on the upper lane, or the lower one when its
        // neighbour is in the way - so a quick phrase never drifts away from its waveform
        const float wy = r.getY() + 27.0f, wh = 19.0f;
        const auto f = KintsugiFonts::serif (14.0f, false);
        float laneRight[2] = { -1.0e9f, -1.0e9f };
        wordRow = Rectangle<float> (x0, wy - 2.0f, w, 2.0f * wh + 4.0f);
        int index = -1;
        g.saveState();
        g.reduceClipRegion (Rectangle<float> (x0, wy - 4.0f, w, r.getBottom() - wy).toNearestInt());
        for (auto& wd : view.words)
        {
            ++index;
            const float a = xAt (wd.t0), b = xAt (wd.t1);
            if (b < x0 - 60.0f || a > x0 + w + 60.0f) continue;
            wd.editing = wd.id >= 0 && wd.id == editingId;
            const String text = wd.editing ? wd.text + "|" : wd.text;
            const float tw = GlyphArrangement::getStringWidth (f, wd.text) + 8.0f;
            const float want = a - 2.0f;   // the word's text begins where the word begins (as lyrics under a melody)
            int lane = 0;
            if (want < laneRight[0] + 3.0f) lane = want >= laneRight[1] + 3.0f ? 1 : (laneRight[1] < laneRight[0] ? 1 : 0);
            const float left = jmax (want, laneRight[lane] + 3.0f);
            laneRight[lane] = left + tw;
            auto box = Rectangle<float> (left, wy + lane * (wh + 2.0f), tw, wh);
            hits.push_back ({ box, index });
            const bool now = view.playhead >= wd.t0 && view.playhead < wd.t1;   // the word being sung
            if (wd.effects != 0)   // its effects, drawn where they sound: a throw's tail, an echo's repeats
            {
                const Colour ox (0xff8f2a1e);
                String tag;
                if (wd.effects & 1)
                {
                    tag << "SPACE";
                    const double thrSec = wd.throwSet[0] > 0.5f ? 12.0 : (wd.throwSet[1] > 0.0f ? (double) wd.throwSet[1] : view.throwSeconds);
                    const float e1 = xAt (wd.t1 + jmin (3.0, thrSec * 0.5));
                    // the whole word in its space (it is heard from the word's first sound), then the tail after it
                    Path p; p.startNewSubPath (a, cy - maxA * 0.8f); p.lineTo (b, cy - maxA * 0.8f);
                    p.quadraticTo (b + (e1 - b) * 0.3f, cy - maxA * 0.2f, e1, cy);
                    p.quadraticTo (b + (e1 - b) * 0.3f, cy + maxA * 0.2f, b, cy + maxA * 0.8f); p.lineTo (a, cy + maxA * 0.8f); p.closeSubPath();
                    g.setGradientFill (ColourGradient (ox.withAlpha (0.30f), b, cy, ox.withAlpha (0.0f), e1, cy, false));
                    g.fillPath (p);
                    g.setColour (ox.withAlpha (0.30f));
                    g.fillRect (Rectangle<float> (a, cy - maxA * 0.8f, jmax (1.0f, b - a), maxA * 1.6f));
                }
                if (wd.effects & 8)   // a second take: the word's shadow, a moment late
                {
                    tag << (tag.isNotEmpty() ? String::fromUTF8 (" \xc2\xb7 ") : String()) << "DOUBLE";
                    const float off = jmax (2.0f, xAt (wd.t0 + jmax (0.02, (double) wd.doubleSet[0] * 0.001) * 3.0) - a);
                    g.setColour (ox.withAlpha (0.22f));
                    g.fillRoundedRectangle (Rectangle<float> (a + off, cy - maxA * 0.55f, jmax (3.0f, b - a), maxA * 1.1f), 2.0f);
                }
                if (wd.effects & 4) tag << (tag.isNotEmpty() ? String::fromUTF8 (" \xc2\xb7 ") : String()) << "EQ";
                if (wd.effects & 2)
                {
                    tag << (tag.isNotEmpty() ? String::fromUTF8 (" \xc2\xb7 ") : String()) << "ECHO";
                    const int note = jlimit (0, DualityParams::numNotes - 1, roundToInt (wd.echoSet[2]));
                    double echoSec = wd.echoSet[0] > 0.5f ? DualityParams::noteQuarters[note] * 60.0 / jlimit (20.0, 400.0, view.bpm)
                                                          : (double) wd.echoSet[1] * 0.001;
                    if (echoSec <= 0.01) echoSec = view.echoSeconds;
                    for (int k = 1; k <= 3; ++k)
                    {
                        const float off = xAt (wd.t0 + echoSec * k) - a, h = maxA * 0.7f * std::pow (0.6f, (float) k);
                        g.setColour (ox.withAlpha (0.45f * std::pow (0.65f, (float) k)));
                        g.drawRoundedRectangle (Rectangle<float> (a + off, cy - h, jmax (3.0f, b - a), 2.0f * h), 2.0f, 1.0f);
                    }
                }
                if (tag.isNotEmpty())
                {
                    g.setColour (ox.withAlpha (0.85f));
                    g.setFont (KintsugiFonts::serif (8.0f, false).withExtraKerningFactor (0.1f));
                    g.drawText (tag, Rectangle<float> (a, cy - maxA - 13.0f, 140.0f, 10.0f), Justification::centredLeft);
                }
            }
            if (left - want > 4.0f || lane == 1)   // pushed aside: a hairline down to where it starts
            {
                g.setColour (ink.withAlpha (0.25f));
                g.drawLine (a + 0.5f, box.getBottom(), a + 0.5f, cy - maxA - 2.0f, 0.6f);
                g.drawLine (a + 0.5f, box.getBottom(), jmin (box.getX() + 4.0f, box.getRight()), box.getBottom(), 0.6f);
            }
            if (wd.selected)
            {
                g.setColour (Colour (0xffffb347).withAlpha (0.55f));
                g.fillRoundedRectangle (box, 2.5f);
                g.setColour (Colour (0xffc4561a).withAlpha (0.8f));
                g.drawRoundedRectangle (box, 2.5f, 0.9f);
            }
            if (wd.editing)
            {
                g.setColour (Colour (0xfffffaea));
                g.fillRoundedRectangle (box.expanded (3.0f, 1.0f), 2.0f);
                g.setColour (ink.withAlpha (0.8f));
                g.drawRoundedRectangle (box.expanded (3.0f, 1.0f), 2.0f, 1.0f);
            }
            g.setFont (f);
            g.setColour (now && ! wd.editing ? Colour (0xffc4561a) : ink.withAlpha (wd.editing ? 1.0f : 0.92f));
            if (wd.editing)
            {
                g.drawText (wd.text, box, Justification::centred);
                const float tx = box.getCentreX() + GlyphArrangement::getStringWidth (f, wd.text) * 0.5f + 1.5f;
                g.setColour (Colour (0xffc4561a));
                g.fillRect (tx, box.getY() + 4.0f, 1.2f, box.getHeight() - 8.0f);
            }
            else
                g.drawText (text, box, Justification::centred);
            if (wd.confidence < 0.6f && ! wd.editing)
            {
                g.setColour (Colour (0xffc4561a).withAlpha (0.85f));
                const float tw = GlyphArrangement::getStringWidth (f, wd.text);
                for (float x = box.getCentreX() - tw * 0.5f; x < box.getCentreX() + tw * 0.5f; x += 3.0f)
                    g.fillEllipse (x, box.getBottom() - 2.5f, 1.4f, 1.4f);
            }
            // the word's span on the waveform: faint ticks where it starts and ends
            g.setColour (ink.withAlpha (wd.selected ? 0.35f : 0.12f));
            g.drawLine (a, cy - maxA - 2.0f, a, cy + maxA + 2.0f, 0.6f);
            if (wd.selected)
            {
                // its band on the waveform, with handles at its edges: drag to move it, or to set its start or end
                const Rectangle<float> band (a, cy - maxA - 2.0f, jmax (2.0f, b - a), 2 * maxA + 4.0f);
                bands.push_back ({ band, index });
                g.setColour (Colour (0xffffb347).withAlpha (0.18f)); g.fillRect (band);
                g.setColour (Colour (0xffc4561a).withAlpha (0.7f));
                for (float ex : { band.getX(), band.getRight() })
                {
                    g.fillRect (ex - 0.75f, band.getY(), 1.5f, band.getHeight());
                    g.fillRoundedRectangle (ex - 2.5f, band.getCentreY() - 7.0f, 5.0f, 14.0f, 1.5f);
                }
            }
        }
        g.restoreState();
    }
    waveArea = Rectangle<float> (x0, cy - maxA - 4.0f, w, 2.0f * maxA + 8.0f);
    if (view.peaks.empty())
    {
        g.setColour (ink.withAlpha (0.6f));
        g.drawText ("READING THE VOCAL" + String::fromUTF8 ("\xe2\x80\xa6"), Rectangle<float> (x0, cy - 10.0f, w, 20.0f), Justification::centred);
    }
    else
    {
        g.setColour (ink.withAlpha (0.75f));
        for (float x = x0 + 1.0f; x < x0 + w - 1.0f; x += 1.5f)
        {
            const double t = t0 + (x - x0) / w * span;
            const int i0 = (int) (t * 100.0), i1 = jmax (i0 + 1, (int) ((t + 1.5 / w * span) * 100.0));
            if (t > len) break;
            float m = 0.0f;
            for (int i = jmax (0, i0); i < jmin ((int) view.peaks.size(), i1); ++i) m = jmax (m, view.peaks[(size_t) i]);
            const float a = jmax (0.4f, maxA * std::sqrt (m));   // a little lifted, so a quiet word still shows
            g.drawLine (x, cy - a, x, cy + a, 0.9f);
        }
    }
    g.setColour (ink.withAlpha (0.3f));
    g.drawLine (x0, cy, x0 + w, cy, 0.5f);
    if (view.playhead >= 0.0)
    {
        const float px = xAt (view.playhead);
        g.setColour (Colour (0xffc4561a).withAlpha (0.85f));
        g.drawLine (px, r.getY() + 27.0f, px, r.getBottom() - 6.0f, 1.0f);
        Path tri; tri.addTriangle (px - 4.0f, r.getY() + 25.0f, px + 4.0f, r.getY() + 25.0f, px, r.getY() + 31.0f);
        g.fillPath (tri);
    }
    ignoreUnused (oxblood);
}

// the words, by hand: tap a word (shift: up to it), drag across words, double-click to correct one, Delete removes the
// selected ones; tap the waveform to move the song there; scroll while the song is stopped
void WordsWindow::setView (WordsView v)
{
    if (retime != Retime::none) return;   // (a word is being moved by hand: the window keeps its own until it lets go)
    live = v.ara;
    view = std::move (v);
    if (wordField != nullptr && editingId >= 0)   // the word being corrected moves with the window
    {
        for (auto& h : hits)
            if (h.index < (int) view.words.size() && view.words[(size_t) h.index].id == editingId)
                wordField->setBounds (h.box.expanded (6.0f, 2.0f).toNearestInt());
    }
    repaint();
}

void WordsWindow::resized()
{
    if (lyricsPage != nullptr)
    {
        auto b = getLocalBounds().reduced (10, 0).withTrimmedTop (28).withTrimmedBottom (8);
        auto keys = b.removeFromRight (124);
        lyricsPage->setBounds (b.withTrimmedRight (8));
        placeKey->setBounds (keys.removeFromTop (26));
        keys.removeFromTop (6);
        cancelKey->setBounds (keys.removeFromTop (22));
    }
}

int WordsWindow::hitAt (juce::Point<float> p, bool nearest) const
{
    int best = -1; float bestD = 1.0e9f;
    for (auto& h : hits)
    {
        if (h.box.expanded (2.0f, 4.0f).contains (p)) return h.index;
        const float d = std::abs (h.box.getCentreX() - p.x);
        if (nearest && d < bestD) { bestD = d; best = h.index; }
    }
    return best;
}

void WordsWindow::selectRange (int a, int b)
{
    if (a > b) std::swap (a, b);
    for (int i = 0; i < (int) view.words.size(); ++i) view.words[(size_t) i].selected = a >= 0 && i >= a && i <= b;
    repaint();
    if (onAction)
    {
        WordsAction act; act.kind = WordsAction::select;
        if (a >= 0 && b < (int) view.words.size()) { act.first = view.words[(size_t) a].id; act.last = view.words[(size_t) b].id; }
        onAction (act);
    }
}

void WordsWindow::mouseDown (const juce::MouseEvent& e)
{
    if (! live) return;
    if (wordField != nullptr) endEdit (true);
    grabKeyboardFocus();
    const auto p = e.position;
    dragged = false; anchor = -1;
    if (transcribeKey.contains (p)) { if (onAction) { WordsAction a; a.kind = WordsAction::transcribe; onAction (a); } return; }
    if (lyricsKey.contains (p)) { openLyrics(); return; }
    if (wordRow.contains (p) && e.mods.isPopupMenu())   // a right-click on a word: its menu (on the selection, if it is in it)
    {
        const int i = hitAt (p, false);
        if (i < 0) return;
        if (! view.words[(size_t) i].selected) selectRange (i, i);
        if (onWordMenu) onWordMenu (i);
        return;
    }
    if (wordRow.contains (p))
    {
        const int i = hitAt (p, false);
        if (i < 0) { selectRange (-1, -1); return; }
        int from = i;
        if (e.mods.isShiftDown())
            for (int k = 0; k < (int) view.words.size(); ++k) if (view.words[(size_t) k].selected) { from = k; break; }
        anchor = from;
        selectRange (from, i);
        return;
    }
    {
        int bi = -1;
        const auto rt = retimeAt (p, bi);
        if (rt != Retime::none)   // timing by hand
        {
            retime = rt; downX = p.x; retimed.clear();
            for (int i = 0; i < (int) view.words.size(); ++i)
                if (rt == Retime::move ? view.words[(size_t) i].selected : i == bi)
                    retimed.push_back ({ i, view.words[(size_t) i].t0, view.words[(size_t) i].t1 });
            return;
        }
    }
    if (waveArea.contains (p) && onAction)
    {
        WordsAction a; a.kind = WordsAction::locate;
        a.time = juce::jlimit (0.0, juce::jmax (0.0, view.length), shownT0 + (p.x - shownX0) / shownW * shownSpan);
        onAction (a);
    }
}

WordsWindow::Retime WordsWindow::retimeAt (juce::Point<float> p, int& index) const
{
    for (auto& b : bands)
    {
        if (! b.box.expanded (6.0f, 0.0f).contains (p)) continue;
        index = b.index;
        if (std::abs (p.x - b.box.getX()) <= 5.0f) return Retime::start;
        if (std::abs (p.x - b.box.getRight()) <= 5.0f) return Retime::end;
        if (b.box.contains (p)) return Retime::move;
    }
    return Retime::none;
}

void WordsWindow::mouseMove (const juce::MouseEvent& e)
{
    if (! live) return;
    int i = -1;
    const auto rt = retimeAt (e.position, i);
    setMouseCursor (rt == Retime::start || rt == Retime::end ? juce::MouseCursor::LeftRightResizeCursor
                  : rt == Retime::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::IBeamCursor);
}

void WordsWindow::mouseDrag (const juce::MouseEvent& e)
{
    if (live && retime != Retime::none)   // the word(s) follow the mouse; the times are sent when it lets go
    {
        const double dt = (e.position.x - downX) / shownW * shownSpan;
        for (auto& o : retimed)
        {
            auto& w = view.words[(size_t) o.index];
            if (retime == Retime::move)  { w.t0 = juce::jmax (0.0, o.t0 + dt); w.t1 = w.t0 + (o.t1 - o.t0); }
            if (retime == Retime::start) w.t0 = juce::jlimit (0.0, o.t1 - 0.03, o.t0 + dt);
            if (retime == Retime::end)   w.t1 = juce::jmax (o.t0 + 0.03, o.t1 + dt);
        }
        repaint();
        return;
    }
    if (! live || anchor < 0) return;
    const int i = hitAt (e.position, true);
    if (i >= 0) { dragged = true; selectRange (anchor, i); }
}

void WordsWindow::mouseUp (const juce::MouseEvent&)
{
    anchor = -1;
    if (retime != Retime::none)
    {
        retime = Retime::none;
        // (moved later: the last word first, so each lands before its neighbour does)
        if (! retimed.empty() && view.words[(size_t) retimed.front().index].t0 > retimed.front().t0) std::reverse (retimed.begin(), retimed.end());
        if (onAction)
            for (auto& o : retimed)
            {
                const auto& w = view.words[(size_t) o.index];
                if (std::abs (w.t0 - o.t0) < 1.0e-4 && std::abs (w.t1 - o.t1) < 1.0e-4) continue;
                WordsAction a; a.kind = WordsAction::retime; a.first = w.id; a.values = { (float) w.t0, (float) w.t1 };
                onAction (a);
            }
        retimed.clear();
    }
}

void WordsWindow::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! live || ! wordRow.contains (e.position)) return;
    const int i = hitAt (e.position, false);
    if (i >= 0) beginEdit (i);
}

void WordsWindow::mouseMagnify (const juce::MouseEvent&, float scale)
{
    if (! live) return;
    zoomSpan = juce::jlimit (2.0, 30.0, zoomSpan / juce::jmax (0.1f, scale));
    repaint();
}

void WordsWindow::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (live && (e.mods.isCommandDown() || e.mods.isCtrlDown()))   // zoom: in towards the words, out to see the phrase
    {
        zoomSpan = juce::jlimit (2.0, 30.0, zoomSpan * std::pow (2.0, -(double) w.deltaY * 2.0));
        repaint();
        return;
    }
    if (! live || view.playing) { Component::mouseWheelMove (e, w); return; }
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : -w.deltaY;
    scrollT0 = juce::jlimit (0.0, juce::jmax (0.0, view.length - shownSpan), shownT0 + d * shownSpan * 0.6);
    repaint();
}

bool WordsWindow::keyPressed (const juce::KeyPress& k)
{
    if (! live) return false;
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        int a = -1, b = -1;
        for (int i = 0; i < (int) view.words.size(); ++i)
            if (view.words[(size_t) i].selected) { if (a < 0) a = i; b = i; }
        if (a >= 0 && onAction)
        {
            WordsAction act; act.kind = WordsAction::remove; act.first = view.words[(size_t) a].id; act.last = view.words[(size_t) b].id;
            onAction (act);
        }
        return true;
    }
    if (k == juce::KeyPress::returnKey)
    {
        for (int i = 0; i < (int) view.words.size(); ++i) if (view.words[(size_t) i].selected) { beginEdit (i); return true; }
    }
    return false;
}

static void styleField (juce::TextEditor& t, float size)
{
    t.setFont (KintsugiFonts::serif (size, false));
    t.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xfffffaea));
    t.setColour (juce::TextEditor::textColourId, juce::Colour (0xff2a2210));
    t.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff2a2210).withAlpha (0.7f));
    t.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffc4561a));
    t.setColour (juce::TextEditor::highlightColourId, juce::Colour (0xffffb347).withAlpha (0.6f));
    t.setColour (juce::CaretComponent::caretColourId, juce::Colour (0xffc4561a));
}

void WordsWindow::beginEdit (int index)
{
    if (index < 0 || index >= (int) view.words.size()) return;
    juce::Rectangle<float> box;
    for (auto& h : hits) if (h.index == index) box = h.box;
    if (box.isEmpty()) return;
    editingId = view.words[(size_t) index].id;
    wordField = std::make_unique<juce::TextEditor>();
    styleField (*wordField, 15.0f);
    wordField->setJustification (juce::Justification::centred);
    wordField->setText (view.words[(size_t) index].text, false);
    wordField->setBounds (box.expanded (6.0f, 2.0f).toNearestInt());
    wordField->onReturnKey = [sp = juce::Component::SafePointer<WordsWindow> (this)] { juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->endEdit (true); }); };
    wordField->onEscapeKey = [sp = juce::Component::SafePointer<WordsWindow> (this)] { juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->endEdit (false); }); };
    wordField->onFocusLost = [sp = juce::Component::SafePointer<WordsWindow> (this)] { juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->endEdit (true); }); };
    addAndMakeVisible (*wordField);
    wordField->grabKeyboardFocus();
    wordField->selectAll();
    repaint();
}

void WordsWindow::endEdit (bool keep)
{
    if (wordField == nullptr) return;
    const auto text = wordField->getText().trim();
    const int id = editingId;
    editingId = -1;
    auto gone = std::move (wordField);   // (deleted at the end of this call, after its callbacks)
    removeChildComponent (gone.get());
    juce::String old;
    for (auto& w : view.words) if (w.id == id) old = w.text;
    if (keep && id >= 0 && text != old && onAction)
    {
        WordsAction a; a.kind = WordsAction::edit; a.first = id; a.text = text;
        onAction (a);
    }
    repaint();
}

juce::Font WordsWindow::KeyLook::getTextButtonFont (juce::TextButton&, int)
{
    return KintsugiFonts::serif (10.0f, false).withExtraKerningFactor (0.12f);
}

void WordsWindow::KeyLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (c.brighter (over ? 0.08f : 0.0f).darker (down ? 0.12f : 0.0f));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colour (0xff2a2210).withAlpha (0.55f));
    g.drawRoundedRectangle (r, 2.0f, 0.8f);
}

void WordsWindow::openLyrics()
{
    if (lyricsPage != nullptr) return;
    lyricsPage = std::make_unique<juce::TextEditor>();
    styleField (*lyricsPage, 14.0f);
    lyricsPage->setMultiLine (true, true);
    lyricsPage->setReturnKeyStartsNewLine (true);
    lyricsPage->setScrollbarsShown (true);
    lyricsPage->setTextToShowWhenEmpty ("Paste the lyrics as written, the whole song. Duality places each word where it is sung.",
                                        juce::Colour (0xff2a2210).withAlpha (0.45f));
    placeKey = std::make_unique<juce::TextButton> ("PLACE THE WORDS");
    cancelKey = std::make_unique<juce::TextButton> ("CANCEL");
    for (auto* b : { placeKey.get(), cancelKey.get() })
    {
        b->setLookAndFeel (&keyLook);
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xffe8dcb4));
        b->setColour (juce::TextButton::textColourOffId, juce::Colour (0xff2a2210));
        addAndMakeVisible (*b);
    }
    placeKey->setColour (juce::TextButton::buttonColourId, juce::Colour (0xffffb347));
    placeKey->onClick = [sp = juce::Component::SafePointer<WordsWindow> (this)] { juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->closeLyrics (true); }); };
    cancelKey->onClick = [sp = juce::Component::SafePointer<WordsWindow> (this)] { juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->closeLyrics (false); }); };
    addAndMakeVisible (*lyricsPage);
    resized();
    lyricsPage->grabKeyboardFocus();
}

void WordsWindow::closeLyrics (bool place)
{
    if (lyricsPage == nullptr) return;
    const auto text = lyricsPage->getText();
    lyricsPage.reset(); placeKey.reset(); cancelKey.reset();
    if (place && text.trim().isNotEmpty() && onAction)
    {
        WordsAction a; a.kind = WordsAction::lyrics; a.text = text;
        onAction (a);
    }
    repaint();
}

void WordsWindow::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    const Colour ink (0xff2a2210), oxblood (0xff8f2a1e), amber (0xffffb347);
    g.setGradientFill (ColourGradient (Colour (0xfff4ecd0), r.getX(), r.getY(), Colour (0xffdccfa1), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.34f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 0.0f, 12.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.2f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 10.0f, 0.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colour (0xff3a2f14).withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    if (live) { paintLive (g); return; }

    const float pad = 14.0f, x0 = r.getX() + pad, w = r.getWidth() - 2 * pad;
    auto xAt = [&] (float t) { return x0 + w * t / length; };
    // the header: what is loaded, and what the window knows about it
    g.setFont (KintsugiFonts::serif (9.0f, false).withExtraKerningFactor (0.12f));
    g.setColour (ink.withAlpha (0.75f));
    g.drawText (source, Rectangle<float> (x0, r.getY() + 6.0f, w * 0.5f, 14.0f), Justification::centredLeft);
    g.drawText (status, Rectangle<float> (x0 + w * 0.5f, r.getY() + 6.0f, w * 0.5f, 14.0f), Justification::centredRight);
    g.setColour (ink.withAlpha (0.3f));
    g.fillRect (x0, r.getY() + 23.0f, w, 0.8f);

    // the waveform, under the words
    const float cy = r.getBottom() - 34.0f, maxA = 20.0f;
    Random rng (11);
    auto envAt = [&] (float t)
    {
        float e = 0.0f;
        for (auto& wd : words)
            if (t >= wd.t0 - 0.03f && t <= wd.t1 + 0.05f)
            {
                const float u = (t - wd.t0) / jmax (0.05f, wd.t1 - wd.t0);
                e = jmax (e, std::sin (MathConstants<float>::pi * jlimit (0.0f, 1.0f, u * 0.9f + 0.05f)) * (0.55f + 0.45f * std::sin (u * 7.0f + wd.t0 * 3.0f) * 0.5f + 0.25f));
            }
        return e;
    };
    // the effects, drawn where they sound: a swell rising into its word, a throw's tail, an echo's repeats, a double's shadow
    for (auto& wd : words)
    {
        const float a = xAt (wd.t0), b = xAt (wd.t1);
        if (wd.tag.contains ("SWELL"))
        {
            Path p; const float s0 = xAt (jmax (0.0f, wd.t0 - 0.75f));
            p.startNewSubPath (s0, cy); p.lineTo (a, cy - maxA * 0.9f); p.lineTo (a, cy + maxA * 0.9f); p.closeSubPath();
            g.setGradientFill (ColourGradient (oxblood.withAlpha (0.0f), s0, cy, oxblood.withAlpha (0.28f), a, cy, false));
            g.fillPath (p);
        }
        if (wd.tag.contains ("SPACE"))
        {
            Path p; const float e1 = jmin (x0 + w, b + (x0 + w - b));
            p.startNewSubPath (b - 6.0f, cy - maxA * 0.85f); p.quadraticTo (b + (e1 - b) * 0.35f, cy - maxA * 0.25f, e1, cy);
            p.quadraticTo (b + (e1 - b) * 0.35f, cy + maxA * 0.25f, b - 6.0f, cy + maxA * 0.85f); p.closeSubPath();
            g.setGradientFill (ColourGradient (oxblood.withAlpha (0.32f), b, cy, oxblood.withAlpha (0.0f), e1, cy, false));
            g.fillPath (p);
        }
        if (wd.tag.contains ("ECHO"))
            for (int k = 1; k <= 3; ++k)
            {
                const float off = xAt (0.30f * (float) k) - x0, gain = std::pow (0.55f, (float) k);
                g.setColour (oxblood.withAlpha (0.30f * gain + 0.06f));
                for (float x = a; x < b; x += 1.5f)
                {
                    const float v = maxA * envAt ((x - x0) / w * length) * gain;
                    g.drawLine (x + off, cy - v, x + off, cy + v, 0.9f);
                }
            }
    }
    for (float x = x0 + 1.0f; x < x0 + w - 1.0f; x += 1.5f)
    {
        const float t = (x - x0) / w * length;
        const float v = envAt (t) * (0.55f + 0.45f * rng.nextFloat());
        const float a = jmax (0.4f, maxA * v);
        g.setColour (ink.withAlpha (0.72f));
        g.drawLine (x, cy - a, x, cy + a, 0.9f);
    }
    g.setColour (ink.withAlpha (0.3f));
    g.drawLine (x0, cy, x0 + w, cy, 0.5f);

    // the words, each where it is sung; the selected one highlighted like text, its effect printed above it
    const float wy = r.getY() + 44.0f, wh = 24.0f;
    const auto f = KintsugiFonts::serif (17.0f, false);
    std::vector<Rectangle<float>> boxes;
    for (auto& wd : words)   // each word over where it is sung, at least its own width, never touching the one before
    {
        const float a = xAt (wd.t0), b = xAt (wd.t1);
        auto box = Rectangle<float> (jmax (GlyphArrangement::getStringWidth (f, wd.text) + 10.0f, b - a), wh).withCentre ({ (a + b) * 0.5f, wy + wh * 0.5f });
        if (! boxes.empty() && box.getX() < boxes.back().getRight() + 5.0f) box.setX (boxes.back().getRight() + 5.0f);
        boxes.push_back (box);
    }
    for (size_t i = 0; i < words.size(); ++i)
    {
        auto& wd = words[i];
        auto box = boxes[i];
        const float cx = box.getCentreX();
        if (wd.selected)
        {
            g.setColour (amber.withAlpha (0.55f));
            g.fillRoundedRectangle (box, 2.5f);
            g.setColour (Colour (0xffc4561a).withAlpha (0.8f));
            g.drawRoundedRectangle (box, 2.5f, 0.9f);
            g.fillRect (box.getX() - 1.0f, box.getY() - 3.0f, 1.6f, box.getHeight() + 6.0f);   // the text cursor's ends
            g.fillRect (box.getRight() - 0.6f, box.getY() - 3.0f, 1.6f, box.getHeight() + 6.0f);
        }
        g.setFont (f);
        g.setColour (ink);
        g.drawText (wd.text, box, Justification::centred);
        if (wd.tag.isNotEmpty())
        {
            g.setColour (oxblood);
            const bool joinNext = i + 1 < words.size() && words[i + 1].tag == wd.tag;   // a run is underlined as one
            g.fillRect (box.getX() + (i > 0 && words[i - 1].tag == wd.tag ? -5.0f : 3.0f), box.getBottom() + 1.0f,
                        box.getWidth() - (joinNext ? 3.0f : 6.0f) + (i > 0 && words[i - 1].tag == wd.tag ? 8.0f : 0.0f) + (joinNext ? 5.0f : 0.0f), 1.6f);
            // one tag over a run of words with the same effect
            if (i == 0 || words[i - 1].tag != wd.tag)
            {
                size_t j = i; while (j + 1 < words.size() && words[j + 1].tag == wd.tag) ++j;
                const float tcx = (box.getX() + boxes[j].getRight()) * 0.5f;
                g.setFont (KintsugiFonts::serif (8.0f, true).withExtraKerningFactor (0.14f));
                g.drawText (wd.tag, Rectangle<float> (240.0f, 11.0f).withCentre ({ tcx, box.getY() - 7.0f }), Justification::centred);
            }
            // where the effect reaches into the waveform: a thin line down from the word
            g.setColour (oxblood.withAlpha (0.35f));
            g.drawLine (cx, box.getBottom() + 4.0f, cx, cy - maxA - 2.0f, 0.6f);
        }
    }
    // the play head
    const float px = xAt (playhead);
    g.setColour (Colour (0xffc4561a).withAlpha (0.85f));
    g.drawLine (px, r.getY() + 27.0f, px, r.getBottom() - 6.0f, 1.0f);
    Path tri; tri.addTriangle (px - 4.0f, r.getY() + 25.0f, px + 4.0f, r.getY() + 25.0f, px, r.getY() + 31.0f);
    g.fillPath (tri);
}

//==============================================================================
// Duality: the Apply plate
juce::Rectangle<float> ApplyKeys::keyBounds (int k) const
{
    if (row)   // the name on the left, then the keys side by side across the rest
    {
        const float label = 150.0f, gx = 18.0f, kh = 30.0f, n = (float) keys.size();
        const float kw = ((float) getWidth() - label - 18.0f - (n - 1.0f) * gx) / n;
        return { label + (float) k * (kw + gx), ((float) getHeight() - kh) * 0.5f, kw, kh };
    }
    const float kw = 80.0f, kh = 30.0f, gx = 12.0f, gy = 10.0f;
    const float x0 = ((float) getWidth() - 2.0f * kw - gx) * 0.5f, y0 = 50.0f;
    return { x0 + (float) (k % 2) * (kw + gx), y0 + (float) (k / 2) * (kh + gy), kw, kh };
}
void ApplyKeys::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) keys.size(); ++i)   // a key puts its effect on the selection and opens its settings; again turns it off
        if (keyBounds (i).contains (e.position))
        {
            const int k = keys[(size_t) i].second;
            if (edit == k && (onMask >> k & 1)) onMask &= ~(1 << k); else onMask |= 1 << k;
            edit = k; repaint(); if (onKey) onKey (k);
        }
}
void ApplyKeys::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    const Colour brassLite (0xfff0d998), brass (0xffc39b4e), brassDark (0xff6f5422), brassDeep (0xff3e2f14);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (b.translated (1.4f, 2.2f), 3.0f);
    g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.35f), b.getX(), b.getY(), brassDark.interpolatedWith (brass, 0.3f), b.getRight(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 3.0f);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.toNearestInt());
        Random rng (5521);
        for (int i = 0; i < (int) (b.getWidth() * b.getHeight() * 0.30f); ++i)
        {
            const Point<float> o (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * b.getHeight());
            const float l = 4.0f + rng.nextFloat() * 16.0f;
            g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.05f + 0.07f * rng.nextFloat()));
            g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.4f);
        }
    }
    g.setColour (Colour (0xfffff3cf).withAlpha (0.55f));
    g.drawRoundedRectangle (b.reduced (0.7f).translated (0.4f, 0.5f), 2.6f, 0.8f);
    g.setColour (brassDeep.withAlpha (0.85f));
    g.drawRoundedRectangle (b, 3.0f, 0.8f);
    for (auto pt : { Point<float> (7.0f, 7.0f), Point<float> (b.getRight() - 6.0f, 7.0f), Point<float> (7.0f, b.getBottom() - 6.0f), Point<float> (b.getRight() - 6.0f, b.getBottom() - 6.0f) })
    {
        g.setColour (brassDeep.withAlpha (0.5f));
        g.fillEllipse (Rectangle<float> (4.6f, 4.6f).withCentre (pt.translated (0.3f, 0.4f)));
        g.setGradientFill (ColourGradient (Colour (0xfffbe8b4), pt.x - 1.4f, pt.y - 1.4f, brassDark, pt.x + 2.2f, pt.y + 2.2f, true));
        g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (pt));
    }
    g.setFont (KintsugiFonts::serif (17.0f).withExtraKerningFactor (0.34f));
    {
        const auto title = row ? Rectangle<float> (18.0f, 0.0f, 112.0f, (float) getHeight()) : Rectangle<float> (0.0f, 14.0f, (float) getWidth(), 22.0f);
        g.setColour (brassLite.withAlpha (0.8f));
        g.drawText ("FOCUS", title.translated (0.0f, 0.7f), Justification::centred);
        g.setColour (brassDeep);
        g.drawText ("FOCUS", title, Justification::centred);
        g.setColour (brassDeep.withAlpha (0.75f));
        if (row) g.fillRect (138.0f, 12.0f, 0.9f, (float) getHeight() - 24.0f);
        else g.fillRect (14.0f, 40.0f, (float) getWidth() - 28.0f, 0.9f);
    }
    for (int i = 0; i < (int) keys.size(); ++i)
    {
        const int k = keys[(size_t) i].second;
        const char* label = keys[(size_t) i].first;
        const auto r = keyBounds (i);
        const bool on = (onMask >> k & 1) != 0;
        const auto cap = r.reduced (1.0f).translated (on ? 0.0f : -0.5f, on ? 1.4f : 0.0f);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.expanded (1.6f), 5.0f);
        if (! on) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (cap.translated (1.2f, 1.8f), 4.0f); }
        const float glow = on ? 1.0f : 0.0f;
        if (on)
        {
            const auto c = cap.getCentre();
            g.setGradientFill (ColourGradient (Colour (0xffffa040).withAlpha (0.62f), c.x, c.y, Colour (0xffffa040).withAlpha (0.0f), c.x + r.getWidth() * 0.8f, c.y, true));
            g.fillEllipse (cap.expanded (r.getWidth() * 0.4f, r.getHeight() * 0.6f));
        }
        g.setGradientFill (ColourGradient (Colour (0xff8f3126).interpolatedWith (Colour (0xffffb257), glow * 0.9f), cap.getX(), cap.getY(),
                                           Colour (0xff2a0705).interpolatedWith (Colour (0xffc4561a), glow * 0.9f), cap.getRight(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 4.0f);
        g.setColour (Colours::white.withAlpha (0.20f * (1.0f - 0.5f * glow)));
        g.fillRoundedRectangle (Rectangle<float> (cap.getWidth() - 8.0f, 3.0f).withPosition (cap.getX() + 4.0f, cap.getY() + 2.0f), 1.5f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (cap, 4.0f, 0.9f);
        if (k == edit)   // the effect whose settings the knobs show: a cream ring round its key
        {
            g.setColour (Colour (0xfff8f2de).withAlpha (0.95f));
            g.drawRoundedRectangle (r.expanded (3.2f), 6.0f, 1.6f);
        }
        g.setFont (KintsugiFonts::serif (10.5f, true).withExtraKerningFactor (0.12f));
        g.setColour (Colours::black.withAlpha (0.4f));
        g.drawText (label, cap.translated (0.5f, 0.7f), Justification::centred);
        g.setColour (on ? Colour (0xff2a1208) : Colour (0xffeae1c4).withAlpha (0.92f));
        g.drawText (label, cap, Justification::centred);
    }
}

//==============================================================================
juce::Rectangle<float> SpectrumWindow::plot() const
{
    const auto r = getLocalBounds().toFloat();
    return { r.getX() + 14.0f, r.getY() + 44.0f, r.getWidth() - 28.0f, r.getHeight() - 44.0f - 22.0f };
}
float SpectrumWindow::xOf (float hz) const { const auto p = plot(); return p.getX() + p.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
float SpectrumWindow::hzOf (float x) const { const auto p = plot(); return 20.0f * std::pow (1000.0f, (x - p.getX()) / p.getWidth()); }

void SpectrumWindow::mouseMove (const juce::MouseEvent& e)
{
    const float x = e.position.x, a = xOf (lowHz), b = xOf (highHz);
    setMouseCursor (std::abs (x - a) < 6.0f || std::abs (x - b) < 6.0f ? juce::MouseCursor::LeftRightResizeCursor
                    : (x > a && x < b ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::IBeamCursor));
}

void SpectrumWindow::mouseDown (const juce::MouseEvent& e)
{
    const float x = e.position.x, a = xOf (lowHz), b = xOf (highHz);
    grabLow = lowHz; grabHigh = highHz; grabX = x;
    if (std::abs (x - a) < 6.0f) drag = Drag::low;
    else if (std::abs (x - b) < 6.0f) drag = Drag::high;
    else if (x > a && x < b && e.mods.isAltDown()) drag = Drag::slide;   // (alt-drag inside: slide the whole range)
    else { drag = Drag::mark; anchorHz = juce::jlimit (minHz, maxHz, hzOf (x)); }
}

void SpectrumWindow::mouseDrag (const juce::MouseEvent& e)
{
    if (! onFocus) return;
    const float f = juce::jlimit (minHz, maxHz, hzOf (e.position.x));
    float lo = lowHz, hi = highHz;
    switch (drag)
    {
        case Drag::mark:  if (std::abs (e.position.x - grabX) < 3.0f) return; lo = juce::jmin (anchorHz, f); hi = juce::jmax (anchorHz, f); break;
        case Drag::low:   lo = juce::jmin (f, highHz / 1.25f); break;
        case Drag::high:  hi = juce::jmax (f, lowHz * 1.25f); break;
        case Drag::slide:
        {
            float k = f / juce::jlimit (minHz, maxHz, hzOf (grabX));
            k = juce::jlimit (minHz / grabLow, maxHz / grabHigh, k);
            lo = grabLow * k; hi = grabHigh * k; break;
        }
        case Drag::none: return;
    }
    if (hi / lo < 1.25f) hi = juce::jmin (maxHz, lo * 1.25f);   // (at least a third of an octave)
    onFocus (lo, hi);
}

void SpectrumWindow::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    const Colour ink (0xff2a2210), oxblood (0xff8f2a1e), amber (0xffffb347);
    g.setGradientFill (ColourGradient (Colour (0xfff4ecd0), r.getX(), r.getY(), Colour (0xffdccfa1), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.34f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 0.0f, 12.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.2f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 10.0f, 0.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colour (0xff3a2f14).withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

    const auto pl = plot();
    const float x0 = pl.getX(), w = pl.getWidth(), top = pl.getY(), bottom = pl.getBottom(), h = pl.getHeight();
    auto xOf = [this] (float hz) { return this->xOf (hz); };
    auto hzOf = [this] (float x) { return this->hzOf (x); };
    const bool live = ! spectrum.empty();
    if (live && ! quiet)   // the chart's scale follows the sound's level, slowly: its loudest band near the top
    {
        float m = -120.0f; for (auto v : spectrum) m = jmax (m, v);
        const float want = jlimit (-60.0f, 6.0f, std::ceil ((m + 4.0f) / 6.0f) * 6.0f);
        liveTop = liveTop < -200.0f ? want : liveTop + 0.08f * (want - liveTop);
    }
    const float dbTop = live ? liveTop : -18.0f, dbBottom = live ? liveTop - 78.0f : -84.0f;
    auto yOf = [&] (float db) { return top + h * (dbTop - db) / (dbTop - dbBottom); };

    // the mock-up's sound: a voice (pink-ish, its formants), two harsh rings (3.1 and 5.2 kHz), its S's around 7 kHz
    auto voice = [] (float hz)
    {
        const float l = std::log2 (hz / 1000.0f);
        float db = -40.0f - 4.5f * l - (hz < 120.0f ? 14.0f * std::log2 (120.0f / hz) : 0.0f) - (hz > 12000.0f ? 18.0f * std::log2 (hz / 12000.0f) : 0.0f);
        auto bump = [&] (float f, float gain, float width) { const float d = std::log2 (hz / f) / width; return gain * std::exp (-d * d); };
        db += bump (220.0f, 6.0f, 0.6f) + bump (550.0f, 5.0f, 0.5f) + bump (1250.0f, 4.0f, 0.45f) + bump (2600.0f, 3.0f, 0.4f);
        db += 0.9f * std::sin (hz * 0.0071f) + 0.6f * std::sin (hz * 0.0193f);   // (the comb of a sung note, softened)
        return db;
    };
    auto rings = [&] (float hz)
    {
        auto bump = [&] (float f, float gain, float width) { const float d = std::log2 (hz / f) / width; return gain * std::exp (-d * d); };
        return bump (3100.0f, 9.0f, 0.06f) + bump (5200.0f, 7.0f, 0.05f) + bump (930.0f, 5.0f, 0.07f);
    };
    auto esses = [&] (float hz) { const float d = std::log2 (hz / essHz) / 0.35f; return 8.0f * std::exp (-d * d); };

    // the header
    g.setFont (KintsugiFonts::serif (9.0f, false).withExtraKerningFactor (0.12f));
    g.setColour (ink.withAlpha (0.75f));
    g.drawText (source + (learning ? String::fromUTF8 ("  \xc2\xb7  LEARNING...") : learned ? String::fromUTF8 ("  \xc2\xb7  LEARNED SHAPE") : String()), Rectangle<float> (x0, r.getY() + 6.0f, w * 0.5f, 14.0f), Justification::centredLeft);
    g.drawText (status.isNotEmpty() ? status : String::fromUTF8 ("SMOOTHING \xe2\x88\x92" "2.6 dB   \xc2\xb7   DE-ESS \xe2\x88\x92" "3.4 dB"), Rectangle<float> (x0 + w * 0.5f, r.getY() + 6.0f, w * 0.5f, 14.0f), Justification::centredRight);
    if (! live && ! demo)   // nothing heard yet
    {
        g.setFont (KintsugiFonts::serif (11.0f).withExtraKerningFactor (0.14f));
        g.setColour (ink.withAlpha (0.45f));
        g.drawText ("PLAY SOMETHING TO SEE IT HERE", pl, Justification::centred);
    }
    g.setColour (ink.withAlpha (0.3f));
    g.fillRect (x0, r.getY() + 23.0f, w, 0.8f);

    // the focus, marked like Cubase's locators: outside it the chart is shaded; its two edges carry flags on a ruler
    // across the top, with their frequencies
    {
        const float a = xOf (jlimit (20.0f, 20000.0f, lowHz)), b = xOf (jlimit (20.0f, 20000.0f, highHz));
        g.setColour (ink.withAlpha (0.08f));
        g.fillRect (x0, top, a - x0, h); g.fillRect (b, top, x0 + w - b, h);
        g.setColour (oxblood.withAlpha (0.05f)); g.fillRect (a, top, b - a, h);
        const float ry = r.getY() + 24.0f;   // the ruler under the header
        g.setColour (oxblood.withAlpha (0.35f)); g.fillRect (a, ry, b - a, 5.0f);
        auto hzText = [] (float f) { return f >= 1000.0f ? String (f / 1000.0f, f < 10000.0f ? 1 : 0) + " k" : String (roundToInt (f)); };
        for (int k = 0; k < 2; ++k)
        {
            const float xx = k == 0 ? a : b;
            g.setColour (oxblood.withAlpha (0.85f));
            g.fillRect (xx - 0.5f, ry, 1.2f, bottom - ry);
            Path flag;   // a small pennant at the top of each edge, pointing into the range
            if (k == 0) { flag.startNewSubPath (xx, ry - 1.0f); flag.lineTo (xx + 9.0f, ry + 2.5f); flag.lineTo (xx, ry + 6.0f); }
            else        { flag.startNewSubPath (xx, ry - 1.0f); flag.lineTo (xx - 9.0f, ry + 2.5f); flag.lineTo (xx, ry + 6.0f); }
            flag.closeSubPath(); g.fillPath (flag);
            g.setFont (KintsugiFonts::serif (8.5f, false).withExtraKerningFactor (0.06f));
            g.drawText (hzText (k == 0 ? lowHz : highHz), Rectangle<float> (k == 0 ? xx + 11.0f : xx - 61.0f, ry + 6.0f, 50.0f, 11.0f),
                        k == 0 ? Justification::centredLeft : Justification::centredRight);
        }
    }
    // the grid
    g.setFont (KintsugiFonts::serif (8.5f, false).withExtraKerningFactor (0.08f));
    for (auto [hz, label] : { std::pair { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" },
                              { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
    {
        const float xx = xOf (hz);
        g.setColour (ink.withAlpha (0.1f)); g.fillRect (xx, top, 0.7f, h);
        g.setColour (ink.withAlpha (0.55f));
        g.drawText (label, Rectangle<float> (xx - 20.0f, bottom + 4.0f, 40.0f, 12.0f), Justification::centred);
    }
    // the S band
    {
        const float a = xOf (essHz * 0.8f), b = xOf (essHz * 1.25f);
        g.setColour (oxblood.withAlpha (0.06f)); g.fillRect (a, top, b - a, h);
        g.setColour (oxblood.withAlpha (0.6f));
        g.setFont (KintsugiFonts::serif (10.0f).withExtraKerningFactor (0.1f));
        g.drawText ("S", Rectangle<float> (a, top + 30.0f, b - a, 12.0f), Justification::centred);
    }

    // the curves: as it came in, the smooth shape it is held to, and as it goes out
    Path inP, outP, shapeP, cutTop;
    const int nx = (int) w;
    std::vector<float> inDb ((size_t) nx), outDb ((size_t) nx), cutDb ((size_t) nx);
    auto sample = [] (const std::vector<float>& a, float hz)   // (live: the processor's picture, 20 Hz .. 20 kHz on a log axis)
    {
        const float pos = jlimit (0.0f, (float) a.size() - 1.001f, (float) (a.size() - 1) * std::log (hz / 20.0f) / std::log (1000.0f));
        const int i0 = (int) pos; const float t = pos - (float) i0;
        return a[(size_t) i0] + t * (a[(size_t) i0 + 1] - a[(size_t) i0]);
    };
    if (! live && ! demo) return;
    for (int i = 0; i < nx; ++i)
    {
        const float hz = hzOf (x0 + (float) i);
        float shapeDb;
        if (live)
        {
            shapeDb = sample (shape, hz);
            inDb[(size_t) i] = quiet ? dbBottom : jmax (dbBottom, sample (spectrum, hz));   // (silence: a still line along the bottom)
            cutDb[(size_t) i] = quiet ? 0.0f : jmax (0.0f, sample (cut, hz));
            if (quiet) shapeDb = dbBottom;
        }
        else
        {
            shapeDb = voice (hz);
            inDb[(size_t) i] = shapeDb + rings (hz) + esses (hz);
            const bool inRange = hz >= lowHz && hz <= highHz;
            const float over = jmax (0.0f, inDb[(size_t) i] - shapeDb - 1.0f);
            cutDb[(size_t) i] = (inRange ? 0.8f * over * (hz > essHz * 0.8f && hz < essHz * 1.25f ? 0.4f : 1.0f) : 0.0f)
                              + 0.45f * esses (hz);
        }
        shapeDb = jlimit (dbBottom, dbTop, shapeDb);
        outDb[(size_t) i] = inDb[(size_t) i] - cutDb[(size_t) i];
        const float xx = x0 + (float) i;
        if (i == 0) { inP.startNewSubPath (xx, yOf (inDb[0])); outP.startNewSubPath (xx, yOf (outDb[0])); shapeP.startNewSubPath (xx, yOf (shapeDb)); }
        else { inP.lineTo (xx, yOf (inDb[(size_t) i])); outP.lineTo (xx, yOf (outDb[(size_t) i])); shapeP.lineTo (xx, yOf (shapeDb)); }
    }
    {   // the body of the sound, lightly filled
        Path fill (delta ? inP : outP); fill.lineTo (x0 + w, bottom); fill.lineTo (x0, bottom); fill.closeSubPath();
        g.setColour (ink.withAlpha (delta ? 0.04f : 0.09f)); g.fillPath (fill);
    }
    {   // what is taken away: oxblood between the two curves, amber where it is deepest
        for (int i = 0; i < nx; ++i)
        {
            const float c = cutDb[(size_t) i];
            if (c < 0.3f) continue;
            const float xx = x0 + (float) i, y0 = yOf (inDb[(size_t) i]), y1 = yOf (outDb[(size_t) i]);
            g.setColour (oxblood.interpolatedWith (Colour (0xffd2560f), jlimit (0.0f, 1.0f, c / 8.0f)).withAlpha (delta ? 0.9f : 0.7f));
            g.fillRect (xx, y0, 1.0f, y1 - y0);
        }
    }
    const float dash[] = { 4.0f, 3.0f };
    {
        PathStrokeType st (0.9f); Path dashed; st.createDashedStroke (dashed, shapeP, dash, 2);
        g.setColour (ink.withAlpha (0.45f)); g.fillPath (dashed);
    }
    g.setColour (ink.withAlpha (delta ? 0.25f : 0.35f)); g.strokePath (inP, PathStrokeType (0.7f));
    if (! delta) { g.setColour (ink.withAlpha (0.9f)); g.strokePath (outP, PathStrokeType (1.3f)); }

    // the cuts again, hanging from the top edge like a meter: how deep, where
    for (int i = 0; i < nx; ++i)
    {
        const float c = cutDb[(size_t) i];
        if (c < 0.3f) continue;
        const float xx = x0 + (float) i, d = jmin (26.0f, c * 2.6f);
        g.setGradientFill (ColourGradient (amber.withAlpha (0.9f), xx, top, oxblood.withAlpha (0.0f), xx, top + d + 2.0f, false));
        g.fillRect (xx, top, 1.0f, d);
    }
    // the legend
    g.setFont (KintsugiFonts::serif (8.5f, false).withExtraKerningFactor (0.1f));
    g.setColour (ink.withAlpha (0.6f));
    g.drawText (delta ? String ("DELTA: ONLY WHAT IS TAKEN AWAY") : String::fromUTF8 ("\xe2\x80\x94 OUT    - - SHAPE    \xe2\x96\xae TAKEN AWAY"),
                Rectangle<float> (x0 + w - 260.0f, bottom - 14.0f, 254.0f, 12.0f), Justification::centredRight);
}

void IRWindow::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    const Colour ink (0xff2a2210);
    g.setGradientFill (ColourGradient (Colour (0xfff4ecd0), r.getX(), r.getY(), Colour (0xffd9cc9c), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.38f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 0.0f, 12.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.22f), 0.0f, 0.0f, Colours::black.withAlpha (0.0f), 10.0f, 0.0f, false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colour (0xff3a2f14).withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

    const float pad = 11.0f, x0 = r.getX() + pad, w = r.getWidth() - 2 * pad;
    // the impulse response's name, in the same size as the rest of the panel's lettering
    g.setColour (ink);
    auto f = KintsugiFonts::serif (12.5f, false).withExtraKerningFactor (0.04f);
    while (GlyphArrangement::getStringWidth (f, name) > w && f.getHeight() > 8.0f) f = f.withHeight (f.getHeight() - 0.5f);
    g.setFont (f);
    g.drawText (name, Rectangle<float> (x0, r.getY() + 7.0f, w, 16.0f), Justification::centred);
    g.setColour (ink.withAlpha (0.35f));
    g.fillRect (x0, r.getY() + 26.0f, w, 0.8f);

    // its decay, drawn left to right with the level above and below a centre line
    Random rng (7);
    const float cy = r.getY() + 50.0f, maxA = 17.0f;
    g.setColour (ink.withAlpha (0.8f));
    if (! peaks.empty())
        for (float x = x0 + 1.0f; x < x0 + w - 1.0f; x += 1.5f)
        {
            const float tt = (x - x0) / w;
            const float v = peaks[(size_t) juce::jlimit (0, (int) peaks.size() - 1, (int) (tt * (float) peaks.size()))];
            const float a = juce::jmax (0.4f, maxA * v);
            g.drawLine (x, cy - a, x, cy + a, 0.9f);
        }
    else
    for (float x = x0 + 1.0f; x < x0 + w - 1.0f; x += 1.5f)
    {
        const float tt = (x - x0) / w;
        const float env = std::exp (-tt * 4.4f);
        const float spike = rng.nextFloat() < 0.35f ? 1.0f : 0.25f + 0.5f * rng.nextFloat();
        const float a = juce::jmax (0.4f, maxA * env * spike * (tt < 0.03f ? 0.4f : 1.0f));
        g.drawLine (x, cy - a, x, cy + a, 0.9f);
    }
    g.setColour (ink.withAlpha (0.35f));
    g.drawLine (x0, cy, x0 + w, cy, 0.5f);
    g.fillRect (x0, r.getY() + 74.0f, w, 0.8f);

    // the details of the file: length, sample rate, channels
    g.setFont (KintsugiFonts::serif (9.0f, false).withExtraKerningFactor (0.10f));
    float yy = r.getY() + 80.0f;
    for (auto& [label, value] : std::vector<std::pair<String, String>> { { "LENGTH", length }, { "RATE", rate }, { "FORMAT", channels } })
    {
        g.setColour (ink.withAlpha (0.65f));
        g.drawText (label, Rectangle<float> (x0, yy, w * 0.5f, 14.0f), Justification::centredLeft);
        g.setColour (ink);
        g.drawText (value, Rectangle<float> (x0 + w * 0.4f, yy, w * 0.6f, 14.0f), Justification::centredRight);
        yy += 15.0f;
    }
}

void VUMeter::resized() { renderFace(); }

void VUMeter::tick (float dt)
{
    // A real VU movement: a spring-mass needle that takes about 300 ms to settle, with a hint of overshoot
    const float vu = direct ? directVU : 10.0f * std::log10 (target + 1e-12f) + 18.0f;   // -18 dBFS RMS = 0 VU
    const float goal = juce::jlimit (-0.035f, 1.06f, vuProportion (vu));
    constexpr int sub = 4;
    const float h = dt / sub;
    for (int i = 0; i < sub; ++i)
    {
        // the replacement movement is a touch less damped: it swings past the mark a little more
        const float acc = (variant == 0 ? 115.0f : 128.0f) * (goal - pos) - (variant == 0 ? 18.5f : 14.0f) * vel;
        vel += acc * h;
        pos += vel * h;
    }
    pos = juce::jlimit (-0.04f, 1.08f, pos);   // the end stops
    repaint();
}

void VUMeter::renderFace()
{
    using namespace juce;
    const float scale = 2.0f;
    face = Image (Image::ARGB, jmax (1, (int) (getWidth() * scale)), jmax (1, (int) (getHeight() * scale)), true);
    Graphics g (face);
    g.addTransform (AffineTransform::scale (scale));
    const auto geo = vuGeometry (getLocalBounds().toFloat());

    // The meter body stands proud of the plate: a soft, wide contact shadow
    for (int i = 1; i <= 9; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.055f));
        g.fillRoundedRectangle (geo.bezel.translated (1.2f + i * 0.45f, 2.0f + i * 0.7f).expanded (i * 0.35f), 8.0f);
    }
    if (edge)
    {
        // an edgewise meter: a horizontal ruler with a vertical red needle, in a thin cream bezel
        const auto b = getLocalBounds().toFloat().reduced (0.8f);
        const auto f = b.reduced (2.6f);
        g.setGradientFill (ColourGradient (Colour (0xfffaf3dc), b.getX(), b.getY(), Colour (0xffc9bd98), b.getRight(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 3.6f);
        g.setColour (Colour (0xff4a3f28).withAlpha (0.8f));
        g.drawRoundedRectangle (b, 3.6f, 0.7f);
        g.setColour (Colour (0xff1a1710));
        g.fillRoundedRectangle (f.expanded (0.7f), 2.4f);
        g.setGradientFill (ColourGradient (Colour (0xfff6edc8), f.getCentreX(), f.getBottom(), Colour (0xffe6d8a6), f.getX(), f.getY(), true));
        g.fillRoundedRectangle (f, 2.0f);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (f.toNearestInt());
        Random rng (label.hashCode() + 9);
        for (int i = 0; i < (int) (f.getWidth() * f.getHeight() * 0.4f); ++i)   // paper grain
        {
            const Point<float> q (f.getX() + rng.nextFloat() * f.getWidth(), f.getY() + rng.nextFloat() * f.getHeight());
            g.setColour ((rng.nextBool() ? Colours::white : Colour (0xff6b5228)).withAlpha (0.04f + 0.04f * rng.nextFloat()));
            g.fillRect (Rectangle<float> (0.5f, 0.5f).withCentre (q));
        }
        const float fw = f.getWidth(), fh = f.getHeight();
        // the dark lamp-housing strip along the top of the window
        g.setGradientFill (ColourGradient (Colour (0xff2e241b), 0.0f, f.getY(), Colour (0xff5a4a3a), 0.0f, f.getY() + fh * 0.14f, false));
        g.fillRect (f.getX(), f.getY(), fw, fh * 0.13f);
        g.setColour (Colour (0xffa59a88).withAlpha (0.55f));
        for (auto [px, pw] : { std::pair { 0.30f, 0.14f }, std::pair { 0.56f, 0.20f }, std::pair { 0.86f, 0.10f } })
            g.fillRect (f.getX() + fw * px, f.getY() + fh * 0.05f, fw * pw, 1.0f);

        const Colour ink (0xff1d1a16), red (0xffbf3322);
        const float x0 = f.getX() + fw * 0.145f, x1 = f.getX() + fw * 0.875f;
        auto X = [&] (float vu) { return x0 + (vuProportion (vu) - vuProportion (-20.0f)) / (vuProportion (3.0f) - vuProportion (-20.0f)) * (x1 - x0); };
        const float yb = f.getY() + fh * 0.545f;      // the ruler's baseline
        const float tallH = fh * 0.17f, shortH = fh * 0.085f;
        const float labelY = f.getY() + fh * 0.30f;
        g.setFont (Font (FontOptions().withHeight (6.4f).withStyle ("Bold")));
        for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
        {
            const String t = vu > 0 ? "+" + String ((int) vu) : String ((int) vu);
            g.setColour (vu > 0.0f ? red : ink);
            g.drawText (t, Rectangle<float> (14.0f, 8.0f).withCentre ({ X (vu), labelY }), Justification::centred);
        }
        // the ruler: long ticks at the numbered marks, short ones between, a heavy baseline, a solid red zone
        g.setColour (ink);
        for (int i = 0; i <= 40; ++i)
        {
            const float vu = -20.0f + (float) i * 0.5f;
            const bool numbered = vu == -20.0f || vu == -10.0f || vu == -7.0f || vu == -5.0f || vu == -3.0f || vu == -2.0f || vu == -1.0f || vu == 0.0f;
            if (vu > 0.0f) break;
            if (! numbered && std::fmod (vu + 20.0f, 1.0f) != 0.0f && vu > -10.0f) continue;   // keep it uncluttered
            if (! numbered && vu < -10.0f && std::fmod (vu + 20.0f, 2.5f) != 0.0f) continue;
            if (! numbered && vu >= -10.0f && vu < -7.0f && std::fmod (vu + 20.0f, 1.0f) != 0.0f) continue;
            g.fillRect (X (vu) - 0.5f, yb - (numbered ? tallH : shortH), 1.0f, numbered ? tallH : shortH);
        }
        g.fillRect (x0 - 0.5f, yb, X (0.0f) - x0 + 1.0f, 1.5f);
        g.setColour (red);
        g.fillRect (X (0.0f), yb - tallH * 0.62f, X (3.0f) - X (0.0f), tallH * 0.62f + 1.5f);
        for (float vu : { 1.0f, 2.0f, 3.0f })
            g.fillRect (X (vu) - 0.5f, yb - tallH, 1.0f, tallH * 0.4f);
        // percentage scale under the ruler
        g.setColour (ink.withAlpha (0.65f));
        g.setFont (Font (FontOptions().withHeight (4.8f)));
        const float py = yb + fh * 0.155f;
        const float xp0 = X (-20.0f), xp1 = X (0.0f);
        for (int pc : { 0, 20, 40, 60, 80, 100 })
            g.drawText (String (pc), Rectangle<float> (12.0f, 6.0f).withCentre ({ xp0 + (float) pc / 100.0f * (xp1 - xp0), py }), Justification::centred);
        for (int pc : { 10, 30, 50, 70, 90 })
            g.fillEllipse (Rectangle<float> (1.2f, 1.2f).withCentre ({ xp0 + (float) pc / 100.0f * (xp1 - xp0), py }));
        // V U at both ends
        g.setFont (Font (FontOptions().withHeight (6.0f).withStyle ("Bold")));
        g.setColour (Colour (0xff4a3a22));
        g.drawText ("V", Rectangle<float> (f.getX() + fw * 0.035f, yb - 10.0f, 8.0f, 8.0f), Justification::centred);
        g.drawText ("U", Rectangle<float> (f.getX() + fw * 0.035f, yb - 3.0f, 8.0f, 8.0f), Justification::centred);
        g.setColour (red);
        g.drawText ("V", Rectangle<float> (f.getRight() - fw * 0.035f - 8.0f, yb - 10.0f, 8.0f, 8.0f), Justification::centred);
        g.drawText ("U", Rectangle<float> (f.getRight() - fw * 0.035f - 8.0f, yb - 3.0f, 8.0f, 8.0f), Justification::centred);
        g.setFont (Font (FontOptions().withHeight (4.4f).withStyle ("Bold")).withExtraKerningFactor (0.12f));
        g.setColour (ink.withAlpha (0.6f));
        g.drawText ("RELUCTANT ASTRONAUT", Rectangle<float> (f.getX() + fw * 0.05f, f.getBottom() - fh * 0.2f, fw * 0.6f, 6.0f), Justification::centredLeft);
        g.drawText (label == "L" ? "LEFT" : "RIGHT", Rectangle<float> (f.getRight() - fw * 0.30f, f.getBottom() - fh * 0.2f, fw * 0.25f, 6.0f), Justification::centredRight);
        // the glass: a fine lit edge along the top of the window
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawLine (f.getX() + 1.0f, f.getBottom() - 0.5f, f.getRight() - 1.0f, f.getBottom() - 0.5f, 0.7f);
        return;
    }
    if (variant == 0)
    {
        // Moulded cream bakelite: a rounded outer edge, a flat top, then a chamfered step down into the
        // window. Lit from the upper left: each slope is bright or dark depending on which way it faces.
        const auto b = geo.bezel;
        const auto flat = b.reduced (2.6f);
        const auto wallTop = geo.face.expanded (4.6f);
        const Colour cLite (0xfffbf3dc), cMid (0xffe2d3ac), cDark (0xff9d8656), cDeep (0xff6e5a34);

        // rounded outer edge
        g.setGradientFill (ColourGradient (cLite, b.getX(), b.getY(), cDeep, b.getRight(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 8.0f);
        // flat top
        g.setGradientFill (ColourGradient (cMid.brighter (0.06f), flat.getX(), flat.getY(), cMid.darker (0.12f), flat.getRight(), flat.getBottom(), false));
        g.fillRoundedRectangle (flat, 6.0f);
        // aged: yellowed toward the edges, a little grime
        g.setGradientFill (ColourGradient (Colour (0x009a7434), b.getCentreX(), b.getCentreY(), Colour (0x389a7434), b.getRight(), b.getBottom(), true));
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawRoundedRectangle (b.reduced (0.9f).translated (-0.2f, -0.2f), 7.5f, 0.7f);   // highlight on the rounded edge
        g.setColour (cDeep.withAlpha (0.7f));
        g.drawRoundedRectangle (b, 8.0f, 0.8f);

        // the chamfered wall down into the window: the upper and left slopes face away from the light (dark),
        // the lower and right slopes face it (bright)
        {
            const auto o = wallTop, in = geo.face.expanded (1.2f);
            Path t, l, r, btm;
            t.addQuadrilateral (o.getX(), o.getY(), o.getRight(), o.getY(), in.getRight(), in.getY(), in.getX(), in.getY());
            l.addQuadrilateral (o.getX(), o.getY(), in.getX(), in.getY(), in.getX(), in.getBottom(), o.getX(), o.getBottom());
            r.addQuadrilateral (o.getRight(), o.getY(), o.getRight(), o.getBottom(), in.getRight(), in.getBottom(), in.getRight(), in.getY());
            btm.addQuadrilateral (o.getX(), o.getBottom(), in.getX(), in.getBottom(), in.getRight(), in.getBottom(), o.getRight(), o.getBottom());
            g.setColour (cDark.darker (0.25f)); g.fillPath (t);
            g.setColour (cDark);                g.fillPath (l);
            g.setColour (cMid.brighter (0.1f)); g.fillPath (r);
            g.setColour (cLite);                g.fillPath (btm);
            g.setColour (Colour (0xff3d3018).withAlpha (0.35f));   // grime packed into the corners of the step
            g.drawRoundedRectangle (o, 3.5f, 0.9f);
        }
        g.setColour (Colour (0xff0e0c0a));
        g.fillRoundedRectangle (geo.face.expanded (1.2f), 2.5f);   // black gasket around the glass

        Random rng (label.hashCode());
        for (int i = 0; i < 7; ++i)
        {
            const Point<float> p0 (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * 4.0f + (rng.nextBool() ? 0.0f : b.getHeight() - 5.0f));
            g.setColour ((rng.nextBool() ? Colour (0xff3d3018).withAlpha (0.2f) : Colours::white.withAlpha (0.35f)));
            g.drawLine ({ p0, p0.translated ((rng.nextFloat() - 0.5f) * 14.0f, (rng.nextFloat() - 0.5f) * 3.0f) }, 0.4f);
        }
    }
    else
    {
        // the replacement: a chrome bezel, a little tarnished, held by two small screws
        g.setGradientFill (ColourGradient (Colour (0xffe4e4de), geo.bezel.getX(), geo.bezel.getY(),
                                           Colour (0xff5d5e59), geo.bezel.getRight(), geo.bezel.getBottom(), false));
        g.fillRoundedRectangle (geo.bezel, 4.0f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), geo.bezel.getX(), geo.bezel.getCentreY(),
                                           Colour (0x30604a20), geo.bezel.getRight(), geo.bezel.getCentreY(), false));
        g.fillRoundedRectangle (geo.bezel, 4.0f);
        g.setColour (Colour (0xff2a2a27));
        g.drawRoundedRectangle (geo.bezel, 4.0f, 0.9f);
        g.setColour (Colour (0xff141412));
        g.fillRoundedRectangle (geo.face.expanded (1.6f), 3.0f);   // black gasket
        for (auto pt : { Point<float> (geo.bezel.getX() + 3.6f, geo.bezel.getY() + 3.6f),
                         Point<float> (geo.bezel.getRight() - 3.6f, geo.bezel.getBottom() - 3.6f) })
        {
            g.setGradientFill (ColourGradient (Colour (0xfff0f0ea), pt.x - 1.6f, pt.y - 1.6f, Colour (0xff55564f), pt.x + 1.6f, pt.y + 1.6f, false));
            g.fillEllipse (Rectangle<float> (3.4f, 3.4f).withCentre (pt));
            g.setColour (Colour (0xff2a2a27));
            g.drawLine ({ pt.translated (-1.2f, 0.9f), pt.translated (1.2f, -0.9f) }, 0.6f);
        }
    }

    // Warm, lamp-lit face: brightest low in the middle where the bulbs sit
    const auto f = geo.face;
    {
        // the original's bulbs are warm and its face has yellowed; the replacement is paler, its lamp a little cooler
        ColourGradient lamp (variant == 0 ? Colour (0xfff5e0a6) : Colour (0xfffbf3d8), f.getCentreX(), f.getBottom() - f.getHeight() * 0.2f,
                             variant == 0 ? Colour (0xffc99d55) : Colour (0xffd7c9a0), f.getX(), f.getY(), true);
        g.setGradientFill (lamp);
        g.fillRoundedRectangle (f, 3.0f);
    }
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (f.toNearestInt());
    {
        // the face is printed card: a fine, slightly uneven paper texture
        Random rng (label.hashCode() + 5);
        for (int i = 0; i < (int) (f.getWidth() * f.getHeight() * 0.6f); ++i)
        {
            const Point<float> q (f.getX() + rng.nextFloat() * f.getWidth(), f.getY() + rng.nextFloat() * f.getHeight());
            g.setColour ((rng.nextBool() ? Colours::white : Colour (0xff6b5228)).withAlpha (0.05f + 0.05f * rng.nextFloat()));
            g.fillRect (Rectangle<float> (0.5f, 0.5f).withCentre (q));
        }
        // the lamps sit low behind the face: a warm pool of light, falling off toward the top corners
        g.setGradientFill (ColourGradient (Colour (0x30ffd27a), f.getCentreX(), f.getBottom(), Colour (0x00ffd27a), f.getCentreX(), f.getY(), false));
        g.fillRect (f);
        g.setGradientFill (ColourGradient (Colour (0x00000000), f.getCentreX(), f.getCentreY() + 6.0f,
                                           Colour (0x3a2a1a08), f.getX() - 4.0f, f.getY() - 4.0f, true));
        g.fillRect (f);
    }

    const auto c = geo.pivot;
    const float r = geo.radius;
    const Colour ink (0xff1d1a16), red (0xffb3261b);

    // Scale arc: black up to 0 VU, red above
    auto arc = [&] (float from, float to, float rad, float thick, Colour col)
    {
        Path p;
        p.addCentredArc (c.x, c.y, rad, rad, 0.0f, vuAngle (vuProportion (from)), vuAngle (vuProportion (to)), true);
        g.setColour (col);
        g.strokePath (p, PathStrokeType (thick));
    };
    auto txt = [this] (float size, bool bold)
    {
        return variant == 0 ? KintsugiFonts::serif (size, bold)
                            : Font (FontOptions().withHeight (size * 1.05f).withStyle (bold ? "Bold" : "Regular"));
    };
    arc (-20.0f, 0.0f, r * 0.80f, variant == 0 ? 1.0f : 0.8f, ink);
    arc (0.0f, 3.0f, r * 0.80f, variant == 0 ? 1.0f : 0.8f, red);
    if (variant == 0)
        arc (0.0f, 3.0f, r * 0.825f, 3.2f, red);
    else
        arc (0.0f, 3.0f, r * 0.845f, 5.0f, red.withAlpha (0.85f));   // a broader red band

    for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float a = vuAngle (vuProportion (vu));
        const bool major = vu == -20.0f || vu == -10.0f || vu == -7.0f || vu == -5.0f || vu == -3.0f || vu >= -1.0f;
        g.setColour (vu > 0.0f ? red : ink);
        g.drawLine ({ c.getPointOnCircumference (r * 0.80f, a), c.getPointOnCircumference (r * (major ? 0.88f : 0.85f), a) }, major ? 1.2f : 0.9f);
        if (vu == -20.0f || vu == -10.0f || vu == -7.0f || vu == -5.0f || vu == -3.0f || vu == 0.0f || vu == 3.0f || vu == -1.0f || vu == 1.0f)
        {
            const String t = vu > 0 ? "+" + String ((int) vu) : String ((int) vu);
            g.setFont (txt (vu == 0.0f ? 8.5f : 7.5f, vu == 0.0f));
            g.drawText (t, Rectangle<float> (22.0f, 10.0f).withCentre (c.getPointOnCircumference (r * 0.95f, a)), Justification::centred);
        }
    }
    // the small percentage marks under the arc: dots on the original, short ticks on the replacement
    for (int i = 0; i <= 10; ++i)
    {
        const float a = vuAngle ((float) i / 10.0f);
        g.setColour (ink.withAlpha (0.7f));
        if (variant == 0)
            g.fillEllipse (Rectangle<float> (1.4f, 1.4f).withCentre (c.getPointOnCircumference (r * 0.74f, a)));
        else
            g.drawLine ({ c.getPointOnCircumference (r * 0.72f, a), c.getPointOnCircumference (r * 0.76f, a) }, 0.6f);
    }

    g.setColour (ink);
    if (variant == 0)
    {
        g.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.1f));
        g.drawText ("VU", Rectangle<float> (40.0f, 16.0f).withCentre ({ c.x, f.getY() + f.getHeight() * 0.60f }), Justification::centred);
    }
    else
    {
        g.setFont (txt (12.5f, true).withExtraKerningFactor (0.05f));
        g.drawText ("VU", Rectangle<float> (40.0f, 16.0f).withCentre ({ c.x, f.getY() + f.getHeight() * 0.58f }), Justification::centred);
    }
    g.setFont (txt (8.0f, true).withExtraKerningFactor (0.1f));
    g.drawText (label, Rectangle<float> (f.getRight() - 18.0f, f.getBottom() - 15.0f, 12.0f, 10.0f), Justification::centred);
    if (variant == 0)
    {
        g.setColour (red.withAlpha (0.85f));
        g.drawText ("PEAK", Rectangle<float> (f.getX() + 6.0f, f.getBottom() - 15.0f, 30.0f, 10.0f), Justification::centredLeft);
    }
    else
    {
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (txt (5.6f, false).withExtraKerningFactor (0.12f));
        g.drawText ("TYPE 41-B", Rectangle<float> (f.getX() + 5.0f, f.getBottom() - 14.0f, 40.0f, 9.0f), Justification::centredLeft);
    }

    // age on the original: the face has browned a little near the bulbs' heat, at the top
    if (variant == 0)
    {
        g.setGradientFill (ColourGradient (Colour (0x26603c10), f.getCentreX(), f.getY(), Colour (0x00603c10), f.getCentreX(), f.getY() + f.getHeight() * 0.5f, false));
        g.fillRect (f);
    }
}

void VUMeter::paint (juce::Graphics& g)
{
    using namespace juce;
    g.drawImage (face, getLocalBounds().toFloat());
    const auto geo = vuGeometry (getLocalBounds().toFloat());
    const auto f = geo.face;
    if (edge)
    {
        Graphics::ScopedSaveState ss (g);
        const auto ef = getLocalBounds().toFloat().reduced (0.8f).reduced (2.6f);
        g.reduceClipRegion (ef.toNearestInt());
        const float fw = ef.getWidth(), fh = ef.getHeight();
        const float x0 = ef.getX() + fw * 0.145f, x1 = ef.getX() + fw * 0.875f;
        const float span = vuProportion (3.0f) - vuProportion (-20.0f);
        const float prop = jlimit (-0.04f, 1.08f, pos);
        // pos is the meter's own 0..1 travel (-20 to +3 VU)
        const float x = x0 + (prop - vuProportion (-20.0f)) / span * (x1 - x0);
        const float yTop = ef.getY() + fh * 0.15f, yBot = ef.getY() + fh * 0.545f + fh * 0.22f;
        g.setColour (Colours::black.withAlpha (0.12f));
        g.drawLine (x + 1.2f, yTop, x + 1.2f, yBot, 1.2f);       // soft shadow on the card
        g.setColour (Colour (0xffd8452a));
        g.drawLine (x, yTop, x, yBot, 1.3f);
        return;
    }
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (f.toNearestInt());
        const float a = vuAngle (pos);
        const auto tip  = geo.pivot.getPointOnCircumference (geo.radius * 0.91f, a);
        const auto mid  = geo.pivot.getPointOnCircumference (geo.radius * 0.62f, a);
        const auto base = geo.pivot.getPointOnCircumference (geo.radius * 0.30f, a);

        // the needle floats a few millimetres above the face: a soft shadow, offset down-right
        for (auto [off, al, w] : { std::tuple { 2.6f, 0.08f, 2.6f }, std::tuple { 2.0f, 0.12f, 1.6f } })
        {
            g.setColour (Colours::black.withAlpha (al));
            g.drawLine ({ base.translated (off * 0.7f, off), tip.translated (off * 0.7f, off) }, w);
        }
        // a tapered needle: a stiffer black shaft that thins to a fine tip
        {
            const Point<float> dir ((tip.x - base.x), (tip.y - base.y));
            const float len = dir.getDistanceFromOrigin();
            const Point<float> n (-dir.y / len, dir.x / len);
            Path needle;
            needle.startNewSubPath (base + n * 0.9f);
            needle.lineTo (mid + n * 0.55f);
            needle.lineTo (tip + n * 0.18f);
            needle.lineTo (tip - n * 0.18f);
            needle.lineTo (mid - n * 0.55f);
            needle.lineTo (base - n * 0.9f);
            needle.closeSubPath();
            g.setColour (Colour (0xff141210));
            g.fillPath (needle);
            g.setColour (Colours::white.withAlpha (0.25f));   // the lit edge of the shaft
            g.drawLine ({ base + n * 0.7f, mid + n * 0.4f }, 0.35f);
        }
        if (variant == 1)
        {
            g.setColour (Colour (0xffc0281a));
            g.drawLine ({ geo.pivot.getPointOnCircumference (geo.radius * 0.74f, a), tip }, 1.4f);
        }

        // the moulded pivot housing: domed, with a lit top edge and a little zero-adjust screw
        Path cover;
        const float rc = geo.radius * 0.40f;
        cover.addCentredArc (geo.pivot.x, geo.pivot.y, rc, rc, 0.0f, -1.6f, 1.6f, true);
        cover.closeSubPath();
        g.setColour (Colours::black.withAlpha (0.3f));
        g.fillPath (cover, AffineTransform::translation (0.8f, 1.6f).scaled (1.0f, 1.0f));
        g.setGradientFill (ColourGradient (Colour (0xff3a342e), geo.pivot.x - rc * 0.4f, geo.pivot.y - rc,
                                           Colour (0xff0b0a09), geo.pivot.x + rc * 0.5f, geo.pivot.y - rc * 0.2f, false));
        g.fillPath (cover);
        {
            Path rim;
            rim.addCentredArc (geo.pivot.x, geo.pivot.y, rc - 0.6f, rc - 0.6f, 0.0f, -1.45f, 0.35f, true);
            g.setColour (Colours::white.withAlpha (0.28f));
            g.strokePath (rim, PathStrokeType (0.7f));
        }
        {
            const Point<float> sc (geo.pivot.x, f.getBottom() - 4.2f);
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillEllipse (Rectangle<float> (5.4f, 5.4f).withCentre (sc.translated (0.3f, 0.5f)));
            g.setGradientFill (ColourGradient (Colour (0xffcfd0cb), sc.x - 1.8f, sc.y - 1.8f, Colour (0xff3f403c), sc.x + 2.2f, sc.y + 2.2f, false));
            g.fillEllipse (Rectangle<float> (4.8f, 4.8f).withCentre (sc));
            g.setColour (Colour (0xff1a1a18));
            g.drawLine ({ sc.translated (-1.6f, 0.6f), sc.translated (1.6f, -0.6f) }, 0.8f);
        }

        // depth: the bezel casts a shadow down onto the face along its top and left edges
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.42f), f.getX(), f.getY(),
                                           Colours::black.withAlpha (0.0f), f.getX(), f.getY() + 10.0f, false));
        g.fillRect (f);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.32f), f.getX(), f.getY(),
                                           Colours::black.withAlpha (0.0f), f.getX() + 8.0f, f.getY(), false));
        g.fillRect (f);

        // the glass: slightly domed. A broad soft reflection from the upper left, a sharper window-light
        // streak, a bright rim where the glass meets the gasket, and the odd speck of dust
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.20f), f.getX() + f.getWidth() * 0.18f, f.getY() + f.getHeight() * 0.12f,
                                           Colours::white.withAlpha (0.0f), f.getX() + f.getWidth() * 0.62f, f.getY() + f.getHeight() * 0.75f, true));
        g.fillRect (f);
        {
            Path streak;
            streak.startNewSubPath (f.getX() + f.getWidth() * 0.06f, f.getBottom());
            streak.lineTo (f.getX() + f.getWidth() * 0.30f, f.getY());
            streak.lineTo (f.getX() + f.getWidth() * 0.40f, f.getY());
            streak.lineTo (f.getX() + f.getWidth() * 0.16f, f.getBottom());
            streak.closeSubPath();
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.13f), f.getX(), f.getY(),
                                               Colours::white.withAlpha (0.02f), f.getX(), f.getBottom(), false));
            g.fillPath (streak);
            Path thin;
            thin.startNewSubPath (f.getX() + f.getWidth() * 0.46f, f.getY());
            thin.lineTo (f.getX() + f.getWidth() * 0.50f, f.getY());
            thin.lineTo (f.getX() + f.getWidth() * 0.30f, f.getBottom());
            thin.lineTo (f.getX() + f.getWidth() * 0.27f, f.getBottom());
            thin.closeSubPath();
            g.setColour (Colours::white.withAlpha (0.07f));
            g.fillPath (thin);
        }
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawLine (f.getX() + 3.0f, f.getBottom() - 0.6f, f.getRight() - 2.0f, f.getBottom() - 0.6f, 0.6f);   // rim catching light
        g.drawLine (f.getRight() - 0.6f, f.getY() + 3.0f, f.getRight() - 0.6f, f.getBottom() - 2.0f, 0.5f);
        Random dust (label.hashCode() + 9);
        for (int i = 0; i < 5; ++i)
        {
            g.setColour (Colours::white.withAlpha (0.18f + 0.15f * dust.nextFloat()));
            g.fillEllipse (Rectangle<float> (0.7f, 0.7f).withCentre ({ f.getX() + dust.nextFloat() * f.getWidth(), f.getY() + dust.nextFloat() * f.getHeight() }));
        }
    }
}

//==============================================================================
DrumWindow::DrumWindow (juce::StringArray i) : items (std::move (i))
{
    setInterceptsMouseClicks (false, false);
}

void DrumWindow::tick()
{
    if (std::abs (target - pos) < 0.002f) { if (pos != target) { pos = target; repaint(); } return; }
    pos += (target - pos) * 0.22f;   // the drum turns quickly, then settles into its detent
    repaint();
}

void DrumWindow::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto b = getLocalBounds().toFloat();
    const auto ap = b.reduced (2.0f);          // the opening in the plate
    const float itemH = ap.getHeight() * 0.95f;

    // the cut edge of the plate: a bevel, dark on the upper-left lip, catching light on the lower-right
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (ap.expanded (1.4f), 2.4f);
    g.setColour (Colours::white.withAlpha (0.22f));
    g.drawRoundedRectangle (ap.expanded (1.6f).translated (0.5f, 0.6f), 2.4f, 0.6f);

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (ap.toNearestInt());
    // the drum: aged ivory, printed in black serif
    g.setColour (Colour (0xffe9dcb8));
    g.fillRect (ap);
    const int centre = (int) std::floor (pos + 0.5f);
    for (int k = centre - 1; k <= centre + 1; ++k)
    {
        if (k < 0 || k >= items.size()) continue;
        const float y = ap.getCentreY() + ((float) k - pos) * itemH;
        g.setColour (Colour (0xff1c1812));
        g.setFont (KintsugiFonts::serif (ap.getHeight() * 0.78f, true));
        g.drawText (items[k], Rectangle<float> (ap.getX(), y - itemH * 0.5f, ap.getWidth(), itemH), Justification::centred);
    }
    // curvature of the drum: it turns away into shadow at the top and bottom of the window
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), ap.getX(), ap.getY(),
                                       Colours::black.withAlpha (0.0f), ap.getX(), ap.getY() + ap.getHeight() * 0.42f, false));
    g.fillRect (ap);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.0f), ap.getX(), ap.getBottom() - ap.getHeight() * 0.42f,
                                       Colours::black.withAlpha (0.5f), ap.getX(), ap.getBottom(), false));
    g.fillRect (ap);
    // shadow cast by the plate onto the drum, behind the upper lip
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.45f), ap.getX(), ap.getY(),
                                       Colours::black.withAlpha (0.0f), ap.getX() + 3.0f, ap.getY() + 3.0f, false));
    g.fillRect (ap);
}

//==============================================================================
juce::Rectangle<float> ModeButtons::keyBounds (int key) const
{
    switch (key)
    {
        case keyMid:  return { 20.0f, 70.0f, 38.0f, 40.0f };
        case keyLink: return { 66.0f, 70.0f, 38.0f, 40.0f };
        case keySide: return { 112.0f, 70.0f, 38.0f, 40.0f };
        case keyLR:   return { 20.0f, 132.0f, 62.0f, 40.0f };
        default:      return { 88.0f, 132.0f, 62.0f, 40.0f };
    }
}

void ModeButtons::mouseDown (const juce::MouseEvent& e)
{
    for (int k = 0; k < 5; ++k)
        if (keyBounds (k).contains (e.position))
        {
            if (k <= keySide && mode == 0) return;   // M, = and S belong to the mid / side mode: dead, and dark, in L/R
            pressed = k; repaint();                    // the key lights while it is held down
            if (onKey) onKey (k);
            return;
        }
}

void ModeButtons::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    const Colour brassLite (0xfff0d998), brass (0xffc39b4e), brassDark (0xff6f5422), brassDeep (0xff3e2f14);
    // the brass plate, riveted, with its name engraved
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (b.translated (1.4f, 2.2f), 3.0f);
    g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.35f), b.getX(), b.getY(), brassDark.interpolatedWith (brass, 0.3f), b.getRight(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 3.0f);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.toNearestInt());
        Random rng (7731);
        for (int i = 0; i < (int) (b.getWidth() * b.getHeight() * 0.30f); ++i)
        {
            const Point<float> o (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * b.getHeight());
            const float l = 4.0f + rng.nextFloat() * 16.0f;
            g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.05f + 0.07f * rng.nextFloat()));
            g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.4f);
        }
    }
    g.setColour (Colour (0xfffff3cf).withAlpha (0.55f));
    g.drawRoundedRectangle (b.reduced (0.7f).translated (0.4f, 0.5f), 2.6f, 0.8f);
    g.setColour (brassDeep.withAlpha (0.85f));
    g.drawRoundedRectangle (b, 3.0f, 0.8f);
    for (auto pt : { Point<float> (7.0f, 7.0f), Point<float> (b.getRight() - 6.0f, 7.0f), Point<float> (7.0f, b.getBottom() - 6.0f), Point<float> (b.getRight() - 6.0f, b.getBottom() - 6.0f) })
    {
        g.setColour (brassDeep.withAlpha (0.5f));
        g.fillEllipse (Rectangle<float> (4.6f, 4.6f).withCentre (pt.translated (0.3f, 0.4f)));
        g.setGradientFill (ColourGradient (Colour (0xfffbe8b4), pt.x - 1.4f, pt.y - 1.4f, brassDark, pt.x + 2.2f, pt.y + 2.2f, true));
        g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (pt));
    }
    g.setFont (KintsugiFonts::serif (17.0f).withExtraKerningFactor (0.34f));
    g.setColour (brassLite.withAlpha (0.8f));
    g.drawText ("PATH", Rectangle<float> (0.0f, 14.7f, (float) getWidth(), 22.0f), Justification::centred);
    g.setColour (brassDeep);
    g.drawText ("PATH", Rectangle<float> (0.0f, 14.0f, (float) getWidth(), 22.0f), Justification::centred);
    g.setColour (brassDeep.withAlpha (0.75f));
    g.fillRect (14.0f, 40.0f, (float) getWidth() - 28.0f, 0.9f);

    // the keys: dark oxblood caps with cream lettering; the one in use is pressed in and lit amber from within
    const bool ms = mode == 1;
    const int bankOfKey[5] = { 1, -1, 2, 0, -1 };
    const char* labels[5] = { "M", "=", "S", "L/R", "M/S" };
    for (int k = 0; k < 5; ++k)
    {
        const auto r = keyBounds (k);
        bool lit = false; float partial = 0.0f;
        if (k == keyLR) lit = ! ms;
        else if (k == keyMS) lit = ms;
        else if (ms) { lit = editIdx == k; if (editIdx == keyLink && k != keyLink) partial = 0.45f; }
        const bool greyed = k <= keySide && ! ms;   // M = S belong to the mid / side mode
        if (k == pressed) lit = true;
        const auto cap = r.reduced (1.0f).translated (lit ? 0.0f : -0.5f, lit ? 1.4f : 0.0f);
        g.setColour (Colours::black.withAlpha (0.55f));                                          // the well the key sits in
        g.fillRoundedRectangle (r.expanded (1.6f), 5.0f);
        if (! lit) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (cap.translated (1.2f, 1.8f), 4.0f); }
        const Colour dk = greyed ? Colour (0xff1d1a19) : Colour (0xff2a0705), lt = greyed ? Colour (0xff4a4543) : Colour (0xff8f3126);
        const float glow = jmax (lit ? 1.0f : 0.0f, partial);
        if (glow > 0.0f)
        {
            const auto c = cap.getCentre();
            g.setGradientFill (ColourGradient (Colour (0xffffa040).withAlpha (0.62f * glow), c.x, c.y, Colour (0xffffa040).withAlpha (0.0f), c.x + r.getWidth() * 1.0f, c.y, true));
            g.fillEllipse (cap.expanded (r.getWidth() * 0.6f, r.getHeight() * 0.6f));
        }
        g.setGradientFill (ColourGradient (lt.interpolatedWith (Colour (0xffffb257), glow * 0.9f), cap.getX(), cap.getY(),
                                           dk.interpolatedWith (Colour (0xffc4561a), glow * 0.9f), cap.getRight(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 4.0f);
        g.setColour (Colours::white.withAlpha (0.20f * (1.0f - 0.5f * glow)));                    // gloss on the upper edge
        g.fillRoundedRectangle (Rectangle<float> (cap.getWidth() - 8.0f, 3.0f).withPosition (cap.getX() + 4.0f, cap.getY() + 2.0f), 1.5f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (cap, 4.0f, 0.9f);
        // the lettering
        g.setFont (KintsugiFonts::serif (k == keyLR || k == keyMS ? 15.0f : 18.0f).withExtraKerningFactor (k == keyLink ? 0.0f : 0.06f));
        const Colour ink = glow > 0.6f ? Colour (0xff2a1208) : Colour (0xffeae1c4).withAlpha (greyed ? 0.35f : 0.92f);
        g.setColour (Colours::black.withAlpha (0.4f));
        g.drawText (labels[k], cap.translated (0.5f, 0.7f), Justification::centred);
        g.setColour (ink);
        g.drawText (labels[k], cap, Justification::centred);
        // a settings dot: this bank has something dialled in (hollow and dim while that bank is dormant)
        if (bankOfKey[k] >= 0 && ((dirty >> bankOfKey[k]) & 1))
        {
            const bool dormant = bankOfKey[k] == 0 ? ms : ! ms;
            const auto d = Point<float> (r.getRight() - 6.5f, r.getY() + 6.5f);
            if (dormant)
            {
                g.setColour (Colour (0xffeae1c4).withAlpha (0.45f));
                g.drawEllipse (Rectangle<float> (4.4f, 4.4f).withCentre (d), 0.9f);
            }
            else
            {
                g.setGradientFill (ColourGradient (Colour (0xffffd27a), d.x - 0.8f, d.y - 0.8f, Colour (0xffd2560f), d.x + 2.0f, d.y + 2.0f, true));
                g.fillEllipse (Rectangle<float> (4.6f, 4.6f).withCentre (d));
                g.setColour (Colours::black.withAlpha (0.6f));
                g.drawEllipse (Rectangle<float> (4.6f, 4.6f).withCentre (d), 0.6f);
            }
        }
    }
}

//==============================================================================
ArtifactsEditor::ArtifactsEditor (ArtifactsProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    if (mockVariant == 2)
    {
        Layout::colW = 104; Layout::sectionGap = 64; Layout::outColW = 160;
        Layout::W = Layout::marginX * 2 + 4 * 100 + 2 * Layout::colW + 2 * Layout::outColW + 2 * Layout::sectionGap;   // Preamp (with its EQ) | Desk | Output
    }
    else if (mockVariant == 3)
    {
        Layout::colW = 94; Layout::sectionGap = 36; Layout::outColW = 130;
        Layout::W = Layout::marginX * 2 + 3 * Layout::colW + (90 + 36) + (2 * Layout::colW + 16 + 130 + 18) + 2 * Layout::outColW + 2 * Layout::sectionGap;
        Layout::H = 768;   // room under the knobs for the Words window, and the Focus keys under it
    }
    else if (mockVariant == 4)
    {
        Layout::colW = 94; Layout::sectionGap = 36; Layout::outColW = 130;
        Layout::W = Layout::marginX * 2 + (3 * Layout::colW + 64) + 4 * Layout::colW + 2 * Layout::outColW + 2 * Layout::sectionGap;
    }
    else if (mockVariant == 5)
    {
        Layout::colW = 94; Layout::sectionGap = 36; Layout::outColW = 130;
        Layout::W = Layout::marginX * 2 + 2 * 112 + 3 * 112 + 2 * 112 + 190 + 180 + 2 * Layout::outColW + 5 * Layout::sectionGap;
    }
    else if (mockVariant == 6)   // Samadhi: Fast | the hero | Slow | Output
    {
        Layout::colW = 104; Layout::sectionGap = 52; Layout::outColW = 160;
        Layout::W = Layout::marginX * 2 + 5 * Layout::colW + 150 + 2 * Layout::outColW + 40 + 2 * Layout::sectionGap;
        Layout::outColW += 20;
    }
    else if (mockVariant == 7)   // Mettā: Harshness | the hero | De-ess | Output, and the spectrum window under them
    {
        Layout::colW = 104; Layout::sectionGap = 28; Layout::outColW = 150;
        Layout::W = Layout::marginX * 2 + 190 + 2 * Layout::colW + 164 + 226 + 2 * Layout::sectionGap;
        Layout::H = 718;
    }
    else if (mockVariant == 1)
    {
        Layout::colW = 94; Layout::sectionGap = 48; Layout::outColW = 130;
        Layout::W = Layout::marginX * 2 + 6 * Layout::colW + 2 * Layout::sectionGap + 2 * Layout::outColW;
    }
    else Layout::W = 1182;
    caseStyle = caseStyleOverride >= 0 ? caseStyleOverride : (mockVariant == 1 ? defaultCaseStyle : 4);   // Kintsugi keeps its mended ceramic case; the rest are hammertone steel
    using MC = juce::MathConstants<float>;
    setLookAndFeel (&lnf);
    plateArea.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (plateArea);

    // Console
    cDrive  = &addKnob ("cdrive", "Drive");
    cDrive->slider.getProperties().set ("brass", true);   // the most-used knobs wore out first: brass replacements
    iron    = &addSwitch ("xfmr", "Transformer", { "NICKEL", "STEEL", "IRON" }, 0.30f);
    iron->stepLabels.clear();   // the drum window shows the core type; the switch keeps its three ticks
    hum     = &addKnob ("hum", "Hum");
    channel = &addKnob ("channel", "Channel", 24);
    channel->stepLabels = { "1", "24" };
    glue    = &addKnob ("glue", "Glue");
    drift   = &addKnob ("drift", "");   // its name is on an engraved brass plaque, not printed
    drift->slider.getProperties().set ("kintsugi", true);   // this knob's cap was cracked once, and mended with gold

    // Valve
    vDrive = &addKnob ("vdrive", "Drive");
    vDrive->slider.getProperties().set ("brass", true);
    bias   = &addKnob ("bias", "Bias");
    bias->marks = { { 0.0f, "COLD" }, { 1.0f, "HOT" } };
    sag    = &addKnob ("sag", "Sag");
    vType  = &addSwitch ("vtype", "Valve", { "ECC82", "ECC83", "EL84" }, 0.30f);
    tone   = &addKnob ("tone", "Tone");
    tone->marks = { { 0.0f, "DARK" }, { 1.0f, "OPEN" } };
    vMix   = &addKnob ("vmix", "Mix");

    // Tape
    speed   = &addSwitch ("speed", "Speed", { juce::String::fromUTF8 ("7\xc2\xbd"), "15", "30" }, 0.30f);
    speed->stepLabels.clear();   // the drum window shows the speed; the switch keeps just its three ticks
    tSat    = &addKnob ("tsat", "Saturation");
    tSat->slider.getProperties().set ("brass", true);
    wow     = &addKnob ("wow", "Wow");
    flutter = &addKnob ("flutter", "Flutter");
    wear    = &addKnob ("wear", "Age");

    // Output
    mix    = &addKnob ("mix", "Mix");
    mix->marks = { { 0.0f, "DRY" }, { 1.0f, "WET" } };
    output = &addKnob ("output", "Output");
    output->slider.setSliderStyle (juce::Slider::LinearVertical);
    output->slider.getProperties().set ("fader", true);
    output->slider.setDoubleClickReturnValue (true, 0.0);
    output->slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    output->printed = false;
    juce::ignoreUnused (MC::pi);

    // Section lamps (indicators) and the toggle switches that put each section in or out
    for (auto [lamp, sw, id, tip] : { std::tuple { &consoleLamp, &consoleSwitch, "consoleon", "Console in / out" },
                                      std::tuple { &valveLamp, &valveSwitch, "valveon", "Valve in / out" },
                                      std::tuple { &tapeLamp, &tapeSwitch, "tapeon", "Tape in / out" } })
    {
        plateArea.addAndMakeVisible (*lamp);
        plateArea.addAndMakeVisible (*sw);
        sw->setTooltip (tip);
        const juce::String paramId (id);
        sw->onClick = [this, paramId] { toggleParam (paramId); };
    }

    // channel and speed numbers live on drums behind small windows, not as text
    channel->readout.setVisible (false);
    iron->readout.setVisible (false);
    plateArea.addAndMakeVisible (xfmrDrum);
    speed->readout.setVisible (false);
    plateArea.addAndMakeVisible (channelDrum);
    plateArea.addAndMakeVisible (speedDrum);

    // The VU meters are kept in the code but no longer on the panel: 金継ぎ is printed in their place
    constexpr bool showMeters = false;
    if (showMeters)
    {
        plateArea.addAndMakeVisible (vuL);
        plateArea.addAndMakeVisible (vuR);
    }

    if (mockVariant == 4)
    {
        for (auto* k : { channel, flutter, drift, vDrive })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        channelDrum.setVisible (false); xfmrDrum.setVisible (false); speedDrum.setVisible (false);
        iron->readout.setVisible (false); speed->readout.setVisible (false);
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        for (auto* d : { &dTime, &dDiv, &dFeel, &dPat, &dPitch }) plateArea.addAndMakeVisible (*d);
        cDrive->name = "Time"; iron->name = "Division"; vType->name = "Feel"; hum->name = "Feedback"; tone->name = "Tone"; wow->name = "Width";
        bias->name = "Texture"; sag->name = "Blur"; vMix->name = "Bloom"; glue->name = "Shimmer";
        speed->name = "Pattern"; tSat->name = "Motion"; wear->name = "Pitch";
        iron->stepLabels.clear(); vType->stepLabels.clear(); speed->stepLabels.clear();
        bias->marks = { { 0.0f, "MIN" }, { 1.0f, "MAX" } };
        wear->marks = { { 0.0f, "DOWN" }, { 1.0f, "UP" } };
        wear->slider.getProperties().set ("pointer", true);
        {
            const float pi = juce::MathConstants<float>::pi;
            wear->slider.setRotaryParameters (pi * 1.70f, pi * 2.30f, true);
        }
        valveLamp.setTooltip ("Sync");
        tSat->name = "Nostalgia";
        tSat->slider.getProperties().set ("brass", false);
        tSat->slider.getProperties().set ("nostalgia", true);
        tSat->slider.getProperties().set ("wearWithAge", true);
        tSat->marks.clear();
    }
    if (mockVariant == 2)
    {
        for (auto* k : { glue, tone, vMix, speed, tSat, wear, drift })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        speedDrum.setVisible (false);
        tapeLamp.setTooltip ("Auto gain: as loud out as in, however hard the preamp and the desk are driven");
        tapeSwitch.setTooltip ("Auto gain on / off");
        for (auto* k : { hum, bias, sag, tone, vMix, speed, tSat, wow, flutter, wear, drift, glue }) k->marks.clear();
        // the 1073's EQ: Low, Mid and High, each knob's frequency switch under it (the High is fixed at 12 kHz)
        hum->name = "Low"; sag->name = "Mid"; bias->name = "High";
        for (auto* k : { hum, sag, bias }) { k->slider.getProperties().set ("brass", false); k->stepLabels = { "-", "+" }; }
        hum->slider.setTooltip ("Low shelf: up to 16 dB of boost or cut at the frequency below");
        sag->slider.setTooltip ("Mid: a broad bell, up to 18 dB, at the frequency below; it narrows as it is pushed");
        bias->slider.setTooltip ("High shelf at 12 kHz: up to 16 dB of air, or a softer top");
        wow->name = "Low Freq"; wow->stepLabels = { "35", "60", "110", "220" }; wow->steps = 4;
        wow->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.35f, juce::MathConstants<float>::pi * 2.65f, true);
        wow->slider.setTooltip ("The low shelf's frequency (Hz)");
        flutter->name = "Mid Freq"; flutter->stepLabels = { ".36", ".7", "1.6", "3.2", "4.8", "7.2" }; flutter->steps = 6;
        flutter->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        flutter->slider.setTooltip ("The mid's frequency (kHz)");
        for (auto* k : { wow, flutter }) { k->slider.getProperties().set ("pointer", true); k->slider.setEnabled (true); }   // red pointers, as the Low Cut
        // the preamp, in the manner of a 1073: gain in 5 dB steps, and its low cut
        vDrive->name = "Gain";
        vDrive->slider.getProperties().set ("brass", false);
        vDrive->slider.setTooltip ("Preamp gain, in 5 dB steps: how hard the preamp and the desk are driven. Bring the Output down to match, or turn on Auto Gain");
        vType->name = "Low Cut"; vType->stepLabels = { "OFF", "50", "80", "160", "300" }; vType->steps = 5;
        vType->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.3f, juce::MathConstants<float>::pi * 2.7f, true);
        vType->slider.setTooltip ("The preamp's low cut: 18 dB per octave, at 50, 80, 160 or 300 Hz");
        valveLamp.setTooltip ("Preamp in / out"); valveSwitch.setTooltip ("Preamp in / out");
        vuL.setEdgewise (true); vuR.setEdgewise (true);
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        plateArea.addAndMakeVisible (vuL);
        plateArea.addAndMakeVisible (vuR);
        meterSwitch.onClick = [this]
        {
            if (auto* p = proc.apvts.getParameter ("meter"))   // In, GR, Out, and round again
            {
                const int next = juce::roundToInt (paramValue ("meter", 1.0f)) == 0 ? 1 : 0;   // In and Out
                p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) next)); p->endChangeGesture();
            }
        };
        meterSwitch.setTooltip ("Meter: input or output");
        plateArea.addAndMakeVisible (meterSwitch);
    }
    if (mockVariant == 3)
    {
        for (auto* k : { channel, speed, tSat, flutter, wear, drift })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        channelDrum.setVisible (false); xfmrDrum.setVisible (false); speedDrum.setVisible (false);
        valveLamp.setVisible (false); valveSwitch.setVisible (false);
        consoleSwitch.setVisible (false); tapeSwitch.setVisible (false);
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        // Plate: the vocal plate. Words: what is done to the selected words
        for (auto* k : { drift, flutter, wear }) { k->slider.setVisible (true); k->readout.setVisible (true); k->printed = true; }
        drift->slider.getProperties().remove ("kintsugi");   // the mended cap belongs to Kintsugi
        cDrive->name = "Decay"; hum->name = "Damping"; glue->name = "Pre-delay"; wow->name = "Width";
        tone->name = "Low Cut"; drift->name = "High Cut"; flutter->name = "Duck";
        // the Words knobs show the settings of the effect being edited: the Focus key pressed last (Echo to begin with)
        plateArea.addAndMakeVisible (noiseLamp); plateArea.addAndMakeVisible (noiseSwitch);
        noiseSwitch.onClick = [this] { toggleParam ("noiseon"); };
        applyKeys.onKey = [this] (int k)
        {
            bool any = false;
            for (auto& w : wordsWindow.view.words) any = any || w.selected;
            if (any && wordsWindow.live)   // on the selected words (or off again)
            {
                WordsAction a; a.kind = WordsAction::effect; a.first = k; a.last = (applyKeys.onMask >> k) & 1;
                // a word new to the effect starts with your default for it (Presets menu), else the settings used last
                a.values = DualityUserPresets::defaultFor (k);
                if (a.values.empty()) a.values = wordsKnobValues (k);
                proc.wordsAction (a);
                auto v = proc.getWordsView();
                if (v.ara) wordsWindow.setView (std::move (v));
            }
            setWordsPage (k);
        };
        for (auto* k : { bias, tone, drift, flutter, wear, sag, vMix, hum, glue }) k->marks.clear();
        vType->name = "Type"; vType->stepLabels = { "TAPE", "PING-PONG" };
        plateArea.addChildComponent (eqPresetHit);
        eqPresetHit.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        eqPresetHit.setTooltip ("Presets: built-in ones, your own, and your default for new words");
        eqPresetHit.onClick = [this] { choosePreset(); };
        for (auto* h : { &plateMenuHit, &plateAreaHit })
        {
            plateArea.addAndMakeVisible (*h);
            h->onClick = [this] { showPlateMenu(); };
            h->setTooltip ("The EMT-140: presets, your own, copy and paste, your default (right-click anywhere in it)");
        }
        plateMenuHit.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        plateAreaHit.rightOnly = true; plateAreaHit.toBack();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ArtifactsEditor> (this)] { if (sp != nullptr) { const auto pg = juce::SystemStats::getEnvironmentVariable ("DUALITY_PAGE", ""); sp->setWordsPage (pg == "throw" ? 0 : pg == "double" ? 3 : pg == "eq" ? 2 : 1); } });
        irWindow.setVisible (false);
        plateArea.addAndMakeVisible (wordsWindow);
        plateArea.addAndMakeVisible (applyKeys);
        wordsWindow.setTooltip ("The vocal's words: tap or drag across words to select them, double-click one to correct it; tap the waveform to move the song there");
        wordsWindow.setWantsKeyboardFocus (true);
        wordsWindow.onAction = [this] (const WordsAction& a)
        {
            proc.wordsAction (a);
            auto v = proc.getWordsView();   // at once, not at the next refresh
            if (v.ara) wordsWindow.setView (std::move (v));
        };
        wordsWindow.onWordMenu = [this] (int i) { showWordMenu (i); };
        const auto livePreview = juce::SystemStats::getEnvironmentVariable ("DUALITY_LIVE_PREVIEW", "");
        if (livePreview.isNotEmpty())   // (preview of the live ARA view, for the renders: 1, words, hearing)
        {
            WordsView v; v.ara = true; v.track = "Vox (R)"; v.clip = "Vox (R)_03"; v.length = 192.0; v.playhead = livePreview == "1" ? 63.4 : 66.0; v.playing = true;
            juce::Random rng (4);
            if (livePreview != "1")
            {
                // a sung verse: a line every four seconds, each word as long as its syllables
                const char* lines[] = { "the lamps are low along the shore", "and I keep falling into the quiet",
                                        "hold on to me I'm almost home", "the tide has taken all I wore" };
                for (int ln = 0; ln < 48; ++ln)
                {
                    auto ws = juce::StringArray::fromTokens (lines[ln % 4], " ", "");
                    double total = 0; for (auto& x : ws) total += 0.6 + x.length();
                    double t = ln * 4.0 + 0.15;
                    for (auto& x : ws)
                    {
                        const double d = 3.0 * (0.6 + x.length()) / total;
                        v.words.push_back ({ x, t, t + d * 0.86 });
                        t += d;
                    }
                }
                for (auto& wd : v.words)
                {
                    if (wd.t0 > 68.0 && wd.t0 < 72.0 && wd.text == "quiet") { wd.text = "quite"; wd.confidence = 0.4f; }
                    if (wd.t0 > 68.0 && wd.t0 < 72.0 && (wd.text == "falling" || wd.text == "into")) wd.selected = true;
                    if (wd.t0 > 68.0 && wd.t0 < 72.0 && wd.text == "falling") wd.effects = 3;
                    if (wd.t0 > 64.0 && wd.t0 < 68.0 && wd.text == "low") wd.effects = 2;
                    if (wd.t0 > 64.0 && wd.t0 < 68.0 && wd.text == "shore") { wd.text = "shor"; wd.editing = true; }
                }
                if (livePreview == "hearing")
                {
                    v.progress = 0.36f;
                    v.words.erase (std::remove_if (v.words.begin(), v.words.end(), [] (auto& wd) { return wd.t1 > 69.6; }), v.words.end());
                    for (auto& wd : v.words) { wd.selected = wd.editing = false; if (wd.text == "shor") wd.text = "shore"; }
                }
            }
            for (int i = 0; i < 19200; ++i)
            {
                const double t = i * 0.01;
                float env = 0.01f;
                if (v.words.empty() && livePreview == "1")
                {
                    const double phrase = std::fmod (t, 4.0);
                    env = phrase < 3.2 ? (float) (0.35 + 0.35 * std::sin (t * 9.0) * std::sin (t * 2.3)) : 0.01f;
                }
                else
                {
                    const char* lines2[] = { "x" }; juce::ignoreUnused (lines2);
                    const double phrase = std::fmod (t, 4.0);
                    if (phrase > 0.15 && phrase < 3.15)
                    {
                        const double u = std::fmod (phrase * 3.1, 1.0);   // syllables
                        env = (float) ((0.45 + 0.3 * std::sin (t * 2.3)) * (0.35 + 0.65 * std::sin (juce::MathConstants<double>::pi * u)));
                    }
                }
                v.peaks.push_back (juce::jlimit (0.0f, 1.0f, std::abs (env) * (0.6f + 0.4f * rng.nextFloat())));
            }
            if (livePreview != "1")   // the waveform's dips between words, so it lines up with them
                for (auto& wd : v.words)
                    for (int i = (int) (wd.t1 * 100); i < juce::jmin ((int) v.peaks.size(), (int) (wd.t1 * 100) + 6); ++i) v.peaks[(size_t) i] *= 0.15f;
            if (livePreview == "lyrics")
            {
                for (auto& wd : v.words) wd.editing = false;
                wordsWindow.setView (v);
                wordsWindow.openLyrics();
            }
            else wordsWindow.setView (v);
            previewLive = true;
        }
        iron->name = "Perspective"; iron->stepLabels = { "OBJECT", "KENSHO", "SUBJECT" };
        iron->slider.getProperties().set ("brassPointer", true);

    }
    if (mockVariant == 6)   // Samadhi: the two compressors, the hero between them, a VU switched Fast / Slow / Out
    {
        for (auto* k : { channel, vMix, speed, flutter, wear })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        for (auto* k : { cDrive, hum, glue, iron, drift, vDrive, bias, vType, tone, tSat }) k->marks.clear();
        channelDrum.setVisible (false); xfmrDrum.setVisible (false); speedDrum.setVisible (false);
        tapeLamp.setTooltip ("Auto gain: holds the loudness steady, so the vocal is as loud engaged as bypassed");
        tapeSwitch.setTooltip ("Auto gain on / off");
        cDrive->name = "Input"; hum->name = "Attack"; glue->name = "Release";
        drift->slider.setTooltip ("Effort: one dial for the whole vocal chain. Right effort, around 12 o'clock, is the sweet spot: peaks tamed, 2-3 dB of levelling, warmth and body. Past 2 o'clock it works harder and colours more - the glass runs hot as a warning. It turns the other knobs as it goes");
        iron->name = "Ratio"; iron->stepLabels = { "4", "8", "12", "20", "ALL" };
        vDrive->name = "Peak Reduction"; bias->name = "Emphasis"; tone->name = "Sidechain";
        vType->name = "Mode"; vType->stepLabels = { "COMP", "LIMIT" };
        tSat->name = "Saturation"; tSat->slider.getProperties().set ("brass", false);
        drift->name = "Effort"; drift->printed = true;
        drift->slider.getProperties().set ("kintsugi", false); drift->slider.getProperties().set ("stillness", true);
        drift->slider.getProperties().set ("glow", juce::SystemStats::getEnvironmentVariable ("SAMADHI_GLOW", "0").getDoubleValue());   // (mock-ups)
        drift->slider.getProperties().set ("heat", juce::SystemStats::getEnvironmentVariable ("SAMADHI_HEAT", "0").getDoubleValue());
        drift->slider.getProperties().set ("engaged", juce::SystemStats::getEnvironmentVariable ("SAMADHI_ON", "1") != "0");
        if (auto pos = juce::SystemStats::getEnvironmentVariable ("SAMADHI_EFFORT", ""); pos.isNotEmpty())
            if (auto* p = proc.apvts.getParameter ("drift")) p->setValueNotifyingHost (pos.getFloatValue());
        // the LA-2A's own controls on the slow stage: Peak Reduction, Gain, Comp/Limit, and its HF emphasis (R37);
        // the 1176's on the fast one: Input, Output, Attack, Release, Ratio. The sidechain low cut serves both: Output
        sag->slider.setVisible (true); sag->readout.setVisible (true); sag->printed = true; sag->name = "Gain";
        wow->slider.setVisible (true); wow->readout.setVisible (true); wow->printed = true; wow->name = "Output";
        sag->marks.clear(); wow->marks.clear();
        consoleLamp.setTooltip ("Fast stage in / out"); valveLamp.setTooltip ("Slow stage in / out");
        vuL.setEdgewise (true); vuR.setEdgewise (true);
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        plateArea.addAndMakeVisible (vuL);
        plateArea.addAndMakeVisible (vuR);
        meterSwitch.onClick = [this]
        {
            if (auto* p = proc.apvts.getParameter ("meter"))   // Fast, Slow, Out, and round again
            {
                const int next = (juce::roundToInt (paramValue ("meter", 2.0f)) + 1) % 3;
                p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) next)); p->endChangeGesture();
            }
        };
        meterSwitch.setTooltip ("Meter: the fast stage's gain reduction, the slow stage's, or the output");
        plateArea.addAndMakeVisible (meterSwitch);
    }
    if (mockVariant == 7)   // Mettā
    {
        for (auto* k : { channel, vMix, speed, flutter, wear, cDrive, hum, tone, tSat })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        for (auto* k : { iron, glue, drift, vDrive, bias, vType, sag, wow }) k->marks.clear();
        channelDrum.setVisible (false); xfmrDrum.setVisible (false); speedDrum.setVisible (false);
        iron->slider.setVisible (false); iron->readout.setVisible (false); iron->printed = false;
        glue->name = "Sharpness";
        wow->name = "Speed"; wow->slider.setVisible (true); wow->readout.setVisible (true); wow->printed = true;
        glue->marks = { { 0.0f, "BROAD" }, { 1.0f, "NARROW" } };
        vDrive->name = "Amount"; sag->name = "Frequency"; bias->name = "Range";
        sag->slider.setVisible (true); sag->readout.setVisible (true); sag->printed = true;
        vDrive->slider.getProperties().set ("brass", false);
        vType->name = "Source"; vType->stepLabels = { "VOICE", "GUITAR", "STRINGS", "REED", "BUS" }; vType->steps = 5;
        vType->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.3f, juce::MathConstants<float>::pi * 2.7f, true);
        drift->name = "Love"; drift->printed = true;
        drift->slider.getProperties().set ("kintsugi", false); drift->slider.getProperties().set ("love", true);
        drift->slider.getProperties().set ("glow", juce::SystemStats::getEnvironmentVariable ("METTA_GLOW", "0").getDoubleValue());
        drift->slider.getProperties().set ("heat", juce::SystemStats::getEnvironmentVariable ("METTA_HEAT", "0").getDoubleValue());
        if (auto pos = juce::SystemStats::getEnvironmentVariable ("METTA_LOVE", ""); pos.isNotEmpty())   // (mock-ups)
            if (auto* p = proc.apvts.getParameter ("drift")) p->setValueNotifyingHost (pos.getFloatValue());
        spectrumWindow.onFocus = [this] (float lo, float hi)
        {
            for (auto [id, v] : { std::pair { "cdrive", lo }, std::pair { "hum", hi } })
                if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
        };
        drift->slider.getProperties().set ("engaged", true);
        drift->slider.setTooltip ("Love: how much of the harshness is taken away. Too little and the harsh rings stay; too much and the voice goes dull and lifeless. Around 12 o'clock is the sweet spot: the harshness gone, the air and edge kept. The glass glows with what it takes, and runs hot when it is too much");
        consoleLamp.setTooltip ("Smoothing in / out"); valveLamp.setTooltip ("De-esser in / out");
        tapeLamp.setTooltip ("Learn: play a few seconds of the source; Mettā learns its own shape and smooths towards it");
        tapeSwitch.setTooltip ("Learn");
        noiseLamp.setTooltip ("Delta: hear only what is taken away"); noiseSwitch.setTooltip ("Delta on / off");
        plateArea.addAndMakeVisible (noiseLamp); plateArea.addAndMakeVisible (noiseSwitch);
        noiseSwitch.onClick = [this] { toggleParam ("noiseon"); };
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        plateArea.addAndMakeVisible (spectrumWindow);
        spectrumWindow.setTooltip ("The sound's spectrum, the smooth shape it is held to, and what is taken away (oxblood)");
    }
    if (mockVariant == 1)
    {
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        for (auto* k : { cDrive, iron, channel, glue })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false;
        }
        channelDrum.setVisible (false); xfmrDrum.setVisible (false);
        consoleLamp.setVisible (false); consoleSwitch.setVisible (false);
    }
    if (mockVariant == 5)
    {
        const float pi = juce::MathConstants<float>::pi;
        for (auto* k : { channel, drift, mix, tSat })
        {
            k->slider.setVisible (false); k->readout.setVisible (false); k->printed = false; k->marks.clear();
        }
        channelDrum.setVisible (false); xfmrDrum.setVisible (false); speedDrum.setVisible (false);
        tapeLamp.setTooltip ("Auto gain: keeps the level steady while you shape the tone");
        tapeSwitch.setTooltip ("Auto gain in / out");
        noiseLamp.setTooltip ("Noise: the faint hiss of the tubes and transformers, as on the hardware (about -96 dBFS)");
        noiseSwitch.setTooltip ("Noise in / out");
        plateArea.addAndMakeVisible (noiseLamp);
        plateArea.addAndMakeVisible (noiseSwitch);
        noiseSwitch.onClick = [this] { toggleParam ("noiseon"); };
        valveLamp.setTooltip ("Solo: hear only the Mid or only the Side (in M/S mode, with M or S chosen)");
        valveSwitch.setTooltip ("Solo the Mid or the Side");
        peakLamp.setRed (true); peakLamp.setTooltip ("Output peak");
        plateArea.addAndMakeVisible (peakLamp);
        plateArea.addAndMakeVisible (modeButtons);
        modeButtons.setTooltip ("Path: L/R or M/S for the whole EQ. In M/S the keys M, = and S choose what the knobs edit (= edits both)");
        modeButtons.onKey = [this] (int key)
        {
            auto setParam = [this] (const char* id, int v)
            {
                if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); p->endChangeGesture(); }
            };
            if (key == ModeButtons::keyLR) setParam ("msmode", 0);
            else if (key == ModeButtons::keyMS) setParam ("msmode", 1);
            else setParam ("msedit", key);   // M, = or S (only reachable in M/S mode): what the knobs edit
        };
        consoleLamp.setTooltip ("EQ in: the tubes and transformers stay in circuit when the EQ is out");
        consoleSwitch.setTooltip ("EQ in / out (the tubes and transformers stay in circuit)");

        cDrive->name = "Boost"; cDrive->slider.getProperties().set ("brass", false);
        hum->name = "Atten";
        iron->name = "Frequency"; iron->stepLabels = { "20", "30", "60", "100" };
        vDrive->name = "Boost"; vDrive->slider.getProperties().set ("brass", false);
        bias->name = "Bandwidth"; bias->marks = { { 0.0f, "SHARP" }, { 10.0f, "BROAD" } };
        vType->name = "Frequency"; vType->stepLabels = { "3", "4", "5", "6", "8", "10", "12", "16" };
        vType->slider.setRotaryParameters (pi * 1.55f, pi * 2.45f, true);
        sag->name = "Atten";
        speed->name = "Atten Sel"; speed->stepLabels = { "5", "10", "20" };
        // Midrange (MEQ-5): low peak, dip and high peak, each with its own frequency switch
        glue->name = "Lo Peak"; tone->name = "Dip"; vMix->name = "Hi Peak";
        auto asSwitch = [pi] (Knob& k, const juce::String& nm, juce::StringArray labels, float spread)
        {
            k.name = nm; k.steps = labels.size(); k.stepLabels = labels;
            k.slider.getProperties().set ("pointer", true);
            k.slider.setRotaryParameters (pi * (2.0f - spread), pi * (2.0f + spread), true);
            k.slider.setMouseDragSensitivity (labels.size() > 4 ? 260 : 120);
            k.readout.setVisible (false);
        };
        asSwitch (*wow, "Frequency", { "0.2", "0.3", "0.5", "0.7", "1" }, 0.42f);
        asSwitch (*flutter, "Frequency", { "0.2", "0.3", "0.5", "0.7", "1", "1.5", "2", "3", "4", "5", "7" }, 0.62f);
        asSwitch (*wear, "Frequency", { "1.5", "2", "3", "4", "5" }, 0.42f);
        for (auto* k : { glue, tone, vMix }) { k->marks.clear(); k->alwaysShowValue = false; }
        for (auto* k : { iron, speed }) k->readout.setVisible (false);
        for (auto* k : { cDrive, hum, vDrive, bias, sag, glue, tone, vMix }) k->alwaysShowValue = false;
    }
    if (mockVariant == 5)
    {
        eqBank = eqBankOf (proc.apvts);
        rebindBank();
    }
    // Resizable: drag the corner (or the host's window edge), 50 - 150 %, always in proportion; the size is kept with the
    // session. Everything is laid out at the design size and scaled as a whole.
    {
        const int dw = designW(), dh = designH();
        const float saved = (float) (double) proc.apvts.state.getProperty ("uiScale", 1.0);
        const float s0 = juce::jlimit (0.5f, 1.5f, saved > 0.0f ? saved : 1.0f);
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio ((double) dw / (double) dh);
        setResizeLimits (dw / 2, dh / 2, dw * 3 / 2, dh * 3 / 2);
        sizeReady = true;
        setSize (juce::roundToInt ((float) dw * s0), juce::roundToInt ((float) dh * s0));
    }
    timerCallback();
    channelDrum.snap();
    xfmrDrum.snap();   // open on the current numbers, without rolling
    speedDrum.snap();
    startTimerHz (60);
}

ArtifactsEditor::~ArtifactsEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

bool ArtifactsEditor::bankDirty (int bank) const
{
    // a bank with any boost or atten dialled in
    const char* pre = bank == 1 ? "m_" : bank == 2 ? "s_" : "";
    for (auto* id : { "loboost", "loatten", "hiboost", "hiatten", "mlpeak", "mdip", "mhpeak" })
        if (auto* v = proc.apvts.getRawParameterValue (juce::String (pre) + id))
            if (v->load() > 0.005f) return true;
    return false;
}

void ArtifactsEditor::rebindBank()
{
    // the knobs jump to the settings of the bank that was chosen
    for (auto* k : { cDrive, hum, iron, vDrive, bias, vType, sag, speed, glue, tone, vMix, wow, flutter, wear })
    {
        k->attachment.reset();
        const auto id = rid (k->slider.getName());
        k->slider.onValueChange = nullptr;
        if (proc.apvts.getParameter (id) != nullptr)
            k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
        if (eqLinked (proc.apvts) && k->attachment != nullptr)   // = : a move of the knob goes to the Side as well as the Mid
            k->slider.onValueChange = [this, k]
            {
                if (auto* p = proc.apvts.getParameter ("s_" + rid (k->slider.getName()).fromFirstOccurrenceOf ("m_", false, false)))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) k->slider.getValue()));
                    p->endChangeGesture();
                }
            };
    }
}

void ArtifactsEditor::toggleParam (const juce::String& slot)
{
    if (auto* p = proc.apvts.getParameter (rid (slot)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

std::vector<float> ArtifactsEditor::wordsKnobValues (int effect) const
{
    std::vector<float> v;
    auto add = [&] (const DualityParams::Index* ids, int count)
    {
        for (int i = 0; i < count; ++i)
            if (auto* p = proc.apvts.getRawParameterValue (DualityParams::sharedIDs[ids[i]])) v.push_back (p->load());
    };
    if (effect == DualityParams::echoFx) add (DualityParams::echoSet, DualityParams::numEcho);
    if (effect == DualityParams::throwFx) add (DualityParams::throwSet, DualityParams::numThrow);
    if (effect == DualityParams::doubleFx) add (DualityParams::doubleSet, DualityParams::numDouble);
    if (effect == DualityParams::eqFx) add (DualityParams::eqSet, DualityParams::numEq);
    return v;
}

void ArtifactsEditor::syncWordSettings()
{
    using namespace DualityParams;
    if (mockVariant != 3 || ! wordsWindow.live || (wordsPage != throwFx && wordsPage != echoFx && wordsPage != doubleFx && wordsPage != eqFx))
    {
        wordsKnobKey.clear();
        if (wordsWindow.knobsFor.isNotEmpty()) { wordsWindow.knobsFor.clear(); wordsWindow.repaint(); }
        return;
    }
    {   // say which words the knobs are setting
        juce::StringArray names;
        for (auto& w : wordsWindow.view.words) if (w.selected && (w.effects >> wordsPage & 1)) names.add (w.text.toUpperCase());
        const juce::String page = wordsPage == echoFx ? "ECHO" : wordsPage == doubleFx ? "DOUBLE" : wordsPage == eqFx ? "EQ" : "SPACE";
        juce::String t = page + " KNOBS: " + (names.isEmpty() ? juce::String ("THE NEXT WORDS YOU GIVE " + page)
                                                              : names.size() <= 3 ? names.joinIntoString (", ") : names[0] + " AND " + juce::String (names.size() - 1) + " MORE");
        if (t != wordsWindow.knobsFor) { wordsWindow.knobsFor = t; wordsWindow.repaint(); }
    }
    // the selected words that have the effect on this page
    juce::String key; key << wordsPage << ":";
    const WordsView::Word* firstWord = nullptr;
    for (auto& w : wordsWindow.view.words)
        if (w.selected && (w.effects >> wordsPage & 1)) { key << w.id << ","; if (firstWord == nullptr) firstWord = &w; }
    if (key != wordsKnobKey)
    {
        wordsKnobKey = key;
        if (firstWord != nullptr)   // the knobs show the (first) selected word's own settings
        {
            const auto* ids = wordsPage == echoFx ? echoSet : wordsPage == doubleFx ? doubleSet : wordsPage == eqFx ? eqSet : throwSet;
            const int count = wordsPage == echoFx ? numEcho : wordsPage == doubleFx ? numDouble : wordsPage == eqFx ? numEq : numThrow;
            const auto& src = wordsPage == echoFx ? firstWord->echoSet : wordsPage == doubleFx ? firstWord->doubleSet : wordsPage == eqFx ? firstWord->eqSet : firstWord->throwSet;
            for (int i = 0; i < count; ++i)
                if (auto* p = proc.apvts.getParameter (sharedIDs[ids[i]]))
                {
                    const float n = p->convertTo0to1 (src[(size_t) i]);
                    if (std::abs (p->getValue() - n) > 1.0e-5f) { p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture(); }
                }
        }
        wordsMirror = wordsKnobValues (wordsPage);
        return;
    }
    if (firstWord == nullptr) return;   // (no such word selected: the knobs are the settings the next word will start with)
    auto now = wordsKnobValues (wordsPage);
    if (now != wordsMirror)   // a knob turned: the selected words take it
    {
        wordsMirror = now;
        WordsAction a; a.kind = WordsAction::settings; a.first = wordsPage; a.values = now;
        proc.wordsAction (a);
        auto v = proc.getWordsView();
        if (v.ara) wordsWindow.setView (std::move (v));
    }
}

// Duality's presets: built in (DualityShared.h), your own, and your default for each effect, kept in
// "Duality presets.xml" beside the other Duality files (shared by every song and every Duality)
namespace DualityUserPresets
{
    static juce::File file()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Reluctant Astronaut").getChildFile ("Duality").getChildFile ("Duality presets.xml");
    }
    static std::unique_ptr<juce::XmlElement> load()
    {
        auto x = juce::parseXML (file());
        if (x == nullptr || ! x->hasTagName ("DualityPresets")) x = std::make_unique<juce::XmlElement> ("DualityPresets");
        return x;
    }
    static void save (const juce::XmlElement& x) { file().getParentDirectory().createDirectory(); x.writeTo (file()); }
    static std::vector<float> valuesOf (const juce::XmlElement& e)
    {
        std::vector<float> v; for (auto& t : juce::StringArray::fromTokens (e.getStringAttribute ("values"), " ", "")) v.push_back (t.getFloatValue());
        return v;
    }
    static juce::String text (const std::vector<float>& v) { juce::String s; for (float f : v) s << juce::String (f, 4) << " "; return s.trim(); }
    // your presets for an effect: name and values
    static std::vector<std::pair<juce::String, std::vector<float>>> mine (int effect)
    {
        std::vector<std::pair<juce::String, std::vector<float>>> r;
        auto x = load();
        for (auto* e : x->getChildWithTagNameIterator ("Preset"))
            if (e->getIntAttribute ("effect", -1) == effect) r.push_back ({ e->getStringAttribute ("name"), valuesOf (*e) });
        return r;
    }
    static void add (int effect, const juce::String& name, const std::vector<float>& v)
    {
        auto x = load();
        for (auto* e : x->getChildWithTagNameIterator ("Preset"))   // (the same name again: replaced)
            if (e->getIntAttribute ("effect", -1) == effect && e->getStringAttribute ("name") == name) { e->setAttribute ("values", text (v)); save (*x); return; }
        auto* e = x->createNewChildElement ("Preset");
        e->setAttribute ("effect", effect); e->setAttribute ("name", name); e->setAttribute ("values", text (v));
        save (*x);
    }
    static void remove (int effect, const juce::String& name)
    {
        auto x = load();
        for (auto* e : x->getChildWithTagNameIterator ("Preset"))
            if (e->getIntAttribute ("effect", -1) == effect && e->getStringAttribute ("name") == name) { x->removeChildElement (e, true); break; }
        save (*x);
    }
    std::vector<float> defaultFor (int effect)
    {
        auto x = load();
        for (auto* e : x->getChildWithTagNameIterator ("Default"))
            if (e->getIntAttribute ("effect", -1) == effect) return valuesOf (*e);
        return {};
    }
    static void setDefault (int effect, const std::vector<float>& v)
    {
        auto x = load();
        for (auto* e : x->getChildWithTagNameIterator ("Default"))
            if (e->getIntAttribute ("effect", -1) == effect) { e->setAttribute ("values", text (v)); save (*x); return; }
        auto* e = x->createNewChildElement ("Default"); e->setAttribute ("effect", effect); e->setAttribute ("values", text (v));
        save (*x);
    }
}

// The EMT-140's menu: its built-in settings, your own, copy and paste, and your default for every new Duality
void ArtifactsEditor::showPlateMenu()
{
    static const char* const ids[] = { "pdecay", "pdamp", "ppre", "plowcut", "phighcut", "pduck", "width" };
    static constexpr int count = 7, plateEffect = 10;   // (the presets file keeps the plate's under "effect 10")
    static std::vector<float> clip;
    struct Built { const char* name; float v[count]; };
    static const Built built[] = {
        { "Vocal plate",     { 2.2f, 0.35f, 20.0f, 150.0f, 11000.0f, 0.25f, 1.0f } },
        { "Short & bright",  { 1.1f, 0.15f, 10.0f, 180.0f, 15000.0f, 0.2f, 1.0f } },
        { "Long & dark",     { 4.5f, 0.65f, 35.0f, 120.0f, 6500.0f, 0.3f, 1.2f } },
        { "Ambient wash",    { 7.5f, 0.45f, 70.0f, 200.0f, 9000.0f, 0.4f, 1.5f } },
        { "Clear of the voice", { 2.8f, 0.35f, 60.0f, 200.0f, 10000.0f, 0.7f, 1.0f } } };
    auto current = [this]
    {
        std::vector<float> v;
        for (auto* id : ids) v.push_back (proc.apvts.getRawParameterValue (id)->load());
        return v;
    };
    const auto mine = DualityUserPresets::mine (plateEffect);
    juce::PopupMenu m, del;
    m.addSectionHeader ("EMT-140 PRESETS");
    for (int i = 0; i < (int) std::size (built); ++i) m.addItem (1 + i, built[i].name);
    if (! mine.empty())
    {
        m.addSeparator(); m.addSectionHeader ("MY PRESETS");
        for (int i = 0; i < (int) mine.size(); ++i) { m.addItem (100 + i, mine[(size_t) i].first); del.addItem (300 + i, mine[(size_t) i].first); }
    }
    m.addSeparator();
    m.addItem (200, "Save these settings as a preset...");
    m.addItem (203, "Copy the plate's settings");
    m.addItem (204, "Paste the plate's settings", ! clip.empty());
    m.addSeparator();
    m.addItem (201, "Make these my default (every new Duality starts with them)");
    if (! DualityUserPresets::defaultFor (plateEffect).empty()) m.addItem (202, "Forget my default (back to Vocal plate)");
    if (! mine.empty()) m.addSubMenu ("Delete a preset", del);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&plateMenuHit),
                     [safe = juce::Component::SafePointer<ArtifactsEditor> (this), mine, current] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto apply = [&] (const std::vector<float>& v)
        {
            for (int i = 0; i < count && i < (int) v.size(); ++i)
                if (auto* p = safe->proc.apvts.getParameter (ids[i]))
                { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v[(size_t) i])); p->endChangeGesture(); }
        };
        if (r >= 1 && r <= (int) std::size (built)) apply (std::vector<float> (built[r - 1].v, built[r - 1].v + count));
        else if (r >= 100 && r < 100 + (int) mine.size()) apply (mine[(size_t) r - 100].second);
        else if (r >= 300 && r < 300 + (int) mine.size()) DualityUserPresets::remove (plateEffect, mine[(size_t) r - 300].first);
        else if (r == 203) clip = current();
        else if (r == 204) apply (clip);
        else if (r == 201) DualityUserPresets::setDefault (plateEffect, current());
        else if (r == 202) { auto x = DualityUserPresets::load(); for (auto* e : x->getChildWithTagNameIterator ("Default")) if (e->getIntAttribute ("effect", -1) == plateEffect) { x->removeChildElement (e, true); break; } DualityUserPresets::save (*x); }
        else if (r == 200)
        {
            auto* w = new juce::AlertWindow ("Save EMT-140 preset", "A name for these settings:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", {});
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            const auto values = current();
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, values] (int b)
            {
                const auto n = w->getTextEditorContents ("name").trim();
                if (b == 1 && n.isNotEmpty()) DualityUserPresets::add (plateEffect, n, values);
            }), true);
        }
    });
}

void ArtifactsEditor::choosePreset()
{
    using namespace DualityParams;
    const int fx = wordsPage;
    const Index* ids = fx == echoFx ? echoSet : fx == doubleFx ? doubleSet : fx == eqFx ? eqSet : throwSet;
    const int count = fx == echoFx ? numEcho : fx == doubleFx ? numDouble : fx == eqFx ? numEq : numThrow;
    const juce::String name = fx == echoFx ? "Echo" : fx == doubleFx ? "Double" : fx == eqFx ? "EQ" : "Space";
    // the built-in ones
    std::vector<std::pair<juce::String, std::vector<float>>> built;
    auto addBuilt = [&] (const char* n, const float* v) { built.push_back ({ n, std::vector<float> (v, v + count) }); };
    if (fx == eqFx) for (auto& p : eqPresets) addBuilt (p.name, p.v);
    else if (fx == echoFx) for (auto& p : echoPresets) addBuilt (p.name, p.v);
    else if (fx == doubleFx) for (auto& p : doublePresets) addBuilt (p.name, p.v);
    else for (auto& p : spacePresets) addBuilt (p.name, p.v);
    const auto mine = DualityUserPresets::mine (fx);

    juce::PopupMenu m, del;
    m.addSectionHeader (name.toUpperCase() + " PRESETS");
    for (int i = 0; i < (int) built.size(); ++i) m.addItem (1 + i, built[(size_t) i].first);
    if (! mine.empty())
    {
        m.addSeparator(); m.addSectionHeader ("MY PRESETS");
        for (int i = 0; i < (int) mine.size(); ++i) { m.addItem (100 + i, mine[(size_t) i].first); del.addItem (300 + i, mine[(size_t) i].first); }
    }
    m.addSeparator();
    m.addItem (200, "Save these settings as a preset...");
    m.addItem (201, "Make these my default for new " + name + " words");
    if (! DualityUserPresets::defaultFor (fx).empty()) m.addItem (202, "Forget my default (new words take the last settings)");
    if (! mine.empty()) m.addSubMenu ("Delete a preset", del);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&eqPresetHit),
                     [safe = juce::Component::SafePointer<ArtifactsEditor> (this), fx, ids, count, name, built, mine] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto apply = [&] (const std::vector<float>& v)
        {
            for (int i = 0; i < count && i < (int) v.size(); ++i)
                if (auto* p = safe->proc.apvts.getParameter (DualityParams::sharedIDs[ids[i]]))
                { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v[(size_t) i])); p->endChangeGesture(); }
            safe->setWordsPage (fx);   // (EQ's title shows the preset it started from)
        };
        if (r >= 1 && r <= (int) built.size()) apply (built[(size_t) r - 1].second);
        else if (r >= 100 && r < 100 + (int) mine.size()) apply (mine[(size_t) r - 100].second);
        else if (r >= 300 && r < 300 + (int) mine.size()) DualityUserPresets::remove (fx, mine[(size_t) r - 300].first);
        else if (r == 201) DualityUserPresets::setDefault (fx, safe->wordsKnobValues (fx));
        else if (r == 202) { auto x = DualityUserPresets::load(); for (auto* e : x->getChildWithTagNameIterator ("Default")) if (e->getIntAttribute ("effect", -1) == fx) { x->removeChildElement (e, true); break; } DualityUserPresets::save (*x); }
        else if (r == 200)
        {
            auto* w = new juce::AlertWindow ("Save " + name + " preset", "A name for these settings:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", {});
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            const auto values = safe->wordsKnobValues (fx);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, fx, values] (int b)
            {
                const auto n = w->getTextEditorContents ("name").trim();
                if (b == 1 && n.isNotEmpty()) DualityUserPresets::add (fx, n, values);
            }), true);
        }
    });
}

// a right-click on a word: its effects (all of them, with their settings) copied, pasted onto the selection, cleared;
// or every word like it selected. The copy is kept while the program runs, so it can go from one track to another.
void ArtifactsEditor::showWordMenu (int index)
{
    static std::vector<float> clip;   // { effects, Space x 8, Echo x 8, EQ x 8, Double x 8 }
    static juce::String clipWord;
    if (index < 0 || index >= (int) wordsWindow.view.words.size()) return;
    const auto w = wordsWindow.view.words[(size_t) index];
    int selected = 0; for (auto& x : wordsWindow.view.words) selected += x.selected ? 1 : 0;
    auto packed = [] (const WordsView::Word& x, int effects)
    {
        std::vector<float> v { (float) effects };
        for (auto* a : { &x.throwSet, &x.echoSet, &x.eqSet, &x.doubleSet }) v.insert (v.end(), a->begin(), a->end());
        return v;
    };
    juce::PopupMenu m;
    m.addSectionHeader ("\"" + w.text + "\"" + (selected > 1 ? "  (" + juce::String (selected) + " words selected)" : juce::String()));
    m.addItem (1, "Copy effects", w.effects != 0);
    m.addItem (2, clip.empty() ? juce::String ("Paste effects") : "Paste effects of \"" + clipWord + "\"" + (selected > 1 ? " onto the selected words" : juce::String()), ! clip.empty());
    m.addItem (3, selected > 1 ? "Clear effects of the selected words" : "Clear effects", true);
    m.addSeparator();
    m.addItem (4, "Select every word with the same effects", w.effects != 0);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ArtifactsEditor> (this), w, packed] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        WordsAction a;
        if (r == 1) { clip = packed (w, w.effects); clipWord = w.text; return; }
        if (r == 2) { a.kind = WordsAction::paste; a.values = clip; }
        if (r == 3) { a.kind = WordsAction::paste; a.values = packed (w, 0); }
        if (r == 4) { a.kind = WordsAction::selectLike; a.first = w.id; }
        if (safe->wordsWindow.onAction) safe->wordsWindow.onAction (a);
    });
}

juce::String ArtifactsEditor::wordsPageTitle() const
{
    static const char* names[] = { "Space", "Echo", "EQ", "Double", "", "" };
    auto t = juce::String::fromUTF8 ("Words \xc2\xb7 ") + names[juce::jlimit (0, 5, wordsPage)];
    if (wordsPage == DualityParams::eqFx)   // and the preset it started from
        if (auto* v = proc.apvts.getRawParameterValue ("qpreset"))
            t << juce::String::fromUTF8 (" \xc2\xb7 ") << DualityParams::eqPresets[juce::jlimit (0, DualityParams::numEqPresets - 1, juce::roundToInt (v->load()))].name;
    return t;
}

void ArtifactsEditor::setWordsPage (int k)
{
    if (mockVariant != 3) return;
    const bool layoutChanges = (wordsPage == DualityParams::echoFx) != (juce::jlimit (0, 5, k) == DualityParams::echoFx);
    wordsPage = juce::jlimit (0, 5, k);
    throwPage = wordsPage == 0 || wordsPage == DualityParams::eqFx;   // (Space and EQ: Size / Low Freq bottom left, no Type)
    if (layoutChanges) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ArtifactsEditor> (this)] { if (sp != nullptr) { sp->resized(); sp->repaint(); } });   // (Echo's knobs sit differently)
    applyKeys.edit = wordsPage; applyKeys.repaint();
    if (auto* v = proc.apvts.getRawParameterValue ("esync")) wordsSync = v->load() > 0.5f;
    auto show = [] (Knob* kn, bool on) { kn->slider.setVisible (on); kn->readout.setVisible (on); kn->printed = on; };
    if (throwPage)
    {
        vDrive->name = "Decay"; bias->name = "Pre-delay"; wear->name = "Size"; sag->name = "Tone"; vMix->name = "Amount";
        show (vType, false); show (wear, true);
        noiseSwitch.setTooltip ("Freeze: the bloom's tail hangs on");
    }
    show (tSat, wordsPage == DualityParams::eqFx || wordsPage == DualityParams::doubleFx);   // (EQ's Low, Double's Fade)
    vDrive->slider.getProperties().set ("brass", wordsPage != DualityParams::eqFx);   // (the EQ's three gains look alike)
    tSat->slider.getProperties().set ("brass", false);
    eqPresetHit.setVisible (wordsPage >= 0 && wordsPage <= DualityParams::doubleFx);
    if (wordsPage == DualityParams::eqFx)
    {
        tSat->name = "Low"; vDrive->name = "Mid"; bias->name = "High"; wear->name = "Low Freq"; sag->name = "Mid Freq"; vMix->name = "High Freq";
        show (vType, false); show (wear, true);
    }
    else if (wordsPage == DualityParams::doubleFx)
    {
        vDrive->name = "Timing"; bias->name = "Detune"; sag->name = "Spread"; vMix->name = "Amount"; vType->name = "Voices"; tSat->name = "Fade";
        vType->stepLabels = { "ONE", "TWO" }; vType->steps = 2;
        vType->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.7f, juce::MathConstants<float>::pi * 2.3f, true);
        show (vType, true); show (wear, false);
    }
    else if (wordsPage == DualityParams::echoFx)   // (Space keeps its own names, set above)
    {
        vDrive->name = "Time"; bias->name = "Feedback"; sag->name = "Tone"; vMix->name = "Amount"; vType->name = "Type";
        wear->name = "Spacing";   // (Time: when the first repeat comes; Spacing: how far apart the rest are, as a part of Time)
        // Tape (in the middle), or where the repeats go: side to side, scattered at random, from the centre out
        vType->stepLabels = { "TAPE", "PING-PONG", "SCATTER", "CENTRE" }; vType->steps = 4;
        vType->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.5f, juce::MathConstants<float>::pi * 2.5f, true);
        show (vType, true); show (wear, true);
        noiseSwitch.setTooltip (wordsPage == 1 ? "Sync: echo time in note values from the song's tempo" : "This effect's settings arrive with it");
    }
    noiseSwitch.setVisible (wordsPage <= 1); noiseLamp.setVisible (wordsPage <= 1);   // (Sync for Echo, Freeze for Space)
    for (auto* kn : { vDrive, bias, sag, vType, vMix, wear, tSat })
    {
        kn->attachment.reset();
        kn->slider.onValueChange = nullptr;
        const auto id = rid (kn->slider.getName());
        if (id.isNotEmpty() && proc.apvts.getParameter (id) != nullptr)
            kn->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, kn->slider);
    }
    if (laidOut)   // the knobs move, and the names printed on the plate change with them
    {
        layoutPanel();
        renderPlate();
        plateArea.image = &plate;
    }
    resized();
    repaint();
}

juce::String ArtifactsEditor::rid (const juce::String& slot) const
{
    // The panel is built from slots (the names of the Console and Kintsugi controls); the other plugins
    // bind their own controls to the same slots
    if (mockVariant == 2)   // the Console: its Auto Gain lamp and lever, and the 1073 EQ's knobs
    {
        static const std::pair<const char*, const char*> map[] = { { "tapeon", "autogain" }, { "hum", "eqlow" }, { "wow", "eqlowf" },
            { "sag", "eqmid" }, { "flutter", "eqmidf" }, { "bias", "eqhigh" } };
        for (auto& m : map) if (slot == m.first) return m.second;
    }
    if (mockVariant == 5)   // Equanimity: the slots that carry its controls; every other slot has no parameter
    {
        static const std::pair<const char*, const char*> banked[] = {   // the controls each bank has its own copy of
            { "cdrive", "loboost" }, { "hum", "loatten" }, { "xfmr", "lofreq" }, { "vdrive", "hiboost" }, { "bias", "bw" },
            { "vtype", "hifreq" }, { "sag", "hiatten" }, { "speed", "attensel" },
            { "glue", "mlpeak" }, { "tone", "mdip" }, { "vmix", "mhpeak" }, { "wow", "mlfreq" }, { "flutter", "mdfreq" }, { "wear", "mhfreq" } };
        for (auto& m : banked)
            if (slot == m.first) return juce::String (eqBank == 1 ? "m_" : eqBank == 2 ? "s_" : "") + m.second;
        static const std::pair<const char*, const char*> shared[] = {
            { "consoleon", "eqin" }, { "valveon", "solo" }, { "tapeon", "autogain" }, { "noiseon", "noise" }, { "output", "output" } };
        for (auto& m : shared)
            if (slot == m.first) return m.second;
        return {};
    }
    if (mockVariant == 3)   // Duality's Words knobs: the settings of the effect on the page
    {
        const bool wordsSlot = slot == "vdrive" || slot == "bias" || slot == "sag" || slot == "vtype" || slot == "vmix" || slot == "wear" || slot == "noiseon" || slot == "tsat";
        if (wordsSlot)
        {
            if (wordsPage == DualityParams::eqFx)
                return slot == "tsat" ? "qlowg" : slot == "vdrive" ? "qmidg" : slot == "bias" ? "qhighg" : slot == "wear" ? "qlowf"
                     : slot == "sag" ? "qmidf" : slot == "vmix" ? "qhighf" : "";
            if (wordsPage == 1)
                return slot == "vdrive" ? (wordsSync ? "enote" : "etime") : slot == "bias" ? "efb" : slot == "sag" ? "etone"
                     : slot == "vtype" ? "etype" : slot == "vmix" ? "eamt" : slot == "noiseon" ? "esync" : slot == "wear" ? "espace" : "";
            if (wordsPage == DualityParams::doubleFx)
                return slot == "vdrive" ? "dtime" : slot == "bias" ? "ddetune" : slot == "vtype" ? "dvoices" : slot == "sag" ? "dspread"
                     : slot == "vmix" ? "damt" : slot == "tsat" ? "dfade" : "";
            if (wordsPage == 0)
                return slot == "vdrive" ? "tdecay" : slot == "bias" ? "tpre" : slot == "wear" ? "tsize" : slot == "sag" ? "ttone"
                     : slot == "vmix" ? "tamt" : slot == "noiseon" ? "tfreeze" : "";
            return {};   // the other effects: their settings arrive with them
        }
    }
    struct Map { const char* slot; const char* duality; const char* anemoia; };
    static const Map map[] = {
        { "cdrive",   "pdecay",      "time"      }, { "xfmr",    "perspective", "division" }, { "vtype", "",       "feel"   },
        { "hum",      "pdamp",       "feedback"  }, { "tone",    "plowcut",     "tone"     }, { "wow",   "width",  "width"  },
        { "glue",     "ppre",        "shimmer"   }, { "vdrive",  "",            ""         }, { "bias",  "",       "texture" },
        { "sag",      "",            "blur"      }, { "vmix",    "",            "bloom"    }, { "speed", "",       "pattern" },
        { "drift",    "phighcut",    ""          }, { "flutter", "pduck",       ""         },
        { "tsat",     "",            "nostalgia" }, { "wear",    "",            "pitch"    }, { "consoleon", "", "echoon"  },
        { "tapeon",   "",            "memon"     }, { "valveon", "",            "sync"     },
    };
    if (mockVariant == 3 || mockVariant == 4)
        for (auto& m : map)
            if (slot == m.slot)
                return mockVariant == 3 ? m.duality : m.anemoia;
    return slot;
}

bool ArtifactsEditor::hasParam (const juce::String& slot) const
{
    const auto id = rid (slot);
    return id.isNotEmpty() && proc.apvts.getParameter (id) != nullptr;
}

void ArtifactsEditor::chooseIR()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Impulse responses");
    for (int i = 0; i < proc.irPresetCount(); ++i) m.addItem (1 + i, proc.irPresetName (i));
    m.addSeparator();
    m.addItem (1000, "Load a file...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&irWindow), [this, safe = juce::Component::SafePointer<ArtifactsEditor> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r < 1000) { proc.loadIRPreset (r - 1); return; }
        irChooser = std::make_shared<juce::FileChooser> ("Choose an impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        irChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            const auto err = safe->proc.loadIR (fc.getResult());
            if (err.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Impulse response", err);
        });
    });
}

float ArtifactsEditor::paramValue (const juce::String& slot, float fallback) const
{
    const auto id = rid (slot);
    if (id.isNotEmpty())
        if (auto* v = proc.apvts.getRawParameterValue (id))
            return v->load();
    return fallback;
}

ArtifactsEditor::Knob& ArtifactsEditor::addKnob (const juce::String& paramId, const juce::String& name, int steps)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->steps = steps;
    k->slider.setName (paramId);
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->slider.setMouseDragSensitivity (steps > 1 ? (steps > 4 ? 260 : 120) : 220);
    plateArea.addAndMakeVisible (k->slider);

    k->readout.setJustificationType (juce::Justification::centred);
    k->readout.setFont (KintsugiFonts::serif (11.5f, false));
    k->readout.setColour (juce::Label::textColourId, Palette::cream.withAlpha (0.92f));
    k->readout.setInterceptsMouseClicks (false, false);
    plateArea.addAndMakeVisible (k->readout);

    if (hasParam (paramId))
        k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, rid (paramId), k->slider);
    else
        k->slider.setEnabled (false);   // this plugin has no such control
    knobs.push_back (std::move (k));
    return *knobs.back();
}

ArtifactsEditor::Knob& ArtifactsEditor::addSwitch (const juce::String& paramId, const juce::String& name,
                                                                         juce::StringArray labels, float spread)
{
    // Fairchild-style pointer knob for stepped choices, labels printed at each position
    auto& k = addKnob (paramId, name, labels.size());
    k.slider.getProperties().set ("pointer", true);
    k.stepLabels = labels;
    const float pi = juce::MathConstants<float>::pi;
    k.slider.setRotaryParameters (pi * (2.0f - spread), pi * (2.0f + spread), true);
    return k;
}

void ArtifactsEditor::applyTextBoost (float b)
{
    if (std::abs (b - KintsugiFonts::boost) < 0.01f && ! plate.isNull()) return;
    KintsugiFonts::boost = b;
    for (auto& k : knobs)   // the value readouts: their own size times the boost
    {
        auto& props = k->readout.getProperties();
        if (! props.contains ("baseH")) props.set ("baseH", k->readout.getFont().getHeight() / 1.0f);
        k->readout.setFont (k->readout.getFont().withHeight ((float) (double) props["baseH"] * b));
    }
    if (laidOut)
    {
        renderPlate();
        plateArea.image = &plate;
        renderHousing();
    }
    repaint();
    plateArea.repaint();
}

void ArtifactsEditor::timerCallback()
{
    if (std::abs (pendingTextBoost - KintsugiFonts::boost) > 0.01f && juce::Time::getMillisecondCounterHiRes() - resizeAt > 250.0)
        applyTextBoost (pendingTextBoost);
    bool cOn = paramValue ("consoleon", 1.0f) > 0.5f;
    bool vOn = paramValue ("valveon", 1.0f) > 0.5f;
    bool tOn = paramValue ("tapeon", 1.0f) > 0.5f;
    bool timeOn = true, gridOn = true;

    if (mockVariant == 5)   // Equanimity: EQ IN lights its lamp; the Path keys follow the mode; Solo follows the chosen channel
    {
        cOn = paramValue ("consoleon", 1.0f) > 0.5f;
        vOn = paramValue ("valveon", 0.0f) > 0.5f;   // solo
        consoleLamp.setGlow (cOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (paramValue ("tapeon", 0.0f) > 0.5f ? 1.0f : 0.0f);
        {
            const int bank = eqBankOf (proc.apvts);
            const bool linkNow = eqLinked (proc.apvts);
            if (bank != eqBank || linkNow != eqLinkShown) { eqBank = bank; eqLinkShown = linkNow; rebindBank(); }
            const auto raw = [this] (const char* id) { auto* v = proc.apvts.getRawParameterValue (id); return v != nullptr ? v->load() : 0.0f; };
            modeButtons.setState (juce::roundToInt (raw ("msmode")), juce::roundToInt (raw ("msedit")),
                                  (bankDirty (0) ? 1 : 0) | (bankDirty (1) ? 2 : 0) | (bankDirty (2) ? 4 : 0));
            const bool soloing = vOn && bank != 0 && ! linkNow;   // solo means something on Mid or on Side alone
            valveLamp.setGlow (soloing ? 1.0f : 0.0f);
            const float a = (bank == 0 || linkNow) ? 0.45f : 1.0f;
            valveLamp.setAlpha (a); valveSwitch.setAlpha (a);
        }
    }
    else if (mockVariant == 3)   // Duality: the Perspective knob decides which of the two reverbs is heard
    {
        const int persp = juce::roundToInt (paramValue ("xfmr", 1.0f));   // 0 Object (algorithmic), 1 Kensho (both), 2 Subject (impulse response)
        cOn = persp <= 1; tOn = persp >= 1;
        for (auto* k : { cDrive, hum, glue, tone, drift, flutter }) k->slider.setEnabled (cOn);
        for (auto* k : { vDrive, bias, sag, vType, vMix, wear, tSat }) k->slider.setEnabled (tOn && hasParam (k->slider.getName()));   // the words' settings arrive with ARA
        consoleLamp.setGlow (cOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (tOn ? 1.0f : 0.0f);
        {   // Sync (Echo) / Freeze (Throw)
            const bool nOn = hasParam ("noiseon") && paramValue ("noiseon", 0.0f) > 0.5f;
            noiseSwitch.setOn (nOn); noiseLamp.setGlow (tOn && nOn ? 1.0f : 0.0f);
            if (wordsPage == 1 && nOn != wordsSync) setWordsPage (1);   // Time: note values or ms
        }
        syncWordSettings();
        if (wordsWindow.live)   // the Focus keys show the effects on the selected words
        {
            int mask = 0;
            for (auto& w : wordsWindow.view.words) if (w.selected) mask |= w.effects;
            if (mask != applyKeys.onMask) { applyKeys.onMask = mask; applyKeys.repaint(); }
        }
        {   // the Words window: the vocal event Duality is bound to (ARA), refreshed some 20 times a second
            if (++wordsTick % 3 == 0 && ! previewLive)
            {
                auto v = proc.getWordsView();
                if (v.ara || wordsWindow.live) wordsWindow.setView (std::move (v));
            }
        }
    }
    else if (mockVariant == 4)   // Anemoia: Echos and Memories each have their own in/out switch; Sync picks the time source
    {
        const bool sync = vOn;
        timeOn = ! sync; gridOn = sync;
        cDrive->slider.setEnabled (cOn && timeOn);
        iron->slider.setEnabled (cOn && gridOn); vType->slider.setEnabled (cOn && gridOn);
        for (auto* k : { hum, tone }) k->slider.setEnabled (cOn);
        for (auto* k : { bias, sag, vMix, glue, speed, tSat, wear }) k->slider.setEnabled (tOn);
        consoleLamp.setGlow (cOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (tOn ? 1.0f : 0.0f);
        valveLamp.setGlow (sync ? 1.0f : 0.0f);
    }
    else
    {
        for (auto* k : { cDrive, iron, hum, channel, glue, drift }) k->slider.setEnabled (cOn && hasParam (rid (k == cDrive ? "cdrive" : k == iron ? "xfmr" : k == hum ? "hum" : k == channel ? "channel" : k == glue ? "glue" : "drift")));
        for (auto* k : { vDrive, bias, sag, vType, tone, vMix }) k->slider.setEnabled (vOn && hasParam ("valveon"));
        for (auto* k : { speed, tSat, wow, flutter, wear }) k->slider.setEnabled (tOn && hasParam ("tapeon"));
        consoleLamp.setGlow (cOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (tOn ? 1.0f : 0.0f);
    }
    if (mockVariant == 1) hum->slider.setEnabled (true);   // hum lives on the Kintsugi on its own: not tied to a section switch
    if (mockVariant == 2) for (auto* k : { hum, wow, sag, flutter, bias }) k->slider.setEnabled (vOn);   // the Console: the EQ is the preamp's
    if (mockVariant == 6)   // Samadhi: the hero and Warmth belong to no one stage; the slow stage's lamp is its own
    {
        drift->slider.setEnabled (true); tSat->slider.setEnabled (true); tone->slider.setEnabled (true);
        wow->slider.setEnabled (cOn); sag->slider.setEnabled (vOn);
        valveLamp.setGlow (vOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (tOn ? 1.0f : 0.0f);
    }
    if (mockVariant == 7)   // Mettā: the hero and the output belong to no one section; Learn and Delta light their own lamps
    {
        drift->slider.setEnabled (true); vType->slider.setEnabled (true); wow->slider.setEnabled (cOn);
        valveLamp.setGlow (vOn ? 1.0f : 0.0f);
        tapeLamp.setGlow (tOn ? 1.0f : 0.0f);
        const bool dOn = paramValue ("noiseon", 0.0f) > 0.5f;
        noiseSwitch.setOn (dOn); noiseLamp.setGlow (dOn ? 1.0f : 0.0f);
        if (const float lo = paramValue ("cdrive", 250.0f), hi = paramValue ("hum", 14000.0f); lo != spectrumWindow.lowHz || hi != spectrumWindow.highHz)
        { spectrumWindow.lowHz = lo; spectrumWindow.highHz = hi; spectrumWindow.repaint(); }
        spectrumWindow.essHz = paramValue ("sag", 6500.0f);
        spectrumWindow.source = vType->stepLabels[juce::jlimit (0, 4, juce::roundToInt (paramValue ("vtype", 0.0f)))];
        spectrumWindow.delta = dOn; spectrumWindow.learning = tOn;
        if (SpectrumView v; proc.getSpectrumView (v))   // the live picture, some 30 times a second
        {
            spectrumWindow.spectrum = std::move (v.in); spectrumWindow.shape = std::move (v.shape); spectrumWindow.cut = std::move (v.cut);
            spectrumWindow.learned = v.learned; spectrumWindow.learning = v.learning; spectrumWindow.quiet = ! v.live;
            auto db = [] (float x) { return x < 0.05f ? juce::String ("0.0 dB") : juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (x, 1) + " dB"; };
            spectrumWindow.status = "SMOOTHING " + db (v.smoothDb) + juce::String::fromUTF8 ("   \xc2\xb7   ") + "DE-ESS " + db (v.deessDb);
            spectrumWindow.repaint();
        }
        if (juce::SystemStats::getEnvironmentVariable ("METTA_GLOW", "").isEmpty())
        {
            // Love glows with how deep it works where it works (full at about 2.5 dB), soft smoothing and de-essing alike, breathing with the sound: up in ~20 ms, down in ~150 ms;
            // past about 2 o'clock the glass runs hot - too much
            const bool on = proc.isEngaged();
            const double target = on ? juce::jlimit (0.0, 1.0, proc.getGainReduction() / 2.5) : 0.0;
            auto& props = drift->slider.getProperties();
            const double now = (double) props.getWithDefault ("glow", 0.0);
            const double k = target > now ? 1.0 - std::exp (-(1.0 / 60.0) / 0.02) : 1.0 - std::exp (-(1.0 / 60.0) / 0.15);
            const double next = now + k * (target - now);
            const double heat = on ? juce::jlimit (0.0, 1.0, (paramValue ("drift", 0.5f) - 0.66) / 0.3) : 0.0;
            bool changed = false;
            if (std::abs (next - now) > 0.002) { props.set ("glow", next); changed = true; }
            if (std::abs (heat - (double) props.getWithDefault ("heat", 0.0)) > 0.002) { props.set ("heat", heat); changed = true; }
            if ((bool) props.getWithDefault ("engaged", true) != on) { props.set ("engaged", on); changed = true; }
            if (changed) drift->slider.repaint();
        }
    }
    consoleSwitch.setOn (cOn);
    valveSwitch.setOn (vOn);
    tapeSwitch.setOn (tOn);
    if (mockVariant == 5)
    {
        const bool nOn = paramValue ("noiseon", 1.0f) > 0.5f;
        noiseSwitch.setOn (nOn);
        noiseLamp.setGlow (nOn ? 1.0f : 0.0f);
    }
    // The valve lamp breathes with how hard the tube is working, and flickers a touch
    const float heatTarget = vOn ? 0.55f + 0.45f * proc.getValveHeat() : 0.0f;
    valveGlow += (heatTarget - valveGlow) * 0.12f;
    {
        const float pk = proc.getPeak();
        peakHold = pk > 0.97f ? 1.0f : peakHold * 0.94f;   // lights when the output reaches full scale, then fades
        peakLamp.setGlow (peakHold);
    }
    if (mockVariant < 3) valveLamp.setGlow (valveGlow * (vOn ? 0.97f + 0.03f * flicker.nextFloat() : 1.0f));

    channelDrum.setIndex (juce::roundToInt (channel->slider.getValue()) - 1);
    speedDrum.setIndex (juce::roundToInt (speed->slider.getValue()));
    xfmrDrum.setIndex (juce::roundToInt (iron->slider.getValue()));
    xfmrDrum.tick();
    channelDrum.tick();
    speedDrum.tick();

    if (false)   // the impulse response window follows what is loaded
    {
        const auto info = proc.getIRInfo();
        if (info.loaded && (irWindow.name != info.name || irWindow.length != info.length || irWindow.peaks.size() != info.peaks.size()))
        {
            irWindow.name = info.name; irWindow.length = info.length; irWindow.rate = info.rate; irWindow.channels = info.format;
            irWindow.peaks = info.peaks; irWindow.repaint();
        }
    }
    if (mockVariant == 4)   // the little drum windows read out what the knobs are set to
    {
        const float ms = proc.getDelayMs();
        dTime.setText (ms >= 1000.0f ? juce::String (ms / 1000.0f, 2) + " S" : juce::String (juce::roundToInt (ms)) + " MS");
        static const char* divs[] = { "1/2", "1/4", "1/8", "1/16", "1/32" };
        static const char* feels[] = { "STRAIGHT", "DOTTED", "TRIPLET" };
        static const char* pats[] = { "SCATTER", "GLIDE", "HOLD", "REVERSE", "SWELL", "CLOUD" };
        dDiv.setText (divs[juce::jlimit (0, 4, juce::roundToInt (paramValue ("xfmr", 2.0f)))]);
        dFeel.setText (feels[juce::jlimit (0, 2, juce::roundToInt (paramValue ("vtype", 0.0f)))]);
        dPat.setText (pats[juce::jlimit (0, 5, juce::roundToInt (paramValue ("speed", 0.0f)))]);
        const int st = juce::roundToInt (paramValue ("wear", 0.0f));
        dPitch.setText ((st > 0 ? "+" : "") + juce::String (st) + " ST");
    }
    if (mockVariant == 6)   // Samadhi's meter: the fast stage's reduction, the slow stage's, or the output
    {
        const int mode = juce::roundToInt (paramValue ("meter", 2.0f));
        meterSwitch.setMode (mode);
        if (mode < 2) { vuL.setDirectVU (-proc.getStageReduction (mode)); vuR.setDirectVU (-proc.getStageReduction (mode)); }
        else { vuL.setMeanSquare (proc.getMeterLevel (0)); vuR.setMeanSquare (proc.getMeterLevel (1)); }
        if (juce::SystemStats::getEnvironmentVariable ("SAMADHI_GLOW", "").isEmpty())
        {
            // the hero pulses with the compression, like a lamp on the gain reduction: it brightens at once as a word is
            // caught (about 20 ms) and sinks back as the compressor lets go (about 150 ms), so it breathes with the voice.
            // Full amber at about 5 dB; past 2 o'clock the glass runs hotter (towards orange, a white core): a warning
            const bool on = proc.isEngaged();
            const double target = on ? juce::jlimit (0.0, 1.0, proc.getGainReduction() / 5.0) : 0.0;
            auto& props = drift->slider.getProperties();
            const double now = (double) props.getWithDefault ("glow", 0.0);
            const double k = target > now ? 1.0 - std::exp (-(1.0 / 60.0) / 0.02) : 1.0 - std::exp (-(1.0 / 60.0) / 0.15);
            const double next = now + k * (target - now);
            const double heat = on ? juce::jlimit (0.0, 1.0, (paramValue ("drift", 0.5f) - 0.62) / 0.3) : 0.0;
            bool changed = false;
            if (std::abs (next - now) > 0.002) { props.set ("glow", next); changed = true; }
            if (std::abs (heat - (double) props.getWithDefault ("heat", 0.0)) > 0.002) { props.set ("heat", heat); changed = true; }
            if ((bool) props.getWithDefault ("engaged", true) != on) { props.set ("engaged", on); changed = true; }
            if (changed) drift->slider.repaint();
        }
    }
    else if (mockVariant == 2)   // the Console's meter: what goes in, or what comes out (the lever's top and bottom)
    {
        const bool in = juce::roundToInt (paramValue ("meter", 1.0f)) == 0;
        meterSwitch.setMode (in ? 0 : 2);
        vuL.setMeanSquare (in ? proc.getInputLevel (0) : proc.getMeterLevel (0));
        vuR.setMeanSquare (in ? proc.getInputLevel (1) : proc.getMeterLevel (1));
    }
    else
    {
        vuL.setMeanSquare (proc.getMeterLevel (0));
        vuR.setMeanSquare (proc.getMeterLevel (1));
    }
    vuL.tick (1.0f / 60.0f);
    vuR.tick (1.0f / 60.0f);

    for (auto& k : knobs)
    {
        const bool show = k->alwaysShowValue || k->slider.isMouseOverOrDragging();
        const auto text = show ? k->slider.getTextFromValue (k->slider.getValue()) : juce::String();
        if (k->alwaysShowValue)
            k->readout.setAlpha (k->slider.isEnabled() ? 1.0f : 0.45f);
        if (k->readout.getText() != text)
            k->readout.setText (text, juce::dontSendNotification);
    }
}

//==============================================================================
void ArtifactsEditor::placeKnob (Knob& k, float col, int row, juce::Point<int> origin, int cw)
{
    if (cw <= 0) cw = Layout::colW;
    const int cx = origin.x + juce::roundToInt (col * (float) cw) + cw / 2;
    const int top = origin.y + row * Layout::rowH;
    k.slider.setBounds (cx - Layout::knobSize / 2, top, Layout::knobSize, Layout::knobSize);
    k.readout.setBounds (cx - Layout::colW / 2, top + Layout::knobSize + 18, Layout::colW, 15);
}

void ArtifactsEditor::resized()
{
    uiScale = juce::jlimit (0.25f, 2.0f, (float) getWidth() / (float) designW());
    if (std::abs (uiScale - 1.0f) < 0.002f) uiScale = 1.0f;
    if (sizeReady) proc.apvts.state.setProperty ("uiScale", uiScale, nullptr);   // reopens at the size it was left at
    if (! laidOut) { layoutPanel(); laidOut = true; }   // everything is placed once, at the design size
    if (plate.isNull())   // the plate and the case are drawn once, at twice the design size; resizing only scales them
    {
        renderPlate();
        plateArea.image = &plate;
        renderHousing();
    }
    // below about 85 % the writing is drawn larger than its share (up to 1.3 times), so values and names stay readable;
    // the plate is re-drawn with it once the resizing has stopped
    pendingTextBoost = juce::jlimit (1.0f, 1.3f, std::round (0.85f / uiScale * 20.0f) / 20.0f);
    resizeAt = juce::Time::getMillisecondCounterHiRes();
    if (! sizeReady || ! isShowing()) applyTextBoost (pendingTextBoost);
    // scale the whole panel to the window (the resize corner itself stays as it is)
    const auto t = juce::AffineTransform::scale (uiScale);
    for (auto* ch : getChildren())
        if (ch != resizableCorner.get())
            ch->setTransform (t);
}

void ArtifactsEditor::layoutPanel()
{
    using namespace Layout;
    plateArea.setBounds (sideW, railH, W, H);
    sections.clear();
    int x = marginX;
    auto addSection = [&] (const juce::String& title, int cols, int cw, PilotLamp* lamp, ToggleSwitch* sw = nullptr)
    {
        sections.push_back ({ title, { x, bracketY, cols * cw, H - bracketY - 20 }, lamp, sw });
        juce::Point<int> origin { x, row1Y };
        x += cols * cw + sectionGap;
        return origin;
    };

    if (mockVariant == 5)
    {
        auto shift = [] (Knob& k, int dx, int dy) { k.slider.setBounds (k.slider.getBounds().translated (dx, dy)); k.readout.setBounds (k.readout.getBounds().translated (dx, dy)); };
        const auto low = addSection ("Low", 2, 112, nullptr);
        placeKnob (*cDrive, 0, 0, low, 112); placeKnob (*hum, 1, 0, low, 112); placeKnob (*iron, 0.5f, 1, low, 112);
        const auto mid = addSection ("Midrange", 3, 112, nullptr);
        placeKnob (*glue, 0, 0, mid, 112); placeKnob (*tone, 1, 0, mid, 112); placeKnob (*vMix, 2, 0, mid, 112);
        placeKnob (*wow, 0, 1, mid, 112); placeKnob (*flutter, 1, 1, mid, 112); placeKnob (*wear, 2, 1, mid, 112);
        const auto high = addSection ("High", 2, 112, nullptr);
        placeKnob (*vDrive, 0, 0, high, 112); placeKnob (*bias, 1, 0, high, 112); placeKnob (*vType, 0.5f, 1, high, 112);
        const auto ha = addSection ("High Atten", 1, 190, nullptr);
        placeKnob (*sag, 0, 0, ha, 190); placeKnob (*speed, 0, 1, ha, 190);
        {   // Path: a brass panel of keys between the EQ and the output, with Solo under it
            const int cx = x + 90;
            modeButtons.setBounds (cx - ModeButtons::panelW / 2, row1Y - 6, ModeButtons::panelW, ModeButtons::panelH);
            valveLamp.setBounds (cx - 24 - 6 - 4, row1Y + 244 - 24, 48, 48);
            valveSwitch.setBounds (cx + 8, row1Y + 244 - 17, 22, 34);
            x += 180 + sectionGap;
            juce::ignoreUnused (shift);
        }
        // a nod to the big Pultec knobs: the cream dials are larger than elsewhere in the suite, on the same centres
        for (auto* k : { cDrive, hum, vDrive, bias, sag, glue, tone, vMix })
        {
            const auto c = k->slider.getBounds().getCentre().translated (0, 4);
            k->slider.setBounds (juce::Rectangle<int> (98, 98).withCentre (c));
            k->readout.setBounds (k->readout.getBounds().translated (0, 11));
        }
        for (auto* k : { iron, vType, speed, wow, flutter, wear })   // the red selectors move down to clear the bigger dials' names
        {
            k->slider.setBounds (k->slider.getBounds().translated (0, 16));
            k->readout.setBounds (k->readout.getBounds().translated (0, 16));
        }
        const auto out = addSection ("Output", 2, outColW, &peakLamp);
        {   // EQ IN: lamp and lever, to the left of the fader
            const int sx = out.x + outColW / 2, sy = row1Y + knobSize / 2 + 2;
            consoleLamp.setBounds (sx - 24 - 6 - 4, sy - 24, 48, 48);
            consoleSwitch.setBounds (sx + 8, sy - 17, 22, 34);
            const int ay = row1Y + 244;   // AUTO GAIN: lamp and lever, under EQ IN
            tapeLamp.setBounds (sx - 24 - 6 - 4, ay - 24, 48, 48);
            tapeSwitch.setBounds (sx + 8, ay - 17, 22, 34);
            const int ny = (sy + ay) / 2;   // NOISE: lamp and lever, between them
            noiseLamp.setBounds (sx - 24 - 6 - 4, ny - 24, 48, 48);
            noiseSwitch.setBounds (sx + 8, ny - 17, 22, 34);
        }
        {
            const int cx = out.x + 2 * outColW - 38;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
        }
        return;
    }
    if (mockVariant == 4)
    {
        const auto ech = addSection ("Echos", 1, 3 * colW + 64, &consoleLamp, &consoleSwitch);
        placeKnob (*cDrive, 0, 0, ech); placeKnob (*iron, 1, 0, ech); placeKnob (*vType, 2, 0, ech);
        placeKnob (*hum, 0, 1, ech); placeKnob (*wow, 1, 1, ech);   // Width moves to Output below
        placeKnob (*tone, 1, 1, ech);
        placeKnob (*hum, 0.5f, 1, ech); placeKnob (*tone, 1.5f, 1, ech);
        {   // Sync: a lamp and switch to the right of the knobs
            const int sx = ech.x + 3 * colW + 30, sy = row1Y + rowH / 2 + knobSize / 2 + 2;
            valveLamp.setBounds (sx - 24 - 6, sy - 24, 48, 48);
            valveSwitch.setBounds (sx + 12, sy - 17, 22, 34);
        }
        const auto mem = addSection ("Memories", 4, colW, &tapeLamp, &tapeSwitch);
        placeKnob (*bias, 0, 0, mem); placeKnob (*sag, 1, 0, mem); placeKnob (*vMix, 2, 0, mem); placeKnob (*glue, 3, 0, mem);
        placeKnob (*speed, 0.5f, 1, mem); placeKnob (*tSat, 1.5f, 1, mem); placeKnob (*wear, 2.5f, 1, mem);
        {   // the hero knob is larger than the rest, on the same centre line
            const auto c = tSat->slider.getBounds().getCentre().translated (0, -2);
            tSat->slider.setBounds (juce::Rectangle<int> (92, 92).withCentre (c));
        }
        const auto out = addSection ("Output", 2, outColW, &peakLamp);
        placeKnob (*mix, 0, 0, out, outColW);
        placeKnob (*wow, 0, 1, out, outColW);
        {
            const int cx = out.x + 2 * outColW - 38;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        auto under = [] (DrumWindow& d, Knob& k, int w) { const auto b = k.slider.getBounds(); d.setBounds (b.getCentreX() - w / 2, b.getBottom() + 19, w, 16); };
        under (dTime, *cDrive, 62); under (dDiv, *iron, 46); under (dFeel, *vType, 64);
        under (dPat, *speed, 66); under (dPitch, *wear, 58);
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
            if (s.toggle != nullptr)
                s.toggle->setBounds (juce::roundToInt (right - 12.0f) - 11, s.bounds.getY() - 17, 22, 34);
        }
        return;
    }
    if (mockVariant == 7)
    {
        auto shift = [] (Knob& k, int dx, int dy) { k.slider.setBounds (k.slider.getBounds().translated (dx, dy)); k.readout.setBounds (k.readout.getBounds().translated (dx, dy)); };
        const auto harsh = addSection ("Harshness", 1, 190, &consoleLamp, &consoleSwitch);   // (where: marked on the chart)
        placeKnob (*glue, 0, 0, harsh, 190); placeKnob (*wow, 0, 1, harsh, 190);
        {   // Love, the hero: much larger, halfway down
            const int cx = x - sectionGap + (164 + sectionGap) / 2, cy = row1Y + knobSize / 2 + 40;
            drift->slider.setBounds (juce::Rectangle<int> (156, 156).withCentre ({ cx, cy }));
            drift->readout.setBounds (cx - colW / 2, cy + 78 + 20, colW, 15);
            x += 164;
        }
        const auto dess = addSection ("De-ess", 2, colW, &valveLamp, &valveSwitch);
        placeKnob (*vDrive, 0, 0, dess); placeKnob (*sag, 1, 0, dess);
        placeKnob (*bias, 0.5f, 1, dess);
        {   // Learn and Delta under Love: lamp and lever, 27 px apart as on the section headings, their names under them
            const auto lb = drift->slider.getBounds();
            const int ly = lb.getBottom() + 58, l1 = lb.getCentreX() - 46, l2 = lb.getCentreX() + 46;
            tapeLamp.setBounds (l1 - 14 - 24, ly - 24, 48, 48); tapeSwitch.setBounds (l1 + 13 - 11, ly - 17, 22, 34);
            noiseLamp.setBounds (l2 - 14 - 24, ly - 24, 48, 48); noiseSwitch.setBounds (l2 + 13 - 11, ly - 17, 22, 34);
        }
        // Output, narrow: Mix over Source in one column, the fader beside them, clear of both
        const int outW = 226;
        const auto out = addSection ("Output", 1, outW, &peakLamp);
        const int c1 = out.x + 58;
        placeKnob (*mix, 0, 0, out, outW); placeKnob (*vType, 0, 1, out, outW);
        shift (*mix, c1 - (out.x + outW / 2), 0); shift (*vType, c1 - (out.x + outW / 2), 0);
        {
            const int cx = out.x + outW - 30;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH - 10;
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        {   // the spectrum window, as wide as the panel
            const int top = row1Y + 2 * rowH + 28;
            spectrumWindow.setBounds (marginX + 22, top + 14, W - 2 * marginX - 48, H - top - 100);   // (inside its brass frame, clear of the maker's name)
        }
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
            if (s.toggle != nullptr)
                s.toggle->setBounds (juce::roundToInt (right - 12.0f) - 11, s.bounds.getY() - 17, 22, 34);
        }
        return;
    }
    if (mockVariant == 6)
    {
        auto shift = [] (Knob& k, int dx, int dy) { k.slider.setBounds (k.slider.getBounds().translated (dx, dy)); k.readout.setBounds (k.readout.getBounds().translated (dx, dy)); };
        const auto fast = addSection ("Fast", 3, colW, &consoleLamp, &consoleSwitch);
        placeKnob (*cDrive, 0, 0, fast); placeKnob (*wow, 1, 0, fast); placeKnob (*iron, 2, 0, fast);
        placeKnob (*hum, 0.5f, 1, fast); placeKnob (*glue, 1.5f, 1, fast);
        {   // the hero between the two compressors, larger, halfway down
            const int cx = x - sectionGap + (150 + sectionGap) / 2, cy = row1Y + rowH / 2 + knobSize / 2 + 6;
            drift->slider.setBounds (juce::Rectangle<int> (104, 104).withCentre ({ cx, cy }));
            drift->readout.setBounds (cx - colW / 2, cy + 52 + 20, colW, 15);
            // Auto Gain: a small lamp and switch under the hero (on: the vocal as loud engaged as bypassed)
            // (lamp and switch 27 px apart, as on the section headings, the pair centred under the hero)
            tapeLamp.setBounds (cx - 14 - 24, cy + 52 + 62 - 24, 48, 48);
            tapeSwitch.setBounds (cx + 13 - 11, cy + 52 + 62 - 17, 22, 34);
            x += 150;
        }
        const auto slow = addSection ("Slow", 2, colW, &valveLamp, &valveSwitch);
        placeKnob (*vDrive, 0, 0, slow); placeKnob (*sag, 1, 0, slow);
        placeKnob (*vType, 0, 1, slow); placeKnob (*bias, 1, 1, slow);
        const auto out = addSection ("Output", 2, outColW, &peakLamp);
        const int vcx = out.x + 134;
        placeKnob (*tSat, 0, 0, out, outColW); placeKnob (*tone, 0, 0, out, outColW); placeKnob (*mix, 0, 0, out, outColW);
        shift (*tSat, vcx - 4 - 94 - (out.x + outColW / 2), 0);   // (wide apart: Saturation and Sidechain are long words)
        shift (*tone, vcx - 4 - (out.x + outColW / 2), 0);
        shift (*mix, vcx - 4 + 90 - (out.x + outColW / 2), 0);
        {
            const int cx = out.x + 2 * outColW - 38;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        const int vuW = 124, vuH = 48, gap = 5, vy = row1Y + knobSize + 66;
        vuL.setBounds (vcx - vuW / 2, vy, vuW, vuH);
        vuR.setBounds (vcx - vuW / 2, vy + vuH + gap, vuW, vuH);
        meterSwitch.setBounds (vcx - vuW / 2 - 6 - 40, vy + vuH + gap / 2 - 17, 22, 34);
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
            if (s.toggle != nullptr)
                s.toggle->setBounds (juce::roundToInt (right - 12.0f) - 11, s.bounds.getY() - 17, 22, 34);
        }
        return;
    }
    if (mockVariant == 2)
    {
        auto shift = [] (Knob& k, int dx, int dy) { k.slider.setBounds (k.slider.getBounds().translated (dx, dy)); k.readout.setBounds (k.readout.getBounds().translated (dx, dy)); };
        const auto pre = addSection ("Preamp", 4, 100, &valveLamp, &valveSwitch);   // Gain over Low Cut, then the EQ: Low, Mid, High
        placeKnob (*vDrive, 0, 0, pre, 100); placeKnob (*vType, 0, 1, pre, 100);
        placeKnob (*hum, 1, 0, pre, 100); placeKnob (*wow, 1, 1, pre, 100);
        placeKnob (*sag, 2, 0, pre, 100); placeKnob (*flutter, 2, 1, pre, 100);
        placeKnob (*bias, 3, 0, pre, 100);
        const auto desk = addSection ("Desk", 2, colW, &consoleLamp, &consoleSwitch);
        placeKnob (*cDrive, 0, 0, desk); placeKnob (*iron, 1, 0, desk);
        placeKnob (*channel, 0.5f, 1, desk);
        const auto out = addSection ("Output", 2, outColW, &peakLamp);
        placeKnob (*mix, 0, 0, out, outColW);
        const int vcx = out.x + 134;
        shift (*mix, vcx - (out.x + outColW / 2), 0);
        {   // Auto Gain: lamp and lever (27 px apart, as on the section headings) left of Mix, its name under them
            const int acx = out.x + 30, acy = row1Y + knobSize / 2 - 6;
            tapeLamp.setBounds (acx - 14 - 24, acy - 24, 48, 48);
            tapeSwitch.setBounds (acx + 13 - 11, acy - 17, 22, 34);
        }
        {
            const int cx = out.x + 2 * outColW - 38;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        // the two edgewise meters stacked under Mix in a hammered frame; the three-way switch on their left
        const int vuW = 124, vuH = 48, gap = 5, vy = row1Y + knobSize + 66;
        vuL.setBounds (vcx - vuW / 2, vy, vuW, vuH);
        vuR.setBounds (vcx - vuW / 2, vy + vuH + gap, vuW, vuH);
        meterSwitch.setBounds (vcx - vuW / 2 - 6 - 40, vy + vuH + gap / 2 - 17, 22, 34);
        {
            const auto cb = channel->slider.getBounds();
            channelDrum.setBounds (cb.getCentreX() - 15, cb.getBottom() + 19, 30, 16);
            const auto xb = iron->slider.getBounds();
            xfmrDrum.setBounds (xb.getCentreX() - 26, xb.getBottom() + 19, 52, 16);
        }
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
            if (s.toggle != nullptr)
                s.toggle->setBounds (juce::roundToInt (right - 12.0f) - 11, s.bounds.getY() - 17, 22, 34);
        }
        return;
    }
    if (mockVariant == 3)
    {
        static constexpr int wordsNudge = 22;
        static constexpr float echoMid = 1.2f;
        auto shift = [] (Knob& k, int dx, int dy) { k.slider.setBounds (k.slider.getBounds().translated (dx, dy)); k.readout.setBounds (k.readout.getBounds().translated (dx, dy)); };
        const auto rev = addSection ("EMT-140", 3, colW, &consoleLamp);
        plateMenuHit.setBounds (rev.x + (3 * colW) / 2 - 90, bracketY - 16, 150, 32);
        plateAreaHit.setBounds (rev.x - 10, bracketY - 16, 3 * colW + 20, 2 * rowH + 60); plateAreaHit.toBack();
        placeKnob (*cDrive, 0, 0, rev); placeKnob (*hum, 1, 0, rev); placeKnob (*glue, 2, 0, rev);
        placeKnob (*tone, 0, 1, rev); placeKnob (*drift, 1, 1, rev); placeKnob (*flutter, 2, 1, rev);
        {
            const juce::Point<int> pc { x, row1Y };
            placeKnob (*iron, 0, 0, pc, 90);
            shift (*iron, 0, rowH / 2 + 4);
            {
                const auto c = iron->slider.getBounds().getCentre();   // slightly larger knob, same centre
                iron->slider.setBounds (juce::Rectangle<int> (114, 114).withCentre (c));
                iron->readout.setBounds (iron->readout.getBounds().translated (0, 19));
            }
            x += 90 + sectionGap + wordsNudge;   // (the Words section sits a little nearer the Output than the Perspective)
        }
        const int wcw = (2 * colW + 16 + 130 + 18) / 3;
        const auto ir = addSection (wordsPageTitle(), 3, wcw, &tapeLamp);
        x -= wordsNudge;
        const bool echoPage = wordsPage == DualityParams::echoFx;
        if (echoPage)   // Echo: Time, Spacing, Feedback over Type, Tone, Amount; SYNC above Time
        {   // (Spacing and Tone nearer Feedback and Amount: room for the Type knob's CENTRE)
            placeKnob (*vDrive, 0, 0, ir, wcw); placeKnob (*wear, echoMid, 0, ir, wcw); placeKnob (*bias, 2, 0, ir, wcw);
            placeKnob (*vType, 0, 1, ir, wcw); placeKnob (*sag, echoMid, 1, ir, wcw); placeKnob (*vMix, 2, 1, ir, wcw);
        }
        else
        {
            placeKnob (*vDrive, 1, 0, ir, wcw); placeKnob (*bias, 2, 0, ir, wcw);
            placeKnob (throwPage ? *wear : *vType, 0, 1, ir, wcw); placeKnob (*sag, 1, 1, ir, wcw); placeKnob (*vMix, 2, 1, ir, wcw);
        }
        placeKnob (*tSat, 0, 0, ir, wcw);   // (the EQ page's Low; hidden on the others)
        eqPresetHit.setBounds (ir.x + (3 * wcw) / 2 - 170, bracketY - 16, 340, 32);
        if (echoPage)   // SYNC: lamp over lever, between Time and Spacing
        {
            const int sx = ir.x + juce::roundToInt (wcw * (0.5f + echoMid + 0.5f) * 0.5f) + 2, sy = row1Y + knobSize / 2 - 4;
            noiseLamp.setBounds (sx - 24, sy - 24 - 10, 48, 48);
            noiseSwitch.setBounds (sx - 11, sy + 18, 22, 34);
        }
        else
        {   // SYNC (Space: FREEZE): lamp and lever, beside Time
            const int sx = ir.x + wcw / 2, sy = row1Y + knobSize / 2 - 4;
            noiseLamp.setBounds (sx - 24 - 6 - 4, sy - 24, 48, 48);
            noiseSwitch.setBounds (sx + 8, sy - 17, 22, 34);
        }
        {   // under the knobs, the whole width: the Apply keys, then the Words window
            // the Words window as wide as the panel (longer phrases), the Focus keys in a row under it
            const int top = row1Y + 2 * rowH + 26, wh = 160;
            wordsWindow.setBounds (marginX + 6, top, W - 2 * marginX - 16, wh);
            applyKeys.row = true;
            applyKeys.keys = { { "SPACE", DualityParams::throwFx }, { "ECHO", DualityParams::echoFx }, { "DOUBLE", DualityParams::doubleFx }, { "EQ", DualityParams::eqFx } };
            applyKeys.setBounds (marginX + 6 - 9, top + wh + 9 + 18, W - 2 * marginX - 16 + 18, ApplyKeys::rowH);   // (as wide as the window's frame)
        }
        const auto out = addSection ("Output", 2, outColW, &peakLamp);
        placeKnob (*mix, 0, 0, out, outColW);
        placeKnob (*wow, 0, 1, out, outColW);
        {
            const int cx = out.x + 2 * outColW - 38;
            const int top = row1Y - 6, bottom = row1Y + 2 * rowH - 26;   // shorter: clear of the Words window
            output->slider.setBounds (cx - 28, top, 56, bottom - top);
            output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        }
        for (auto& s : sections)
        {
            if (s.lamp == nullptr) continue;
            const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
            const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
            const float block = tw + 54.0f;
            const float right = (float) s.bounds.getCentreX() + block * 0.5f;
            s.lamp->setBounds (juce::roundToInt (right - 39.0f) - 24, s.bounds.getY() - 24, 48, 48);
        }
        return;
    }
    const bool mock1 = mockVariant == 1;
    if (! mock1)
    {
        const auto con = addSection ("Console", 3, colW, &consoleLamp, &consoleSwitch);
        placeKnob (*cDrive, 0, 0, con);
        placeKnob (*iron, 1, 0, con);
        placeKnob (*hum, 2, 0, con);
        placeKnob (*channel, 0.5f, 1, con);   // two under three
        placeKnob (*glue, 1.5f, 1, con);
    }

    const auto val = addSection ("Valve", 3, colW, &valveLamp, &valveSwitch);
    placeKnob (*vDrive, 0, 0, val);
    placeKnob (*bias, 1, 0, val);
    placeKnob (*sag, 2, 0, val);
    placeKnob (*vType, 0, 1, val);
    placeKnob (*tone, 1, 1, val);
    placeKnob (*vMix, 2, 1, val);

    const auto tap = addSection ("Tape", 3, colW, &tapeLamp, &tapeSwitch);
    if (mock1) { placeKnob (*speed, 0, 0, tap); placeKnob (*tSat, 1, 0, tap); placeKnob (*hum, 2, 0, tap); }
    else { placeKnob (*speed, 0.5f, 0, tap); placeKnob (*tSat, 1.5f, 0, tap); }
    placeKnob (*wow, 0, 1, tap);
    placeKnob (*flutter, 1, 1, tap);
    placeKnob (*wear, 2, 1, tap);

    const auto out = addSection ("Output", 2, outColW, mock1 ? &peakLamp : nullptr);
    if (false)
    {
        const int mixCx = out.x + 212;
        mix->slider.setBounds (mixCx - knobSize / 2, row1Y, knobSize, knobSize);
        mix->readout.setBounds (mixCx - colW / 2, row1Y + knobSize + 22, colW, 15);
        drift->slider.setBounds (out.x + 58 - 52, row1Y + knobSize / 2 + 8 - 52, 104, 104);
        drift->readout.setBounds (out.x + 58 - colW / 2, row1Y + 130, colW, 15);
        const int cx = out.x + 360 - 38;
        const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
        output->slider.setBounds (cx - 28, top, 56, bottom - top);
        output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
        // VU meters under Mix, down and left of the fader, with the IN / OUT switch beside them
        const int vuW = 112, vuH = 66, gap = 8;
        const int vcx = mixCx - 34, vy = row1Y + knobSize + 62;
        vuL.setBounds (vcx - vuW / 2, vy, vuW, vuH);
        vuR.setBounds (vcx - vuW / 2, vy + vuH + gap, vuW, vuH);
        meterSwitch.setBounds (vcx - vuW / 2 - 40, vy + vuH + gap / 2 - 17, 22, 34);
    }
    else
    {
    placeKnob (*mix, 0, 0, out, outColW);
    {
        // the Kintsugi knob: bigger, under Mix, beside the fader
        const int cx = out.x + outColW / 2, cy = row1Y + rowH + knobSize / 2 + 6;
        drift->slider.setBounds (cx - 52, cy - 52, 104, 104);
        drift->readout.setBounds (cx - colW / 2, cy + 52 + 22, colW, 15);
    }
    {
        const int cx = out.x + 2 * outColW - 38;
        const int top = row1Y - 6, bottom = row1Y + 2 * rowH + 22;
        output->slider.setBounds (cx - 28, top, 56, bottom - top);
        output->readout.setBounds (cx - colW / 2, bottom + 17, colW, 15);
    }
    }

    // Section lamps sit in the bracket, just right of the title
    for (auto& s : sections)
    {
        if (s.lamp == nullptr) continue;
        const auto font = KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f);
        const float tw = juce::GlyphArrangement::getStringWidth (font, s.title.toUpperCase()) + 14.0f;
        const float block = tw + 54.0f;   // title, lamp, switch
        const float right = (float) s.bounds.getCentreX() + block * 0.5f;
        const int lx = juce::roundToInt (right - 39.0f);
        s.lamp->setBounds (lx - 24, s.bounds.getY() - 24, 48, 48);
        if (s.toggle != nullptr)
            s.toggle->setBounds (juce::roundToInt (right - 12.0f) - 11, s.bounds.getY() - 17, 22, 34);
    }

    // drum windows just under the Channel and Speed names
    {
        const auto cb = channel->slider.getBounds();
        channelDrum.setBounds (cb.getCentreX() - 15, cb.getBottom() + 19, 30, 16);
        const auto xb = iron->slider.getBounds();
        xfmrDrum.setBounds (xb.getCentreX() - 26, xb.getBottom() + 19, 52, 16);
        const auto sb = speed->slider.getBounds();
        speedDrum.setBounds (sb.getCentreX() - 19, sb.getBottom() + 19, 30, 16);
    }

    if (! mock1)
    {
        // the meters sit centred over the Output section: they show what comes out
        const int vuW = 120, vuH = 76, gap = 8;
        const int cx = sections.back().bounds.getCentreX();
        const int vuY = topH - vuH - 8;   // low in the header, just above the groove and the Output section
        vuL.setBounds (cx - gap / 2 - vuW, vuY, vuW, vuH);
        vuR.setBounds (cx + gap / 2, vuY, vuW, vuH);
    }

}

//==============================================================================
namespace
{
    // ======================= Kintsugi, in metal =======================
    // Repaired by someone who loves old equipment: the broken-off corners were cut back to a clean curve
    // and rebuilt in brass, fitted flush and riveted; dents were left alone; worn-out knobs were replaced
    // with good brass ones from the drawer. Nothing hidden, everything done with care.
    namespace Repair
    {
        using juce::Colour;
        const Colour brass     { 0xffc39b4e };
        const Colour brassLite { 0xfff0d998 };
        const Colour brassDark { 0xff6f5422 };
        const Colour brassDeep { 0xff3e2f14 };

        // A small countersunk rivet, filed nearly flush and polished
        void rivet (juce::Graphics& g, juce::Point<float> c, float r = 2.0f)
        {
            using namespace juce;
            g.setColour (brassDeep.withAlpha (0.55f));
            g.fillEllipse (Rectangle<float> (r * 2 + 1.0f, r * 2 + 1.0f).withCentre (c.translated (0.25f, 0.35f)));
            g.setGradientFill (ColourGradient (Colour (0xfffbe8b4), c.x - r * 0.6f, c.y - r * 0.6f, brassDark, c.x + r, c.y + r, true));
            g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
            g.setColour (Colours::white.withAlpha (0.7f));
            g.fillEllipse (Rectangle<float> (r * 0.6f, r * 0.45f).withCentre (c.translated (-r * 0.3f, -r * 0.35f)));
        }

        // An engraved brass name plaque, riveted on: the repairer's finest work
        void plaque (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, int seed)
        {
            using namespace juce;
            g.setColour (Colours::black.withAlpha (0.18f));
            g.fillRoundedRectangle (r.translated (1.2f, 1.9f), 2.0f);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (r.translated (0.5f, 0.8f), 2.0f);
            g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.35f), r.getX(), r.getY(),
                                               brassDark.interpolatedWith (brass, 0.3f), r.getRight(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 2.0f);
            {
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (r.toNearestInt());
                Random rng (seed);
                for (int i = 0; i < (int) (r.getWidth() * r.getHeight() * 0.35f); ++i)
                {
                    const Point<float> o (r.getX() + rng.nextFloat() * r.getWidth(), r.getY() + rng.nextFloat() * r.getHeight());
                    const float l = 4.0f + rng.nextFloat() * 14.0f;
                    g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.05f + 0.07f * rng.nextFloat()));
                    g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.4f);
                }
            }
            // bevelled edge
            g.setColour (Colour (0xfffff3cf).withAlpha (0.55f));
            g.drawRoundedRectangle (r.reduced (0.6f).translated (0.4f, 0.5f), 1.6f, 0.7f);
            g.setColour (brassDeep.withAlpha (0.8f));
            g.drawRoundedRectangle (r, 2.0f, 0.7f);
            // a fine engraved border, then the engraved name
            g.setColour (brassDeep.withAlpha (0.7f));
            g.drawRoundedRectangle (r.reduced (2.6f), 1.0f, 0.45f);
            // one line per row of text, each centred
            const auto lines = StringArray::fromLines (text);
            const float lineH = (r.getHeight() - 5.0f) / (float) jmax (1, lines.size());
            for (int i = 0; i < lines.size(); ++i)
            {
                const auto tr = Rectangle<float> (r.getX() + 8.0f, r.getY() + 2.5f + lineH * (float) i, r.getWidth() - 16.0f, lineH);
                g.setFont (KintsugiFonts::serif (lineH * (i == 0 ? 0.80f : 0.68f)).withExtraKerningFactor (lines.size() == 1 ? 0.16f : (i == 0 ? 0.22f : 0.34f)));
                g.setColour (brassLite.withAlpha (0.85f));
                g.drawText (lines[i], tr.translated (0.4f, 0.5f), Justification::centred);
                g.setColour (brassDeep.withAlpha (0.95f));
                g.drawText (lines[i], tr, Justification::centred);
            }
            // two tiny rivets
            for (auto pt : { Point<float> (r.getX() + 5.0f, r.getCentreY()), Point<float> (r.getRight() - 5.0f, r.getCentreY()) })
                rivet (g, pt, 1.6f);
        }


        void screw (juce::Graphics& g, juce::Point<float> pt, float slotAngle)
        {
            using namespace juce;
            const float r = 6.0f;
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillEllipse (Rectangle<float> (r * 2 + 1.5f, r * 2 + 1.5f).withCentre (pt.translated (0.6f, 1.0f)));
            g.setGradientFill (ColourGradient (Colour (0xffd8d9d4), pt.x - r, pt.y - r, Colour (0xff6c6e6a), pt.x + r, pt.y + r, false));
            g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (pt));
            g.setColour (Colour (0xff2a2a28));
            g.drawLine ({ pt.getPointOnCircumference (r * 0.8f, slotAngle), pt.getPointOnCircumference (r * 0.8f, slotAngle + MathConstants<float>::pi) }, 1.6f);
        }

        // A corner rebuilt in brass: the broken plate was cut back to a true arc (centre, radius,
        // between two angles), and a brass piece fitted flush against it, with an engraved border line
        // following the joint and evenly spaced rivets.
        void cornerInlay (juce::Graphics& g, juce::Point<float> centre, float radius, float a0, float a1, int rivets, int seed)
        {
            using namespace juce;
            const auto box = [centre] (float r) { return Rectangle<float> (r * 2, r * 2).withCentre (centre); };
            Path piece;
            piece.addPieSegment (box (radius), a0, a1, 0.0f);
            Path joint;
            joint.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, a0, a1, true);

            // brass, brushed in one direction, warmer where the light falls
            const auto b = piece.getBounds();
            g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.45f), b.getX(), b.getY(),
                                               brassDark.interpolatedWith (brass, 0.4f), b.getRight(), b.getBottom(), false));
            g.fillPath (piece);
            {
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (piece);
                Random rng (seed);
                for (int i = 0; i < (int) (b.getWidth() * b.getHeight() * 0.25f); ++i)
                {
                    const Point<float> o (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * b.getHeight());
                    const float l = 5.0f + rng.nextFloat() * 18.0f;
                    g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.04f + 0.07f * rng.nextFloat()));
                    g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.4f);
                }
                // a gentle, even patina, darker toward the frame where hands never polished it
                g.setGradientFill (ColourGradient (Colours::transparentBlack, centre.x, centre.y,
                                                   brassDeep.withAlpha (0.0f), centre.x + radius, centre.y, true));
                g.setGradientFill (ColourGradient (brassDeep.withAlpha (0.22f), centre.x, centre.y,
                                                   brassDeep.withAlpha (0.0f), centre.x + radius * 0.8f, centre.y, true));
                g.fillPath (piece);

                // engraved border line, parallel to the joint: a fine groove, lit on its lower edge
                const float re = radius - 5.0f;
                Path eng;
                eng.addCentredArc (centre.x, centre.y, re, re, 0.0f, a0, a1, true);
                g.setColour (brassLite.withAlpha (0.8f));
                g.strokePath (eng, PathStrokeType (0.6f), AffineTransform::translation (0.35f, 0.45f));
                g.setColour (brassDeep.withAlpha (0.85f));
                g.strokePath (eng, PathStrokeType (0.65f));

                // rivets, evenly spaced along the joint
                const float rr = radius - 11.0f;
                for (int i = 0; i < rivets; ++i)
                {
                    const float t = ((float) i + 0.5f) / (float) rivets;
                    rivet (g, centre.getPointOnCircumference (rr, a0 + (a1 - a0) * t), 1.9f);
                }
            }
            // the joint: a hairline where brass meets paint, the plate's cut edge just catching the light
            g.setColour (Colour (0xff15130c).withAlpha (0.8f));
            g.strokePath (joint, PathStrokeType (0.75f));
            Path lip;
            lip.addCentredArc (centre.x, centre.y, radius + 0.9f, radius + 0.9f, 0.0f, a0, a1, true);
            g.setColour (Colours::white.withAlpha (0.22f));
            g.strokePath (lip, PathStrokeType (0.5f));
        }

        // A dent, left as it is. Real dents are never neat ovals: the outline is irregular and lopsided,
        // drawn out toward the side the knock came from, and the deepest point sits off-centre.
        // The metal is bent, not just shaded: a soft hollow (the far wall catches the light, the near
        // wall falls into shade), a ridge where the plate bends back, faint creases, and paint knocked
        // off at the point of impact.
        juce::Path dentShape (juce::Point<float> c, float rx, float ry, float rot, float towards, float pull, int seed, float scale,
                              juce::Point<float> anchor)
        {
            using namespace juce;
            Random rng (seed);
            const float p1 = rng.nextFloat() * 6.28f, p2 = rng.nextFloat() * 6.28f, p3 = rng.nextFloat() * 6.28f;
            const float a1 = 0.10f + 0.12f * rng.nextFloat(), a2 = 0.06f + 0.08f * rng.nextFloat(), a3 = 0.03f + 0.04f * rng.nextFloat();
            Path p;
            constexpr int n = 96;
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / n * MathConstants<float>::twoPi;
                float m = 1.0f + a1 * std::sin (2.0f * t + p1) + a2 * std::sin (3.0f * t + p2) + a3 * std::sin (5.0f * t + p3);
                const float d = std::cos (t - towards);
                m += pull * std::pow (jmax (0.0f, d), 3.0f) - 0.12f * pull * std::pow (jmax (0.0f, -d), 2.0f);   // teardrop
                const Point<float> local (std::cos (t) * rx * m, std::sin (t) * ry * m);
                const auto pt = local.rotatedAboutOrigin (rot) + c;
                const auto scaled = anchor + (pt - anchor) * scale;   // inner layers shrink toward the deepest point
                i == 0 ? p.startNewSubPath (scaled) : p.lineTo (scaled);
            }
            p.closeSubPath();
            return p;
        }

        void dent (juce::Graphics& g, juce::Point<float> c, float rx, float ry, float rot, float towards, float pull, float depth, int seed)
        {
            using namespace juce;
            Random rng (seed + 50);
            // the deepest point: off-centre, toward the side the blow came from
            const auto deep = c + Point<float> (std::cos (towards) * rx, std::sin (towards) * ry).rotatedAboutOrigin (rot) * 0.35f;
            const auto outline = dentShape (c, rx, ry, rot, towards, pull, seed, 1.0f, deep);
            const auto b = outline.getBounds();

            for (int k = 0; k < 12; ++k)
            {
                const float f = 1.0f - (float) k / 13.0f;
                const auto layer = dentShape (c, rx, ry, rot, towards, pull, seed, f, deep);
                const auto lb = layer.getBounds();
                g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.06f * depth), lb.getX(), lb.getY(),
                                                   Colour (0xffd8e0d0).withAlpha (0.028f * depth), lb.getRight(), lb.getBottom(), false));
                g.fillPath (layer);
            }
            // the rim where the plate bends: dark on the near (upper-left) side, a soft light on the far side
            g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.10f * depth), b.getX(), b.getY(),
                                               Colours::white.withAlpha (0.09f * depth), b.getRight(), b.getBottom(), false));
            g.strokePath (outline, PathStrokeType (1.4f));
            // a couple of faint creases running out from the deepest point
            for (int i = 0; i < 2; ++i)
            {
                const float a = towards + MathConstants<float>::pi + (rng.nextFloat() - 0.5f) * 1.6f;
                const float len = jmax (rx, ry) * (0.5f + 0.4f * rng.nextFloat());
                Path cr;
                cr.startNewSubPath (deep);
                const auto end = deep + Point<float> (std::cos (a), std::sin (a)).rotatedAboutOrigin (rot) * len;
                cr.quadraticTo ((deep + end) * 0.5f + Point<float> (rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f) * 3.0f, end);
                g.setColour (Colours::black.withAlpha (0.10f * depth));
                g.strokePath (cr, PathStrokeType (0.7f));
                g.setColour (Colours::white.withAlpha (0.06f * depth));
                g.strokePath (cr, PathStrokeType (0.45f), AffineTransform::translation (0.5f, 0.6f));
            }
            // paint crazed and knocked off where it struck
            for (int i = 0; i < 5; ++i)
            {
                const float a = rng.nextFloat() * MathConstants<float>::twoPi;
                g.setColour (Colour (0xff10140f).withAlpha (0.32f));
                g.drawLine ({ deep, deep.getPointOnCircumference (1.0f + rng.nextFloat() * 2.4f * depth, a) }, 0.35f);
            }
            for (int i = 0; i < 3; ++i)
            {
                const auto q = deep.translated ((rng.nextFloat() - 0.5f) * 3.0f, (rng.nextFloat() - 0.5f) * 3.0f);
                Path flake;
                const float r = 0.5f + rng.nextFloat() * 1.1f * depth;
                for (int k = 0; k < 5; ++k)
                {
                    const auto pt = q.getPointOnCircumference (r * (0.6f + rng.nextFloat() * 0.6f), (float) k / 5.0f * MathConstants<float>::twoPi);
                    k == 0 ? flake.startNewSubPath (pt) : flake.lineTo (pt);
                }
                flake.closeSubPath();
                g.setColour (Colour (0xffb3b5ae));
                g.fillPath (flake);
            }
        }

        // Where the larger meters used to sit: the paint under their bezels never faded,
        // so a faint, slightly deeper rectangle remains, with two old mounting holes filled and painted over
        void ghostFootprint (juce::Graphics& g, juce::Rectangle<float> r)
        {
            using namespace juce;
            g.setColour (Colour (0xff0e2418).withAlpha (0.055f));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (Colours::black.withAlpha (0.07f));
            g.drawRoundedRectangle (r, 6.0f, 0.7f);
            g.setColour (Colours::white.withAlpha (0.04f));
            g.drawRoundedRectangle (r.translated (0.6f, 0.7f), 6.0f, 0.6f);
            for (auto pt : { Point<float> (r.getX() + 4.5f, r.getCentreY()), Point<float> (r.getRight() - 4.5f, r.getCentreY()) })
            {
                g.setColour (Colours::black.withAlpha (0.08f));
                g.drawEllipse (Rectangle<float> (4.2f, 4.2f).withCentre (pt), 0.6f);
                g.setColour (Colours::white.withAlpha (0.04f));
                g.drawEllipse (Rectangle<float> (4.2f, 4.2f).withCentre (pt.translated (0.5f, 0.6f)), 0.5f);
            }
        }

        // The repairer's mark, struck with individual letter punches: each letter sits a little
        // differently, as hand-punched letters always do
        void punchedText (juce::Graphics& g, const juce::String& text, juce::Point<float> centre, float size, float rot, int seed)
        {
            using namespace juce;
            GlyphArrangement ga;
            const auto font = KintsugiFonts::serif (size).withExtraKerningFactor (0.18f);
            ga.addLineOfText (font, text, 0.0f, 0.0f);
            const auto bb = ga.getBoundingBox (0, -1, true);
            Random rng (seed);
            for (int i = 0; i < ga.getNumGlyphs(); ++i)
            {
                auto& gl = ga.getGlyph (i);
                if (gl.isWhitespace()) continue;
                const auto gc = Point<float> (gl.getLeft() + gl.getRight(), gl.getBaselineY() * 2.0f - size * 0.7f) * 0.5f;
                const auto xf = AffineTransform::rotation ((rng.nextFloat() - 0.5f) * 0.12f, gc.x, gc.y)
                                    .translated (-bb.getCentreX(), -bb.getCentreY() + (rng.nextFloat() - 0.5f) * 0.6f)
                                    .rotated (rot).translated (centre);
                const float depth = 0.75f + 0.25f * rng.nextFloat();   // some punches struck harder
                g.setColour (brassLite.withAlpha (0.8f * depth));
                gl.draw (g, xf.translated (0.35f, 0.45f));
                g.setColour (brassDeep.withAlpha (0.9f * depth));
                gl.draw (g, xf);
            }
        }

        // The repairer's touchmark: a small struck circle with a star
        void touchmark (juce::Graphics& g, juce::Point<float> c, float r)
        {
            using namespace juce;
            Path star;
            star.addStar (c, 8, r * 0.28f, r * 0.72f, 0.0f);
            Path ring;
            ring.addEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
            for (auto [col, off] : { std::pair { brassLite.withAlpha (0.8f), 0.4f }, std::pair { brassDeep.withAlpha (0.9f), 0.0f } })
            {
                g.setColour (col);
                g.strokePath (ring, PathStrokeType (0.6f), AffineTransform::translation (off, off * 1.2f));
                g.fillPath (star, AffineTransform::translation (off, off * 1.2f));
            }
        }

        // A slim brass strip let into a worn stretch of the edge, flush, with countersunk screws
        void edgeStrip (juce::Graphics& g, juce::Rectangle<float> r, int screws, int seed)
        {
            using namespace juce;
            Path strip;
            strip.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight() + 6.0f, 2.2f, 2.2f, true, true, false, false);
            g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.4f), r.getX(), r.getY(),
                                               brassDark.interpolatedWith (brass, 0.35f), r.getX(), r.getBottom(), false));
            g.fillPath (strip);
            {
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (strip);
                Random rng (seed);
                for (int i = 0; i < (int) (r.getWidth() * r.getHeight() * 0.3f); ++i)
                {
                    const Point<float> o (r.getX() + rng.nextFloat() * r.getWidth(), r.getY() + rng.nextFloat() * r.getHeight());
                    const float l = 5.0f + rng.nextFloat() * 20.0f;
                    g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.05f + 0.07f * rng.nextFloat()));
                    g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.4f);
                }
                // engraved border, open at the plate edge
                Path eng;
                eng.startNewSubPath (r.getX() + 4.5f, r.getBottom() + 2.0f);
                eng.lineTo (r.getX() + 4.5f, r.getY() + 4.5f);
                eng.lineTo (r.getRight() - 4.5f, r.getY() + 4.5f);
                eng.lineTo (r.getRight() - 4.5f, r.getBottom() + 2.0f);
                g.setColour (brassLite.withAlpha (0.8f));
                g.strokePath (eng, PathStrokeType (0.55f), AffineTransform::translation (0.4f, 0.45f));
                g.setColour (brassDeep.withAlpha (0.85f));
                g.strokePath (eng, PathStrokeType (0.6f));
                // countersunk screws in the corners, slots lined up as a careful repairer does
                juce::ignoreUnused (screws);
                for (auto sc : { Point<float> (r.getX() + 11.0f, r.getY() + 11.0f), Point<float> (r.getRight() - 11.0f, r.getY() + 11.0f),
                                 Point<float> (r.getX() + 11.0f, r.getBottom() - 9.0f), Point<float> (r.getRight() - 11.0f, r.getBottom() - 9.0f) })
                {
                    g.setColour (brassDeep.withAlpha (0.6f));
                    g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (sc.translated (0.2f, 0.3f)));
                    g.setGradientFill (ColourGradient (Colour (0xfffbe8b4), sc.x - 1.6f, sc.y - 1.6f, brassDark, sc.x + 2.2f, sc.y + 2.2f, false));
                    g.fillEllipse (Rectangle<float> (4.6f, 4.6f).withCentre (sc));
                    g.setColour (brassDeep);
                    g.drawLine ({ sc.translated (-1.8f, 0.0f), sc.translated (1.8f, 0.0f) }, 0.8f);
                }
            }
            g.setColour (Colour (0xff15130c).withAlpha (0.8f));
            g.drawLine (r.getX(), r.getY() + 2.2f, r.getX(), r.getBottom() + 4, 0.75f);
            g.drawLine (r.getRight(), r.getY() + 2.2f, r.getRight(), r.getBottom() + 4, 0.75f);
            g.drawLine (r.getX() + 2.2f, r.getY(), r.getRight() - 2.2f, r.getY(), 0.75f);
            g.setColour (Colours::white.withAlpha (0.22f));
            g.drawLine (r.getX() + 2.2f, r.getY() - 0.8f, r.getRight() - 2.2f, r.getY() - 0.8f, 0.5f);
        }

        // Years of hands: paint rubbed through in arcs where fingers reach for the busiest knobs
        void fingerWear (juce::Graphics& g, juce::Point<float> c, float r, float from, float to, float amount)
        {
            using namespace juce;
            for (int k = 0; k < 4; ++k)
            {
                Path arc;
                const float rr = r + 2.0f + (float) k * 1.6f;
                arc.addCentredArc (c.x, c.y, rr, rr, 0.0f, from + 0.15f * (float) k, to - 0.1f * (float) k, true);
                g.setColour (Colour (0xffc2c6bc).withAlpha (0.05f * amount));
                g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }

    }
}

// The painted, brushed aluminium plate, for any size: base paint, sheen, chips, fine scratches, corner screws
juce::Image buildPlateBase (int W, int H, float scale, juce::Random& rng, bool groove, bool screws = true)
{
    using namespace juce;
    using Layout::topH;
    const int pw = (int) (W * scale), ph = (int) (H * scale);
    // ---- 1. Base aluminium with green paint, brushed and noisy ----
    Image base (Image::RGB, pw, ph, false);
    {
        Image::BitmapData bd (base, Image::BitmapData::writeOnly);
        std::vector<float> rowTone ((size_t) ph);
        float drift = 0;
        for (auto& v : rowTone) { drift = drift * 0.9f + (rng.nextFloat() - 0.5f) * 2.4f; v = drift; }
        std::vector<float> brushRow ((size_t) ph);   // each brushed line has its own brightness
        for (auto& v : brushRow) v = rng.nextFloat();

        for (int y = 0; y < ph; ++y)
        {
            float streak = 0;
            for (int x = 0; x < pw; ++x)
            {
                if (rng.nextFloat() < 0.01f) streak = (rng.nextFloat() - 0.5f) * 7.0f;
                streak *= 0.995f;
                const float ex = jmin ((float) x, (float) (pw - x)) / (float) pw;
                const float ey = jmin ((float) y, (float) (ph - y)) / (float) ph;
                const float edge = jlimit (0.0f, 1.0f, jmin (ex * 9.0f, ey * 5.0f));
                // brushed aluminium under thin paint: long horizontal brush lines that come and go,
                // a broad soft sheen where the metal reflects the room, and a cooler metallic glint in the lines
                const float fx = (float) x / (float) pw, fy = (float) y / (float) ph;
                const float brushLine = (brushRow[(size_t) y] - 0.5f) * (0.6f + 0.8f * fbm (fx * 3.0f, fy * 40.0f, 7));
                const float sheen = std::exp (-std::pow ((fx - 0.34f + 0.12f * fy) / 0.30f, 2.0f));
                const float glint = jmax (0.0f, brushLine) * sheen;
                const float n = (rng.nextFloat() - 0.5f) * 7.0f + rowTone[(size_t) y] * 0.8f + streak * 0.7f
                                + brushLine * 9.0f + sheen * 9.0f - (1.0f - edge) * 18.0f;
                auto col = Palette::plate;
                bd.setPixelColour (x, y, Colour::fromRGB ((uint8) jlimit (0, 255, (int) (col.getRed() + n + glint * 6.0f)),
                                                          (uint8) jlimit (0, 255, (int) (col.getGreen() + n * 1.05f + glint * 7.0f)),
                                                          (uint8) jlimit (0, 255, (int) (col.getBlue() + n * 0.95f + glint * 8.0f))));
            }
        }
    }

    Image plate (Image::ARGB, pw, ph, true);
    {
    Graphics g (plate);
    g.drawImageAt (base, 0, 0);
    {
        Graphics::ScopedSaveState scaled (g);
        g.addTransform (AffineTransform::scale (scale));

        for (int i = 0; i < 9; ++i)
        {
            const float cx = rng.nextFloat() * W, cy = rng.nextFloat() * H, r = 40.0f + rng.nextFloat() * 120.0f;
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.05f), cx, cy, Colours::white.withAlpha (0.0f), cx + r, cy, true));
            g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
        }
        for (int i = 0; i < 18; ++i)
        {
            float cx = rng.nextFloat() * W, cy = rng.nextFloat() * H;
            if (rng.nextBool()) cx = rng.nextBool() ? rng.nextFloat() * 26.0f : W - rng.nextFloat() * 26.0f;
            else                cy = rng.nextBool() ? rng.nextFloat() * 18.0f : H - rng.nextFloat() * 18.0f;
            Path chip;
            const int pts = 7;
            const float rr = 1.2f + rng.nextFloat() * 3.2f;
            for (int k = 0; k < pts; ++k)
            {
                const float a = (float) k / pts * MathConstants<float>::twoPi;
                const auto pt = Point<float> (cx, cy).getPointOnCircumference (rr * (0.5f + rng.nextFloat()), a);
                k == 0 ? chip.startNewSubPath (pt) : chip.lineTo (pt);
            }
            chip.closeSubPath();
            g.setColour (Palette::metal.withAlpha (0.75f));
            g.fillPath (chip);
            g.setColour (Colours::black.withAlpha (0.25f));
            g.strokePath (chip, PathStrokeType (0.5f));
        }
        for (int i = 0; i < 70; ++i)
        {
            const Point<float> a (rng.nextFloat() * W, rng.nextFloat() * H);
            const float len = 6.0f + rng.nextFloat() * 40.0f, ang = rng.nextFloat() * MathConstants<float>::twoPi;
            g.setColour ((rng.nextFloat() < 0.75f ? Colours::white : Colours::black).withAlpha (0.05f + rng.nextFloat() * 0.12f));
            g.drawLine ({ a, a.getPointOnCircumference (len, ang) }, 0.5f);
        }

        // Pressed groove between top and lower section
        if (groove) {
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRect (18.0f, (float) topH, (float) W - 36.0f, 1.6f);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.fillRect (18.0f, (float) topH + 1.6f, (float) W - 36.0f, 1.0f);
        }

        // Corner screws
        if (screws)
        for (auto pt : { Point<float> (15, 15), Point<float> ((float) W - 15, 15), Point<float> (15, (float) H - 15), Point<float> ((float) W - 15, (float) H - 15) })
        {
            const float r = 6.0f;
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillEllipse (Rectangle<float> (r * 2 + 1.5f, r * 2 + 1.5f).withCentre (pt.translated (0.6f, 1.0f)));
            g.setGradientFill (ColourGradient (Colour (0xffd8d9d4), pt.x - r, pt.y - r, Colour (0xff6c6e6a), pt.x + r, pt.y + r, false));
            g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (pt));
            const float a = rng.nextFloat() * MathConstants<float>::pi;
            g.setColour (Colour (0xff2a2a28));
            g.drawLine ({ pt.getPointOnCircumference (r * 0.8f, a), pt.getPointOnCircumference (r * 0.8f, a + MathConstants<float>::pi) }, 1.6f);
        }
    }
    }
    return plate;
}

// A printed section bracket:  |---- TITLE ----|  (room left for a lamp beside the title when asked)
void drawSectionBracket (juce::Graphics& pg, juce::Rectangle<int> b, const juce::String& t, bool withLamp)
{
    using namespace juce;
    const float y = (float) b.getY();
    pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.22f));
    const auto title = t.toUpperCase();
    const float tw = GlyphArrangement::getStringWidth (pg.getCurrentFont(), title) + 14.0f;
    const float blockW = tw + (withLamp ? 54.0f : 0.0f);
    const float mid = (float) b.getCentreX();
    pg.drawText (title, Rectangle<float> (mid - blockW * 0.5f, y - 8.0f, tw, 16.0f), Justification::centred);
    const float side = mid - blockW * 0.5f - (float) b.getX() - 6;
    if (side > 6.0f)
    {
        pg.fillRect ((float) b.getX() + 6, y - 0.75f, side, 1.5f);
        pg.fillRect (mid + blockW * 0.5f, y - 0.75f, side, 1.5f);
        pg.fillRect ((float) b.getX() + 6, y - 0.75f, 1.5f, 8.0f);
        pg.fillRect ((float) b.getRight() - 7.5f, y - 0.75f, 1.5f, 8.0f);
    }
}

void ArtifactsEditor::renderPlate()
{
    using namespace juce;
    using namespace Layout;
    const float scale = 2.0f;
    const int pw = (int) (W * scale), ph = (int) (H * scale);
    Random rng (2027);

    plate = buildPlateBase (W, H, scale, rng, true);
    Graphics g (plate);

    // ---- 2. Printed layer (labels, brackets, logo), then worn ----
    Image print (Image::ARGB, pw, ph, true);
    {
        Graphics pg (print);
        pg.addTransform (AffineTransform::scale (scale));
        pg.setColour (Palette::cream);

        // 金継ぎ, printed in the same cream ink as the rest, centred under the name
        if (mockVariant <= 1)
        {
            auto glyphs = Drawable::parseSVGPath (KintsugiGlyphs::path);
            const auto gb = glyphs.getBounds();
            const float targetH = 18.0f;
            const float sc = targetH / gb.getHeight();
            // centred under the KINTSUGI name (the name's letter-spacing leaves a trailing gap, so trim it)
            const float nameW = GlyphArrangement::getStringWidth (KintsugiFonts::serif (47.0f).withExtraKerningFactor (0.14f), "KINTSUGI");
            const float cxN = 62.0f + (nameW - 47.0f * 0.14f * 0.5f) * 0.5f;
            glyphs.applyTransform (AffineTransform::translation (-gb.getCentreX(), -gb.getCentreY()).scaled (sc).translated (cxN, 93.0f));
            pg.fillPath (glyphs);
        }

        // the maker's name, lower centre, below the knobs
       #ifdef ARTIFACTS_BUILD_ID
        {   // the build, very small in the lower left corner of the plate
            Graphics::ScopedSaveState ss (pg);
            pg.setColour (Palette::cream.withAlpha (0.45f));
            pg.setFont (KintsugiFonts::serif (7.0f).withExtraKerningFactor (0.12f));
            pg.drawText (String ("BUILD ") + String (ARTIFACTS_BUILD_ID).toUpperCase(), 76, H - 22, 120, 10, Justification::centredLeft);
        }
       #endif
        pg.setFont (KintsugiFonts::serif (8.5f).withExtraKerningFactor (0.42f));
        const int nameCx = mockVariant == 2 ? 262 : W / 2;
        { const auto keep = KintsugiFonts::boost; KintsugiFonts::boost = 1.0f;   // the maker's name keeps its own size
          pg.setFont (KintsugiFonts::serif (8.5f).withExtraKerningFactor (0.42f));
          pg.drawText ("RELUCTANT", nameCx - 110, H - 56, 220, 12, Justification::centred);
          KintsugiFonts::boost = keep; }
        pg.setFont (KintsugiFonts::serif (17.0f).withExtraKerningFactor (0.12f));
        pg.drawText ("ASTRONAUT", nameCx - 130, H - 46, 260, 22, Justification::centred);

        pg.setFont (KintsugiFonts::serif (47.0f).withExtraKerningFactor (0.14f));
        pg.drawText (String::fromUTF8 (mockVariant == 2 ? "CONSOLE 1073" : mockVariant == 3 ? "DUALITY" : mockVariant == 4 ? "ANEMOIA" : mockVariant == 5 ? "EQUANIMITY" : mockVariant == 6 ? "SAMADHI" : mockVariant == 7 ? "METT\xc4\x80" : "KINTSUGI"), 62, 28, 600, 54, Justification::centredLeft);
   // centred on the header, level with the logo

        // Section brackets:  |---- TITLE (lamp) ----|
        for (auto& s : sections)
        {
            drawSectionBracket (pg, s.bounds, s.title, s.lamp != nullptr);
        }

        std::vector<std::pair<Rectangle<int>, Slider*>> rects;
        std::vector<String> names;
        std::vector<StringArray> labels;
        std::vector<int> steps;
        for (auto& k : knobs)
        {
            if (! k->printed) continue;
            rects.push_back ({ k->slider.getBounds(), &k->slider });
            names.push_back (k->name);
            labels.push_back (k->stepLabels);
            steps.push_back (k->steps);
        }
        drawPrint (pg, rects, names, labels, steps);

        // Printed words at the ends of some scales (COLD / HOT, DARK / OPEN, DRY / WET)
        for (auto& k : knobs)
        {
            if (k->marks.empty()) continue;
            const auto r = k->slider.getBounds();
            const auto c = r.toFloat().getCentre();
            const float R = (float) r.getWidth() * 0.5f * 0.80f;
            const auto rp = k->slider.getRotaryParameters();
            pg.setFont (KintsugiFonts::serif (8.5f, false).withExtraKerningFactor (0.04f));
            for (auto& [value, text] : k->marks)
            {
                const float prop = (float) k->slider.valueToProportionOfLength (value);
                const float a = rp.startAngleRadians + prop * (rp.endAngleRadians - rp.startAngleRadians);
                pg.drawFittedText (text, Rectangle<float> (46.0f, 13.0f).withCentre (c.getPointOnCircumference (R + 21.0f, a)).toNearestInt(),
                                   Justification::centred, 1, 0.75f);
            }
        }

        // the unit beside the speed window
        {
            const auto wb = speedDrum.getBounds();
            pg.setFont (KintsugiFonts::serif (8.5f).withExtraKerningFactor (0.12f));
            pg.drawText ("IPS", Rectangle<int> (wb.getRight() + 3, wb.getY(), 26, wb.getHeight()), Justification::centredLeft);
        }

        if (mockVariant == 3)
        {
            const auto nb = noiseSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            if (wordsPage <= 1) pg.drawText (throwPage ? "FREEZE" : "SYNC", (wordsPage == DualityParams::echoFx ? Rectangle<int> (nb.getCentreX() - 80, noiseLamp.getY() - 6, 160, 18)   // (Echo: over its lamp)
                                                                     : Rectangle<int> (noiseLamp.getBounds().getCentreX() - 60, nb.getBottom() + 4, 160, 18)), Justification::centred, false);
        }
        if (mockVariant == 5)
        {
            // EQ IN under its lever and lamp, and SOLO under its lever
            const auto sb = consoleSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            pg.drawText ("EQ IN", Rectangle<int> (consoleLamp.getBounds().getCentreX() - 60, sb.getBottom() + 4, 160, 18), Justification::centred, false);
            const auto ab = tapeSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            pg.drawText ("AUTO GAIN", Rectangle<int> (tapeLamp.getBounds().getCentreX() - 70, ab.getBottom() + 4, 160, 18), Justification::centred, false);
            const auto nb = noiseSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            pg.drawText ("NOISE", Rectangle<int> (noiseLamp.getBounds().getCentreX() - 60, nb.getBottom() + 4, 160, 18), Justification::centred, false);
            const auto vb = valveSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            pg.drawText ("SOLO", Rectangle<int> (valveLamp.getBounds().getCentreX() - 60, vb.getBottom() + 4, 160, 18), Justification::centred, false);
        }
        if (mockVariant == 4)
        {
            const auto sb = valveSwitch.getBounds();
            pg.setFont (KintsugiFonts::serif (13.0f).withExtraKerningFactor (0.2f));
            pg.drawText ("SYNC", Rectangle<int> (valveLamp.getBounds().getCentreX() - 30, sb.getBottom() + 4, 100, 18), Justification::centred);
        }

        // Fader scale
        {
            auto& s = output->slider;
            const auto b = s.getBounds();
            const float cx = (float) b.getCentreX();
            const float top = (float) b.getY() + faderThumb, len = (float) b.getHeight() - 2.0f * faderThumb;
            for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f })
            {
                const float yy = top + (1.0f - (float) s.valueToProportionOfLength (db)) * len;
                const bool zero = db == 0.0f;
                pg.fillRect (cx - (zero ? 26.0f : 23.0f), yy - 0.75f, zero ? 12.0f : 9.0f, 1.5f);
                pg.fillRect (cx + 14.0f, yy - 0.75f, zero ? 12.0f : 9.0f, 1.5f);
                pg.setFont (KintsugiFonts::serif (9.5f, zero));
                pg.drawText (db > 0 ? "+" + String ((int) db) : String ((int) db),
                             Rectangle<float> (cx - 62.0f, yy - 6.0f, 32.0f, 12.0f), Justification::centredRight);
            }
            for (float p = 0.0f; p <= 1.0001f; p += 1.0f / 24.0f)
                pg.fillRect (cx + 14.0f, top + p * len - 0.4f, 5.0f, 0.8f);
            pg.setFont (KintsugiFonts::serif (11.5f).withExtraKerningFactor (0.08f));
            pg.drawText ("OUTPUT", Rectangle<int> (b.getCentreX() - 50, b.getBottom() + 1, 100, 16), Justification::centred);
        }
    }
    wearPrint (print, 78, 1.0f);
    g.drawImageAt (print, 0, 0);

    // ---- 3. A life lived, and a careful repair ----
    {
        Graphics::ScopedSaveState scaled (g);
        g.addTransform (AffineTransform::scale (scale));
        const float w = (float) W, h = (float) H;
        const float pi = MathConstants<float>::pi;
        Random rng (8128);

        // history the repairer chose to leave: finger wear around the busiest knobs and the fader,
        // a cup ring, rubbed edges, scratches
        for (auto* k : { cDrive, vDrive, tSat, mix, iron })
        {
            const auto b = k->slider.getBounds().toFloat();
            Repair::fingerWear (g, b.getCentre(), b.getWidth() * 0.4f, 1.6f, 3.6f, k == tSat || k == cDrive ? 1.4f : 1.0f);
        }
        {
            const auto fb = output->slider.getBounds().toFloat();
            for (float side : { -1.0f, 1.0f })
            {
                g.setColour (Colour (0xffc2c6bc).withAlpha (0.07f));
                g.fillRoundedRectangle (Rectangle<float> (5.0f, fb.getHeight() * 0.45f).withCentre ({ fb.getCentreX() + side * 9.0f, fb.getCentreY() - 6.0f }), 2.5f);
            }
        }
        for (int i = 0; i < 260; ++i)   // edges rubbed by rack rails and hands
        {
            const bool horiz = rng.nextBool();
            const float t = rng.nextFloat();
            const Point<float> p = horiz ? Point<float> (t * w, rng.nextBool() ? rng.nextFloat() * 5.0f : h - rng.nextFloat() * 5.0f)
                                         : Point<float> (rng.nextBool() ? rng.nextFloat() * 5.0f : w - rng.nextFloat() * 5.0f, t * h);
            g.setColour (Colour (0xffb7bbb1).withAlpha (0.10f + 0.18f * rng.nextFloat()));
            g.fillEllipse (Rectangle<float> (1.0f + rng.nextFloat() * 3.0f, 0.8f + rng.nextFloat() * 1.6f).withCentre (p));
        }
        for (int i = 0; i < 26; ++i)   // longer scratches through the paint
        {
            const Point<float> a (rng.nextFloat() * w, rng.nextFloat() * h);
            const float len = 10.0f + rng.nextFloat() * 50.0f, ang = rng.nextFloat() * pi;
            Path sc;
            sc.startNewSubPath (a);
            sc.quadraticTo (a.getPointOnCircumference (len * 0.5f, ang + 0.05f), a.getPointOnCircumference (len, ang));
            g.setColour (Colour (0xffb9bcb4).withAlpha (0.12f + 0.2f * rng.nextFloat()));
            g.strokePath (sc, PathStrokeType (0.35f + 0.3f * rng.nextFloat()));
        }

        // dents, near the edges where a unit gets knocked; the one on the right edge is a real knock
        Repair::dent (g, { w * 0.5f - 191.0f, 14.0f }, 15.0f, 7.5f, 0.2f, -1.9f, 0.45f, 1.0f, 11);         // knocked from above
        Repair::dent (g, { w - 13.0f, 292.0f }, 10.0f, 27.0f, 0.08f, 0.15f, 0.55f, 1.6f, 12);  // a real knock on the edge
        Repair::dent (g, { 300.0f, h - 11.0f }, 14.0f, 7.0f, -0.25f, 1.2f, 0.7f, 0.9f, 13);     // a glancing blow

        // the footprints of the larger meters that were here before


        // the two corners that broke off, rebuilt in brass
        if (mockVariant >= 2)
        {
            Repair::screw (g, { 15.0f, 15.0f }, 0.4f);  Repair::screw (g, { w - 15.0f, 15.0f }, 0.7f);
            Repair::screw (g, { 15.0f, h - 15.0f }, 2.1f); Repair::screw (g, { w - 15.0f, h - 15.0f }, 1.3f);
        }
        else
        {
        Repair::cornerInlay (g, { -6.0f, h + 6.0f }, 86.0f, 0.0f, pi * 0.5f, 6, 93);
        Repair::screw (g, { 15.0f, h - 15.0f }, 2.1f);
        Repair::cornerInlay (g, { w + 6.0f, -6.0f }, 62.0f, pi, pi * 1.5f, 4, 94);
        Repair::screw (g, { w - 15.0f, 15.0f }, 0.7f);
        }

        // a worn stretch of the bottom edge, cut out square and let in with a slim brass strip
        // the brass strip let into the bottom edge: set to true to bring it back
        constexpr bool showEdgeStrip = false;
        if (showEdgeStrip)
            Repair::edgeStrip (g, { w * 0.5f + 90.0f, h - 46.0f, 196.0f, 46.0f }, 4, 95);

        // the Kintsugi knob's name, on an engraved brass plaque
        if (mockVariant < 2)
        {
            const auto kb = drift->slider.getBounds().toFloat();
            Repair::plaque (g, Rectangle<float> (124.0f, 18.0f).withCentre ({ kb.getCentreX(), kb.getBottom() + 12.0f }), "INSTABILITY", 97);
        }

        if (false)
        {
            const auto vb = vuL.getBounds().getUnion (vuR.getBounds()).toFloat().expanded (9.0f, 9.0f);
            Repair::plaque (g, vb, "", 31);
            g.setColour (Repair::brassDeep.withAlpha (0.8f));
            g.drawRect (vb.getX() + 9.0f, vuL.getBounds().getBottom() + 0.5f, vb.getWidth() - 18.0f, 7.0f, 0.8f);
            Repair::plaque (g, Rectangle<float> (vb.getX() + 7.0f, (float) vuL.getBounds().getBottom() + 1.0f, vb.getWidth() - 14.0f, 6.0f), "", 32);
            g.setColour (Colour (0xffe9e1c3).withAlpha (0.85f));
            g.setFont (KintsugiFonts::serif (9.5f).withExtraKerningFactor (0.16f));
            const auto sb = meterSwitch.getBounds();
            g.drawText ("IN",  sb.getX() - 10, sb.getY() - 15, sb.getWidth() + 20, 12, Justification::centred);
            g.drawText ("OUT", sb.getX() - 10, sb.getBottom() + 3, sb.getWidth() + 20, 12, Justification::centred);
        }

        if (mockVariant == 7)   // the spectrum window's brass frame: brushed, bevelled, four screws
        {
            const Colour brassLite (0xfff0d998), brass (0xffc39b4e), brassDark (0xff6f5422), brassDeep (0xff3e2f14);
            const auto inner = spectrumWindow.getBounds().toFloat();
            const auto b = inner.expanded (13.0f, 13.0f);
            g.setColour (Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (b.translated (1.6f, 2.6f), 5.0f);
            Path frame; frame.setUsingNonZeroWinding (false);
            frame.addRoundedRectangle (b, 5.0f); frame.addRoundedRectangle (inner.expanded (1.0f), 3.0f);
            g.setGradientFill (ColourGradient (brassLite.interpolatedWith (brass, 0.3f), b.getX(), b.getY(), brassDark.interpolatedWith (brass, 0.25f), b.getRight(), b.getBottom(), false));
            g.fillPath (frame);
            {
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (frame);
                Random rng (7071);
                for (int i = 0; i < (int) ((b.getWidth() + b.getHeight()) * 26.0f * 0.5f); ++i)
                {
                    const Point<float> o (b.getX() + rng.nextFloat() * b.getWidth(), b.getY() + rng.nextFloat() * b.getHeight());
                    const float l = 6.0f + rng.nextFloat() * 22.0f;
                    g.setColour ((rng.nextBool() ? brassLite : brassDeep).withAlpha (0.05f + 0.08f * rng.nextFloat()));
                    g.drawLine ({ o.translated (-l * 0.5f, 0), o.translated (l * 0.5f, 0) }, 0.45f);
                }
                // a little wear: darker where hands have been, at the lower corners
                for (auto c : { b.getBottomLeft(), b.getBottomRight() })
                {
                    g.setGradientFill (ColourGradient (brassDeep.withAlpha (0.22f), c.x, c.y, brassDeep.withAlpha (0.0f), c.x + (c.x < b.getCentreX() ? 60.0f : -60.0f), c.y - 30.0f, true));
                    g.fillRect (b);
                }
            }
            g.setColour (Colour (0xfffff3cf).withAlpha (0.55f));                  // the outer bevel's light edge
            g.drawRoundedRectangle (b.reduced (0.8f).translated (0.4f, 0.5f), 4.6f, 0.9f);
            g.setColour (brassDeep.withAlpha (0.9f));
            g.drawRoundedRectangle (b, 5.0f, 0.9f);
            g.setColour (brassDeep.withAlpha (0.8f));                              // the inner step down to the glass
            g.drawRoundedRectangle (inner.expanded (2.5f), 3.5f, 1.6f);
            g.setColour (Colour (0xfffff3cf).withAlpha (0.4f));
            g.drawRoundedRectangle (inner.expanded (4.2f).translated (0.3f, 0.6f), 4.0f, 0.7f);
            for (auto pt : { Point<float> (b.getX() + 7.0f, b.getY() + 7.0f), Point<float> (b.getRight() - 7.0f, b.getY() + 7.0f),
                             Point<float> (b.getX() + 7.0f, b.getBottom() - 7.0f), Point<float> (b.getRight() - 7.0f, b.getBottom() - 7.0f) })
            {
                g.setColour (brassDeep.withAlpha (0.55f));
                g.fillEllipse (Rectangle<float> (6.4f, 6.4f).withCentre (pt.translated (0.3f, 0.5f)));
                g.setGradientFill (ColourGradient (Colour (0xfffbe8b4), pt.x - 1.8f, pt.y - 1.8f, brassDark, pt.x + 2.8f, pt.y + 2.8f, true));
                g.fillEllipse (Rectangle<float> (5.6f, 5.6f).withCentre (pt));
                g.setColour (brassDeep.withAlpha (0.85f));
                const float a = 0.6f + 0.9f * (float) ((int) (pt.x + pt.y) % 3);
                g.drawLine ({ pt.translated (-2.2f * std::cos (a), -2.2f * std::sin (a)), pt.translated (2.2f * std::cos (a), 2.2f * std::sin (a)) }, 0.9f);
            }
        }
        if (mockVariant == 7)   // Learn and Delta, engraved under their levers
        {
            g.setColour (Colour (0xffe9e1c3).withAlpha (0.85f));
            g.setFont (KintsugiFonts::serif (9.5f).withExtraKerningFactor (0.16f));
            g.drawText ("LEARN", tapeLamp.getBounds().getCentreX() + 13 - 60, tapeSwitch.getBottom() + 3, 120, 12, Justification::centred);
            g.drawText ("DELTA", noiseLamp.getBounds().getCentreX() + 13 - 60, noiseSwitch.getBottom() + 3, 120, 12, Justification::centred);
        }
        if (mockVariant == 2)   // the Console's Auto Gain engraving, under its lamp and lever
        {
            g.setColour (Colour (0xffe9e1c3).withAlpha (0.85f));
            g.setFont (KintsugiFonts::serif (9.5f).withExtraKerningFactor (0.16f));
            const int acx = (tapeLamp.getBounds().getCentreX() + tapeSwitch.getBounds().getCentreX()) / 2;
            g.drawText ("AUTO GAIN", acx - 60, tapeSwitch.getBottom() + 5, 120, 12, Justification::centred);
            // the High's fixed frequency, engraved where the others have their switch
            const auto hb = bias->slider.getBounds();
            g.setFont (KintsugiFonts::serif (11.0f).withExtraKerningFactor (0.16f));
            g.drawText ("12 KHZ", hb.getCentreX() - 50, wow->slider.getBounds().getCentreY() - 7, 100, 14, Justification::centred);
        }
        if (mockVariant == 6)   // the Auto Gain switch's engraving, under the hero
        {
            g.setColour (Colour (0xffe9e1c3).withAlpha (0.85f));
            g.setFont (KintsugiFonts::serif (9.5f).withExtraKerningFactor (0.16f));
            const int acx = drift->slider.getBounds().getCentreX(), aby = tapeSwitch.getBottom() + 3;
            g.drawText ("AUTO GAIN", acx - 60, aby, 120, 12, Justification::centred);
        }
        if (mockVariant == 2 || mockVariant == 6)
        {
            // the meters sit in a frame of the same dark leatherette as the case: fine, pale-flecked grain
            const auto vb = vuL.getBounds().getUnion (vuR.getBounds()).toFloat().expanded (7.0f, 7.0f);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (vb.translated (1.2f, 2.0f), 3.5f);
            g.setGradientFill (ColourGradient (Colour (0xff35403c), vb.getX(), vb.getY(), Colour (0xff1f2724), vb.getRight(), vb.getBottom(), false));
            g.fillRoundedRectangle (vb, 3.5f);
            {
                Graphics::ScopedSaveState ss (g);
                Path cp; cp.addRoundedRectangle (vb, 3.5f);
                g.reduceClipRegion (cp);
                Random rng (88);
                for (int i = 0; i < (int) (vb.getWidth() * vb.getHeight() * 0.55f); ++i)
                {
                    const Point<float> o (vb.getX() + rng.nextFloat() * vb.getWidth(), vb.getY() + rng.nextFloat() * vb.getHeight());
                    const float d = 0.6f + 1.0f * rng.nextFloat();
                    g.setColour ((rng.nextInt (3) == 0 ? Colour (0xff0c110f) : Colour (0xffa9b8ae)).withAlpha (0.07f + 0.15f * rng.nextFloat()));
                    g.fillEllipse (Rectangle<float> (d * (1.0f + rng.nextFloat()), d).withCentre (o));
                }
            }
            g.setColour (Colours::white.withAlpha (0.14f));
            g.drawRoundedRectangle (vb.reduced (0.6f).translated (0.3f, 0.4f), 3.2f, 0.7f);
            g.setColour (Colours::black.withAlpha (0.8f));
            g.drawRoundedRectangle (vb, 3.5f, 0.9f);
            g.setColour (Colour (0xffe9e1c3).withAlpha (0.85f));
            g.setFont (KintsugiFonts::serif (9.5f).withExtraKerningFactor (0.16f));
            const auto sb = meterSwitch.getBounds();
            const bool sam = mockVariant == 6;   // (Samadhi: the fast stage's reduction, the slow stage's, the output)
            g.drawText (sam ? "FAST" : "IN",  sb.getX() - 14, sb.getY() - 15, sb.getWidth() + 28, 12, Justification::centred);
            if (sam) g.drawText ("SLOW", sb.getX() - 40, sb.getCentreY() - 6, 36, 12, Justification::centredRight);
            g.drawText ("OUT", sb.getX() - 10, sb.getBottom() + 3, sb.getWidth() + 20, 12, Justification::centred);
        }

        if (mockVariant == 3)
            Repair::plaque (g, wordsWindow.getBounds().toFloat().expanded (9.0f), "", 41);
        // the repairer's mark, punched into the large brass corner
        // the repairer's mark: One Bright Pearl
        if (mockVariant < 2)
        {
        // the mark follows the curve of the brass, struck along the diagonal
        Repair::punchedText (g, "RESTORED BY", { 36.4f, h - 42.4f }, 4.3f, 0.785f, 21);
        Repair::punchedText (g, "OBP", { 30.1f, h - 36.1f }, 7.6f, 0.785f, 23);
        Repair::punchedText (g, String::fromUTF8 ("XI \xc2\xb7 MMXXVI"), { 24.4f, h - 30.4f }, 4.3f, 0.785f, 22);
        Repair::touchmark (g, { 46.0f, h - 13.0f }, 3.4f);
        }
    }
}
