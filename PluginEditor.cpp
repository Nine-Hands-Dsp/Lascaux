#include "PluginEditor.h"
#include "BinaryData.h"
#include <random>

using namespace juce;
using namespace VmUi;
using VmMenu::fnt;

//==============================================================================
//  Couleurs (Graphite, accent violet ; l'écran prend la teinte de la couleur d'époque)
//==============================================================================
namespace
{
    const Colour cAccent (0xffa78bfa), cText (0xffcdd3de), cTextHi (0xffe8ecf2), cDim (0xff828b99),
                 cSegBg (0xff121418), cSegBorder (0xff3a3f48);
    const Colour cInk70s (0xffffb257), cInk80s (0xff5fe6c4), cInkNow (0xffc4b3ff);

    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }

    // texture graphite brossée (horizontalement), raccordable en x et en y
    Image makeBrushed()
    {
        const int W = 1024, H = 256;
        Image img (Image::RGB, W, H, false);
        std::mt19937 rng (11);
        std::normal_distribution<float> nd (0.0f, 1.0f);
        std::vector<float> row ((size_t) W), tmp ((size_t) W);
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int y = 0; y < H; ++y)
        {
            for (auto& v : row) v = nd (rng);
            for (int pass = 0; pass < 3; ++pass)
            {
                const int k = 18;
                float acc = 0.0f;
                for (int i = -k; i <= k; ++i) acc += row[(size_t) ((i + W) % W)];
                for (int x = 0; x < W; ++x)
                {
                    tmp[(size_t) x] = acc / (2 * k + 1);
                    acc += row[(size_t) ((x + k + 1) % W)] - row[(size_t) ((x - k + W) % W)];
                }
                row.swap (tmp);
            }
            const float rowTone = nd (rng) * 0.9f;
            for (int x = 0; x < W; ++x)
            {
                const float v = 44.0f + row[(size_t) x] * 14.0f + rowTone + nd (rng) * 1.3f;
                const uint8 a = (uint8) jlimit (0, 255, (int) v), b = (uint8) jlimit (0, 255, (int) (v + 3.0f)), c = (uint8) jlimit (0, 255, (int) (v + 9.0f));
                bd.setPixelColour (x, y, Colour (a, b, c));
            }
        }
        return img;
    }

    // éclairage d'ambiance de la façade : source sur la diagonale haut gauche (45°)
    void paintLight (Graphics& g, Rectangle<float> r)
    {
        const float d = r.getWidth() + r.getHeight();
        ColourGradient lit (Colours::white.withAlpha (0.055f), r.getX(), r.getY(),
                            Colours::black.withAlpha (0.16f), r.getX() + d * 0.5f, r.getY() + d * 0.5f, false);
        g.setGradientFill (lit);
        g.fillRect (r);
        const float c = d * 0.38f;
        ColourGradient sat (Colours::transparentWhite, r.getX() + c * 0.5f - d * 0.06f, r.getY() + c * 0.5f - d * 0.06f,
                            Colours::transparentWhite, r.getX() + c * 0.5f + d * 0.06f, r.getY() + c * 0.5f + d * 0.06f, false);
        sat.addColour (0.5, Colours::white.withAlpha (0.035f));
        g.setGradientFill (sat);
        g.fillRect (r);
    }

    String hzShort (float v) { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 1) + " kHz" : String ((int) std::round (v)) + " Hz"; }

    // positions des potards (repère 1600 x 500)
    struct KPos { float x, y, r; const char* label; };
    const KPos kDecay { 290, 250, 88, "DECAY" }, kMix { 1310, 250, 88, "MIX" };
    const KPos kSmall[10] = {
        { 112, 162, 27, "PREDELAY" }, { 112, 292, 27, "SIZE" },       { 112, 420, 27, "ATTACK" },
        { 440, 420, 27, "EARLY DIFF" }, { 530, 420, 27, "LATE DIFF" },
        { 1070, 420, 27, "LOW CUT" }, { 1160, 420, 27, "HIGH CUT" },
        { 1488, 162, 27, "MOD RATE" }, { 1488, 292, 27, "MOD DEPTH" }, { 1488, 420, 27, "WIDTH" } };
}

//==============================================================================
//  Potard
//==============================================================================
Knob::Knob (LascauxEditor& e, bool b) : big (b), ed (e)
{
    ed.pills.add (this, [this] { return pill(); }, [this] { return ed.font (1, pillFont()); });
}

Knob::~Knob() { ed.pills.remove (this); }

void Knob::attach (RangedAudioParameter* p)
{
    if (p == param && att != nullptr) return;
    att.reset();
    param = p;
    if (p == nullptr) return;
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v) { norm = param->convertTo0to1 (v); });
    att->sendInitialUpdate();
    shownAngle = prevAngle = angleOf (norm);
    repaint();
}

Point<float> Knob::centre() const { return getLocalBounds().toFloat().getCentre(); }
float Knob::ringRadius() const    { return jmin ((float) getWidth(), (float) getHeight()) * 0.5f / 1.34f * 0.98f; }
String Knob::valueText() const    { return param == nullptr ? String() : param->getText (norm, 0); }
void Knob::touchPill()            { lastActive = Time::getMillisecondCounterHiRes() * 0.001; }

float Knob::pillAlpha() const
{
   #ifdef NHRACK_SHOW_PILLS
    return 1.0f;
   #endif
    const double idle = Time::getMillisecondCounterHiRes() * 0.001 - lastActive;
    return (float) jlimit (0.0, 1.0, 1.0 - (idle - 2.5) / 0.35);
}

void Knob::tick()
{
    if (std::abs (norm - lastNorm) > 1.0e-6f) { if (lastNorm >= 0.0f) touchPill(); lastNorm = norm; }
    shownAngle = angleOf (norm);
    const float step = MathConstants<float>::twoPi / 40.0f;
    const float t = std::abs (shownAngle - prevAngle) / step;
    if (std::abs (shownAngle - prevAngle) > 1.0e-5f) blurDir = shownAngle > prevAngle ? -1.0f : 1.0f;
    prevAngle = shownAngle;
    const float lvl = jlimit (0.0f, 1.6f, (t - 0.15f) / 0.6f);
    const float nb = lvl > blur ? lvl : blur * 0.6f;
    if (std::abs (nb - blur) > 0.002f) { blur = nb < 0.01f ? 0.0f : nb; repaint(); }
    const int px = jmax (8, (int) std::ceil (2.0f * nhrack::faceRadius (ringRadius()) * Component::getApproximateScaleFactorForComponent (this)));
    if (px != facePx) { facePx = px; face = nhrack::makeAnodisedFace (px); repaint(); }
}

void Knob::paint (Graphics& g)
{
    nhrack::Look k;
    k.c = centre(); k.ring = ringRadius(); k.angle = shownAngle;
    k.a0 = angleOf (0.0f); k.a1 = angleOf (1.0f); k.from = bipolar ? 0.0f : k.a0;
    k.s = ed.sc(); k.glow = ed.glow(); k.alpha = 1.0f; k.blur = blur; k.blurDir = blurDir;
    k.colour = colour; k.face = &face;
    nhrack::paintKnob (g, k);
}

float Knob::pillFont() const
{
    const float s = ed.sc();
    return jlimit (9.5f, 11.0f, ringRadius() / s * 0.19f) * s;
}

nhrack::PillOverlay::Pill Knob::pill() const
{
    nhrack::PillOverlay::Pill p;
    if (param == nullptr) return p;
    const float s = ed.sc();
    p.text = valueText();
    const Font f = ed.font (1, pillFont());
    p.r = nhrack::pillRect (centre(), ringRadius(), angleOf (norm), p.text, f, s);
    { const float rr = ringRadius() * 0.92f; p.ringBox = Rectangle<float> (rr * 2, rr * 2).withCentre (centre()); }
    p.c = centre(); p.ring = ringRadius(); p.angle = angleOf (norm); p.gap = 3.5f * s;
    p.colour = colour;
    p.alpha = pillAlpha();
    p.visible = p.alpha > 0.001f;
    return p;
}

void Knob::mouseDown (const MouseEvent& e)
{
    touchPill();
    if (param == nullptr) return;
    if (e.mods.isPopupMenu()) { ed.showParamMidiMenu (param); return; }
    dragging = true; dragStart = norm;
    att->beginGesture();
    e.source.enableUnboundedMouseMovement (true);
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging || param == nullptr) return;
    const float k = e.mods.isShiftDown() ? 0.0008f : 0.004f;
    const float v = jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() * k / jmax (0.6f, ed.sc()));
    att->setValueAsPartOfGesture (param->convertFrom0to1 (v));
}

void Knob::mouseUp (const MouseEvent& e)
{
    touchPill();
    if (! dragging) return;
    dragging = false;
    att->endGesture();
    e.source.enableUnboundedMouseMovement (false);
}

void Knob::mouseDoubleClick (const MouseEvent& e)
{
    touchPill();
    if (param == nullptr || e.mods.isPopupMenu()) return;
    att->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    touchPill();
    if (param == nullptr) return;
    const float step = (e.mods.isShiftDown() ? 0.01f : 0.04f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * jmin (1.0f, std::abs (w.deltaY) * 4.0f);
    att->setValueAsCompleteGesture (param->convertFrom0to1 (jlimit (0.0f, 1.0f, norm + step)));
}

//==============================================================================
//  Fenêtre
//==============================================================================
LascauxEditor::LascauxEditor (LascauxProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      decayKnob (*this, true), mixKnob (*this, true), preKnob (*this, false), sizeKnob (*this, false), attackKnob (*this, false),
      earlyKnob (*this, false), lateKnob (*this, false), rateKnob (*this, false), depthKnob (*this, false), widthKnob (*this, false),
      loKnob (*this, false), hiKnob (*this, false)
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    menuLnf.f = fonts;
    logo = Drawable::createFromImageData (BinaryData::NineHandsLogoWhite_svg, BinaryData::NineHandsLogoWhite_svgSize);
    brushed = makeBrushed();
    fftBuf.assign (2 * 4096, 0.0f);
    specDb.assign (2048, -120.0f);

    setOpaque (true);
    auto& ap = proc.apvts;
    decayKnob.attach (ap.getParameter ("decay"));
    mixKnob.attach (ap.getParameter ("mix"));
    preKnob.attach (ap.getParameter ("predelay"));
    sizeKnob.attach (ap.getParameter ("size"));
    attackKnob.attach (ap.getParameter ("attack"));
    earlyKnob.attach (ap.getParameter ("earlydiff"));
    lateKnob.attach (ap.getParameter ("latediff"));
    rateKnob.attach (ap.getParameter ("modrate"));
    depthKnob.attach (ap.getParameter ("moddepth"));
    widthKnob.attach (ap.getParameter ("width"));
    loKnob.attach (ap.getParameter ("lowcut"));
    hiKnob.attach (ap.getParameter ("highcut"));
    for (auto* k : { &decayKnob, &mixKnob, &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &rateKnob, &depthKnob, &widthKnob, &loKnob, &hiKnob })
        addAndMakeVisible (k);
    addAndMakeVisible (pills);

    for (auto* prm : proc.getParameters()) lastParamValues.push_back (prm->getValue());
    updateGraphRange();

    setResizable (true, true);
    const int idx = proc.uiSizeIdx.load();
    static const float scales[3] = { 0.6f, 0.75f, 1.0f };
    applySize (idx < 0 ? kDefaultScale : scales[jlimit (0, 2, idx)]);
    startTimerHz (30);
}

LascauxEditor::~LascauxEditor() { stopTimer(); PopupMenu::dismissAllActiveMenus(); hostLock.detach(); }

Font LascauxEditor::font (int w, float h) const { return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h * 1.38f); }

Colour LascauxEditor::ink() const
{
    const int c = (int) proc.pColor->load();
    return c == 0 ? cInk70s : c == 1 ? cInk80s : cInkNow;
}

void LascauxEditor::applySize (float scale)
{
    const float H = kRackH;
    const int minW = (int) std::round (kRefW * kDefaultScale), minH = (int) std::round (H * kDefaultScale);
    const int maxW = (int) std::round (kRefW * kMaxScale), maxH = (int) std::round (H * kMaxScale);
    setResizeLimits (minW, minH, maxW, maxH);
    getConstrainer()->setFixedAspectRatio ((double) kRefW / H);
    hostLock.setMinimumSize (minW, minH);
    hostLock.setMaximumSize (maxW, maxH);
    scale = jlimit (kDefaultScale, kMaxScale, scale);
    setSize ((int) std::round (kRefW * scale), (int) std::round (H * scale));
}

void LascauxEditor::setScaleIndex (int idx)
{
    static const float scales[3] = { 0.6f, 0.75f, 1.0f };
    applySize (scales[jlimit (0, 2, idx)]);
}

void LascauxEditor::resized()
{
    scaleNow = sc();
    auto knobAt = [this] (Component& k, const KPos& p) { const float e = p.r * 1.34f; k.setBounds (R (p.x - e, p.y - e, e * 2, e * 2).toNearestInt()); };
    knobAt (decayKnob, kDecay);
    knobAt (mixKnob, kMix);
    VmUi::Knob* sm[10] = { &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &loKnob, &hiKnob, &rateKnob, &depthKnob, &widthKnob };
    for (int i = 0; i < 10; ++i) knobAt (*sm[i], kSmall[i]);
    pills.setBounds (getLocalBounds());
    pills.toFront (false);
}

//------------------------------------------------------------------ graduations
void LascauxEditor::paintScale (Graphics& g, Point<float> c, float r, int ticks, const StringArray& labels, int labelEvery)
{
    const float s = sc();
    const bool big = r > 50.0f;
    for (int i = 0; i < ticks; ++i)
    {
        const float a = MathConstants<float>::pi * (-0.75f + 1.5f * (float) i / (float) (ticks - 1));
        const float r1 = r + (big ? 10.0f : 7.0f), r2 = r + (big ? 20.0f : 12.0f);
        const bool major = i % labelEvery == 0 || i == ticks - 1;
        g.setColour (major ? cText : cDim);
        g.drawLine (Line<float> (c + Point<float> (std::sin (a), -std::cos (a)) * r1 * s, c + Point<float> (std::sin (a), -std::cos (a)) * r2 * s),
                    (major && big ? 2.0f : 1.2f) * s);
        if (big && i % labelEvery == 0 && i / labelEvery < labels.size())
        {
            g.setColour (cDim);
            g.setFont (font (0, 13 * s));
            const auto t = c + Point<float> (std::sin (a), -std::cos (a)) * (r + 38.0f) * s;
            g.drawText (labels[i / labelEvery], Rectangle<float> (48 * s, 16 * s).withCentre (t), Justification::centred, false);
        }
    }
}

void LascauxEditor::paintSeg (Graphics& g, float cx, float y, const StringArray& opts, int sel, const String& label, float w)
{
    const float s = sc();
    const int n = opts.size();
    if (label.isNotEmpty())
    {
        g.setColour (cText);
        g.setFont (font (2, 12 * s).withExtraKerningFactor (0.08f));
        g.drawText (label, R (cx - 100, y - 24, 200, 16), Justification::centred, false);
    }
    const auto all = R (cx - w * n * 0.5f, y, w * n, 30);
    g.setColour (Colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (all.translated (0, 1.0f), 6 * s);
    g.setColour (cSegBg);
    g.fillRoundedRectangle (all, 6 * s);
    g.setColour (cSegBorder);
    g.drawRoundedRectangle (all.reduced (0.5f), 6 * s, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const auto r = segRect (cx, y, n, w, i);
        if (i == sel)
        {
            g.setColour (cAccent.withAlpha (0.35f * glow()));
            g.fillRoundedRectangle (r.reduced (1 * s), 5 * s);
            g.setColour (cAccent);
            g.fillRoundedRectangle (r.reduced (3 * s), 4 * s);
        }
        else if (i > 0 && i - 1 != sel)
        {
            g.setColour (cSegBorder.withAlpha (0.7f));
            g.fillRect (Rectangle<float> (r.getX() - 0.5f * s, r.getY() + 8 * s, 1.0f * s, r.getHeight() - 16 * s));
        }
        g.setColour (i == sel ? Colour (0xff120c22) : cDim);
        g.setFont (font (2, 11.5f * s));
        g.drawText (opts[i], r, Justification::centred, false);
    }
}

//------------------------------------------------------------------ écran : courbe de déclin selon la fréquence
float LascauxEditor::xOfHz (float hz) const
{
    const auto g = graphRect();
    return g.getX() + g.getWidth() * (float) (std::log (jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f));
}
float LascauxEditor::hzOfX (float x) const
{
    const auto g = graphRect();
    return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - g.getX()) / g.getWidth()));
}
float LascauxEditor::yOfSec (float sec) const
{
    const auto g = graphRect();
    const float t = (float) (std::log (jmax (1.0e-3f, sec) / graphBot) / std::log (graphTop / graphBot));
    return g.getBottom() - g.getHeight() * jlimit (-0.05f, 1.05f, t);
}
float LascauxEditor::secOfY (float y) const
{
    const auto g = graphRect();
    return graphBot * std::pow (graphTop / graphBot, (g.getBottom() - y) / g.getHeight());
}

void LascauxEditor::updateGraphRange()
{
    // l'échelle suit DECAY par octaves entières (pas de « respiration » permanente de l'axe)
    const float d = proc.pDecay->load();
    const float top = std::pow (2.0f, std::ceil (std::log2 (d * 3.0f)));
    graphTop = jlimit (1.0f, 400.0f, top);
    graphBot = graphTop / 64.0f;
}

Point<float> LascauxEditor::handlePos (int h) const
{
    const auto c = proc.currentControls();
    const int mode = (int) proc.pMode->load();
    const double mean = vm::meanLineSeconds (mode, c.size);
    const auto g = graphRect();
    switch (h)
    {
        case 0: return { xOfHz (proc.pLoCut->load()), g.getBottom() - 10 * sc() };
        case 1: { const float f = jmax (30.0f, proc.pBassX->load() * 0.35f); return { xOfHz (f), yOfSec ((float) vm::rt60At (f, mode, c, mean)) }; }
        case 2: { const float f = jmin (18000.0f, proc.pHiFreq->load() * 1.8f); return { xOfHz (f), yOfSec ((float) vm::rt60At (f, mode, c, mean)) }; }
        case 3: return { xOfHz (proc.pHiCut->load()), g.getBottom() - 10 * sc() };
        default: return {};
    }
}

int LascauxEditor::hitHandle (Point<float> p) const
{
    int best = -1; float bd = 14.0f * sc();
    for (int h = 0; h < 4; ++h) { const float d = handlePos (h).getDistanceFrom (p); if (d < bd) { bd = d; best = h; } }
    return best;
}

void LascauxEditor::paintScreen (Graphics& g)
{
    const float s = sc();
    const auto v = screenRect();
    const Colour in = ink();
    // boîtier et vitre
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (v.expanded (10 * s).translated (5 * s, 7 * s), 12 * s);
    g.setColour (Colour (0xff141619));
    g.fillRoundedRectangle (v.expanded (10 * s), 10 * s);
    g.setColour (Colour (0xff4a505a));
    g.drawRoundedRectangle (v.expanded (10 * s).reduced (0.5f), 10 * s, 1.2f);
    {
        ColourGradient bg (Colour (0xff0b0d10), v.getX(), v.getY(), Colour (0xff07080a), v.getRight(), v.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (v, 6 * s);
        ColourGradient tint (in.withAlpha (0.07f), v.getCentreX(), v.getCentreY(), in.withAlpha (0.0f), v.getX(), v.getY(), true);
        g.setGradientFill (tint);
        g.fillRoundedRectangle (v, 6 * s);
    }
    g.saveState();
    g.reduceClipRegion (v.toNearestInt());

    // en-tête : mode, famille, couleur
    const int mode = (int) proc.pMode->load(), color = (int) proc.pColor->load();
    const auto& S = vm::spec (mode);
    g.setColour (in);
    g.setFont (font (2, 15 * s).withExtraKerningFactor (0.06f));
    g.drawText (String (S.name).toUpperCase(), R (618, 124, 250, 20), Justification::centredLeft, false);
    g.setColour (in.withAlpha (0.6f));
    g.setFont (font (1, 10 * s).withExtraKerningFactor (0.08f));
    g.drawText (String (S.family) + "  \xc2\xb7  " + vm::colorName (color), R (780, 124, 202, 20), Justification::centredRight, false);

    const auto gr = graphRect();
    // grille : décades de fréquence, octaves de temps
    g.setFont (font (0, 9 * s));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOfHz (f);
        g.setColour (in.withAlpha (f == 100.0f || f == 1000.0f || f == 10000.0f ? 0.12f : 0.06f));
        g.fillRect (Rectangle<float> (x, gr.getY(), 1.0f, gr.getHeight()));
        if (f == 100.0f || f == 1000.0f || f == 10000.0f)
        {
            g.setColour (in.withAlpha (0.45f));
            g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), Rectangle<float> (40 * s, 12 * s).withCentre ({ x, gr.getBottom() + 9 * s }), Justification::centred, false);
        }
    }
    for (float t = graphBot * 2.0f; t < graphTop * 0.99f; t *= 4.0f)
    {
        const float y = yOfSec (t);
        g.setColour (in.withAlpha (0.07f));
        g.fillRect (Rectangle<float> (gr.getX(), y, gr.getWidth(), 1.0f));
        g.setColour (in.withAlpha (0.42f));
        const String lab = t < 1.0f ? String ((int) std::round (t * 1000.0f)) + " ms" : String (t, t < 10.0f ? 1 : 0) + " s";
        g.drawText (lab, Rectangle<float> (gr.getRight() - 52 * s, y - 12 * s, 50 * s, 11 * s), Justification::centredRight, false);
    }

    // analyseur de la réverbération (derrière la courbe)
    {
        Path sp;
        const int nb = (int) specDb.size();
        const double fsr = jmax (8000.0, proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0);
        bool started = false;
        for (int px = 0; px <= (int) gr.getWidth(); px += 2)
        {
            const float x = gr.getX() + (float) px;
            const float f = hzOfX (x);
            const int b = jlimit (1, nb - 1, (int) std::round (f / fsr * 2.0 * nb));
            const float db = specDb[(size_t) b];
            const float y = gr.getBottom() - gr.getHeight() * jlimit (0.0f, 1.0f, (db + 90.0f) / 84.0f);
            if (! started) { sp.startNewSubPath (x, gr.getBottom()); started = true; }
            sp.lineTo (x, y);
        }
        sp.lineTo (gr.getRight(), gr.getBottom());
        sp.closeSubPath();
        g.setColour (in.withAlpha (0.10f));
        g.fillPath (sp);
    }

    // zones coupées (LOW CUT / HIGH CUT)
    {
        const float xl = xOfHz (proc.pLoCut->load()), xh = xOfHz (proc.pHiCut->load());
        if (proc.pLoCut->load() > 10.05f)
        {
            ColourGradient cg (Colours::black.withAlpha (0.62f), gr.getX(), 0, Colours::black.withAlpha (0.30f), xl + 18 * s, 0, false);
            g.setGradientFill (cg);
            g.fillRect (Rectangle<float> (gr.getX(), gr.getY(), xl + 18 * s - gr.getX(), gr.getHeight()));
        }
        if (proc.pHiCut->load() < 19900.0f)
        {
            ColourGradient cg (Colours::black.withAlpha (0.30f), xh - 18 * s, 0, Colours::black.withAlpha (0.62f), gr.getRight(), 0, false);
            g.setGradientFill (cg);
            g.fillRect (Rectangle<float> (xh - 18 * s, gr.getY(), gr.getRight() - xh + 18 * s, gr.getHeight()));
        }
    }

    // courbe RT60(f) exacte (ligne moyenne de la boucle)
    {
        const auto c = proc.currentControls();
        const double mean = vm::meanLineSeconds (mode, c.size);
        Path curve, fill;
        for (int px = 0; px <= (int) gr.getWidth(); px += 2)
        {
            const float x = gr.getX() + (float) px;
            const float y = yOfSec ((float) vm::rt60At (hzOfX (x), mode, c, mean));
            if (px == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, gr.getBottom()); }
            else curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (gr.getRight(), gr.getBottom()); fill.closeSubPath();
        ColourGradient fg (in.withAlpha (0.30f), 0, gr.getY(), in.withAlpha (0.02f), 0, gr.getBottom(), false);
        g.setGradientFill (fg);
        g.fillPath (fill);
        g.setColour (in.withAlpha (0.25f * glow()));
        g.strokePath (curve, PathStrokeType (5.0f * s, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (in);
        g.strokePath (curve, PathStrokeType (1.8f * s, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // poignées : LOW CUT, BASS (fréquence + multiplicateur), HIGH (fréquence + plateau), HIGH CUT
    for (int h = 0; h < 4; ++h)
    {
        const auto p = handlePos (h);
        const bool hot = h == hoverHandle || h == dragHandle;
        const float r = (hot ? 6.5f : 5.0f) * s;
        if (h == 0 || h == 3)
        {
            g.setColour (in.withAlpha (hot ? 0.55f : 0.30f));
            g.fillRect (Rectangle<float> (p.x - 0.5f * s, gr.getY(), 1.0f * s, gr.getHeight()));
            Path tri; tri.addTriangle (p.x - r, p.y + r * 0.8f, p.x + r, p.y + r * 0.8f, p.x, p.y - r);
            g.setColour (in);
            g.fillPath (tri);
        }
        else
        {
            g.setColour (in.withAlpha (0.25f * glow()));
            g.fillEllipse (Rectangle<float> (r * 3.4f, r * 3.4f).withCentre (p));
            g.setColour (Colour (0xff0b0d10));
            g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (p));
            g.setColour (in);
            g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (p), 1.8f * s);
        }
    }

    // lecture : les quatre réglages de l'écran
    {
        const auto c = proc.currentControls();
        const String t[4] = { "LO CUT " + (proc.pLoCut->load() <= 10.05f ? String ("OFF") : hzShort (proc.pLoCut->load())),
                              "BASS " + String (c.bassMult, 2) + "x @ " + hzShort ((float) c.bassXover),
                              "HF " + String (c.highShelf, 1) + " dB @ " + hzShort ((float) c.highFreq),
                              "HI CUT " + (proc.pHiCut->load() >= 19900.0f ? String ("OFF") : hzShort (proc.pHiCut->load())) };
        // les quatre lectures réparties sur la largeur du graphique, espaces égaux
        const auto grr = graphRect();
        Font rf = font (1, 9.0f * s);
        float wsum = 0, w[4];
        for (int pass = 0; pass < 4; ++pass)
        {
            wsum = 0;
            for (int i = 0; i < 4; ++i) { w[i] = GlyphArrangement::getStringWidth (rf, t[i]) + 1.0f; wsum += w[i]; }
            if (wsum < grr.getWidth() - 24.0f * s) break;
            rf = rf.withHeight (rf.getHeight() * 0.94f);
        }
        g.setFont (rf);
        const float gap = (grr.getWidth() - wsum) / 3.0f;
        float x = grr.getX();
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (in.withAlpha (i == dragHandle || i == hoverHandle ? 1.0f : 0.62f));
            g.drawText (t[i], Rectangle<float> (x, 314 * s, w[i] + 4, 16 * s), Justification::centredLeft, false);
            x += w[i] + gap;
        }
    }

    // reflet de la vitre (lumière en haut à gauche)
    Path glass; glass.addQuadrilateral (v.getX(), v.getY(), v.getX() + v.getWidth() * 0.42f, v.getY(), v.getX() + v.getWidth() * 0.18f, v.getBottom(), v.getX(), v.getBottom());
    ColourGradient gl (Colours::white.withAlpha (0.05f), v.getX(), v.getY(), Colours::white.withAlpha (0.0f), v.getX() + v.getWidth() * 0.32f, v.getY() + v.getHeight() * 0.32f, false);
    g.setGradientFill (gl);
    g.fillPath (glass);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (v.translated (1.5f * s, 1.5f * s), 6 * s, 3.0f * s);
    g.restoreState();
}

void LascauxEditor::paintModePill (Graphics& g)
{
    const float s = sc();
    const auto p = modeRect();
    g.setColour (Colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (p.translated (0, 1.0f), 7 * s);
    g.setColour (cSegBg);
    g.fillRoundedRectangle (p, 7 * s);
    g.setColour (cSegBorder);
    g.drawRoundedRectangle (p.reduced (0.5f), 7 * s, 1.0f);
    const auto& S = vm::spec ((int) proc.pMode->load());
    g.setColour (cDim);
    g.setFont (font (2, 9.5f * s).withExtraKerningFactor (0.1f));
    g.drawText ("MODE", R (648, 356, 80, 36), Justification::centredLeft, false);
    g.setColour (cTextHi);
    g.setFont (font (2, 15 * s).withExtraKerningFactor (0.05f));
    g.drawText (String (S.name).toUpperCase(), p, Justification::centred, false);
    for (int side = 0; side < 2; ++side)
    {
        const auto r = side == 0 ? modePrev() : modeNext();
        const bool hl = hoverZone == (side == 0 ? 3 : 4);
        Path t;
        const float cx = r.getCentreX(), cy = r.getCentreY(), h = 5.5f * s;
        if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
        else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
        g.setColour (hl ? Colours::white : cText.withAlpha (0.6f));
        g.fillPath (t);
    }
}

void LascauxEditor::paintRack (Graphics& g)
{
    const float s = sc();
    const auto rack = R (0, 0, 1600, 500);
    g.setTiledImageFill (brushed, 0, 0, 1.0f);
    g.fillRect (rack);
    paintLight (g, rack);
    // oreilles de rack (sans vis)
    for (float ex : { 0.0f, 1554.0f })
    {
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRect (R (ex, 0, 46, 500));
        for (float yy : { 70.0f, 430.0f })
        {
            g.setColour (Colour (0xff0a0b0d));
            g.fillRoundedRectangle (R (ex + 14, yy - 18, 18, 36), 9 * s);
            g.setColour (Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (R (ex + 14, yy - 18, 18, 36).translated (0.5f * s, 1.0f * s), 9 * s, 1.0f);
        }
    }
    g.setColour (Colour (0xff141619)); g.fillRect (R (45, 0, 2, 500)); g.fillRect (R (1553, 0, 2, 500));
    g.setColour (Colour (0xff434852)); g.fillRect (R (47, 0, 1, 500)); g.fillRect (R (1555, 0, 1, 500));

    // en-tête : nom, sous-titre, logo
    g.setColour (cTextHi);
    g.setFont (font (2, 34 * s));
    g.drawText ("Lascaux", R (80, 22, 300, 44), Justification::centredLeft, false);
    g.setColour (cDim);
    g.setFont (font (1, 12 * s).withExtraKerningFactor (0.1f));
    g.drawText ("ALGORITHMIC STUDIO REVERB", R (80, 66, 400, 18), Justification::centredLeft, false);
    if (auto* lg = logo.get())
        lg->drawWithin (g, R (1270, 38, 250, 22), RectanglePlacement::xRight | RectanglePlacement::yMid, 0.92f);
    g.setColour (Colour (0xff1c1f24)); g.fillRect (R (80, 100, 1440, 1));
    g.setColour (Colour (0xff40454e)); g.fillRect (R (80, 101, 1440, 1));

    // barre de presets / ligne d'état (même pastille)
    {
        const auto p = pill();
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (p.translated (0, 1.0f), p.getHeight() * 0.5f);
        g.setColour (Colour (0xff0a0b0d));
        g.fillRoundedRectangle (p.expanded (1.0f), p.getHeight() * 0.5f + 1.0f);
        g.setColour (Colour (0xff0d0f12));
        g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        g.setColour (Colour (0xff3a3f48));
        g.drawRoundedRectangle (p.reduced (0.5f), p.getHeight() * 0.5f, 1.0f);
        const float a = 1.0f - statusAlpha;
        g.setFont (font (1, 22 * s));
        if (a > 0.01f)
        {
            g.setColour (cTextHi.withAlpha (a));
            const String name = proc.presetName + (proc.presetDirty.load() ? " *" : "");
            g.drawFittedText (name, p.reduced (34 * s, 0).toNearestInt(), Justification::centred, 1, 0.8f);
            for (int side = 0; side < 2; ++side)
            {
                const auto r = side == 0 ? pillPrev() : pillNext();
                const bool hl = hoverZone == (side == 0 ? 1 : 2);
                Path t;
                const float cx = r.getCentreX() + (side == 0 ? 3.0f : -3.0f) * s, cy = r.getCentreY(), h = 5.5f * s;
                if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
                else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
                g.setColour ((hl ? Colours::white : cText.withAlpha (0.6f)).withMultipliedAlpha (a));
                g.fillPath (t);
            }
        }
        if (statusAlpha > 0.01f)
        {
            g.setColour (cAccent.brighter (0.2f).withAlpha (statusAlpha));
            g.drawFittedText (status, p.reduced (p.getHeight() * 0.5f, 0).toNearestInt(), Justification::centred, 1, 0.6f);
        }
    }

    // graduations et noms des potards
    paintScale (g, { kDecay.x * s, kDecay.y * s }, kDecay.r, 13, { "0.1", "1", "10", "100" }, 4);
    paintScale (g, { kMix.x * s, kMix.y * s }, kMix.r, 13, { "0", "25", "50", "75", "100" }, 3);
    for (const auto& k : kSmall) paintScale (g, { k.x * s, k.y * s }, k.r, 11, {}, 5);
    g.setColour (cText);
    g.setFont (font (2, 15 * s).withExtraKerningFactor (0.06f));
    g.drawText (kDecay.label, R (kDecay.x - 100, 390, 200, 20), Justification::centred, false);
    g.drawText (kMix.label, R (kMix.x - 100, 390, 200, 20), Justification::centred, false);
    g.setFont (font (2, 11 * s).withExtraKerningFactor (0.06f));
    for (const auto& k : kSmall)
        g.drawText (k.label, R (k.x - 60, k.y + k.r + 17, 120, 14), Justification::centred, false);

    paintScreen (g);
    paintModePill (g);
    paintSeg (g, kColorCx, kColorY, { "1970s", "1980s", "NOW" }, (int) proc.pColor->load(), "COLOR", kColorW);
}

void LascauxEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    g.fillAll (Colour (0xff15171a));
    paintRack (g);
}

//------------------------------------------------------------------ souris
void LascauxEditor::mouseMove (const MouseEvent& e)
{
    const auto p = e.position;
    const int z = pillPrev().contains (p) ? 1 : pillNext().contains (p) ? 2 : modePrev().contains (p) ? 3 : modeNext().contains (p) ? 4 : 0;
    const int h = screenRect().contains (p) ? hitHandle (p) : -1;
    if (z != hoverZone) { hoverZone = z; repaint (pill().expanded (4).toNearestInt()); repaint (modeRect().expanded (4).toNearestInt()); }
    if (h != hoverHandle) { hoverHandle = h; repaint (screenRect().expanded (4).toNearestInt()); }
    setMouseCursor (h >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void LascauxEditor::setChoice (const char* id, int index)
{
    proc.setParam (id, (float) index);
    proc.presetDirty = true;
    repaint();
}

static const char* const kHandleX[4] = { "lowcut", "bassxover", "highfreq", "highcut" };
static const char* const kHandleY[4] = { nullptr, "bassmult", "highshelf", nullptr };

void LascauxEditor::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    const int h = screenRect().contains (p) ? hitHandle (p) : -1;
    if (e.mods.isPopupMenu())
    {
        if (h >= 0) { showParamMidiMenu (proc.apvts.getParameter (kHandleY[h] != nullptr && e.mods.isShiftDown() ? kHandleY[h] : kHandleX[h])); return; }
        if (modeRect().contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("mode")); return; }
        for (int i = 0; i < 3; ++i) if (segRect (kColorCx, kColorY, 3, kColorW, i).contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("color")); return; }
        showMainMenu();
        return;
    }
    if (h >= 0)
    {
        dragHandle = h;
        for (auto* id : { kHandleX[h], kHandleY[h] }) if (id != nullptr) proc.apvts.getParameter (id)->beginChangeGesture();
        mouseDrag (e);
        return;
    }
    if (pill().contains (p))
    {
        if (statusAlpha > 0.05f) { statusTime = -10.0; return; }
        if (pillPrev().contains (p)) prevNextPreset (-1);
        else if (pillNext().contains (p)) prevNextPreset (1);
        else
        {
            PopupMenu m; m.setLookAndFeel (&menuLnf);
            VmMenu::addHeader (m, fonts, VmMenu::icoPreset, cAccent, "Presets", proc.presetName);
            const auto& fp = LascauxProcessor::factoryPresets();
            for (int i = 0; i < (int) fp.size(); ++i)
                m.addItem (i + 1, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
            m.addSeparator();
            m.addItem (900, "Save preset...");
            m.addItem (901, "Load preset...");
            m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (pill().toNearestInt())).withMinimumWidth (pill().toNearestInt().getWidth()),
                             [this] (int r)
            {
                if (r >= 1 && r < 900) proc.loadFactoryPreset (r - 1);
                else if (r == 900) savePreset();
                else if (r == 901) loadPreset();
                repaint();
            });
        }
        return;
    }
    if (modeRect().contains (p))
    {
        if (modePrev().contains (p)) prevNextMode (-1);
        else if (modeNext().contains (p)) prevNextMode (1);
        else showModeMenu();
        return;
    }
    for (int i = 0; i < 3; ++i)
        if (segRect (kColorCx, kColorY, 3, kColorW, i).contains (p)) { setChoice ("color", i); return; }
}

void LascauxEditor::mouseDrag (const MouseEvent& e)
{
    if (dragHandle < 0) return;
    const auto p = e.position;
    auto setReal = [this] (const char* id, float v) { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (prm->getNormalisableRange().snapToLegalValue (v))); };
    const int h = dragHandle;
    const float f = hzOfX (p.x);
    if (h == 0) setReal ("lowcut", f);
    if (h == 3) setReal ("highcut", f);
    if (h == 1) setReal ("bassxover", f / 0.35f);
    if (h == 2) setReal ("highfreq", f / 1.8f);
    if (h == 1 || h == 2)
    {
        // vertical : le déclin visé sous la poignée -> multiplicateur grave / plateau aigu (recherche par dichotomie)
        const float target = secOfY (p.y);
        const auto c0 = proc.currentControls();
        const int mode = (int) proc.pMode->load();
        const double mean = vm::meanLineSeconds (mode, c0.size);
        const double fh = h == 1 ? jmax (30.0, c0.bassXover * 0.35) : jmin (18000.0, c0.highFreq * 1.8);
        double lo = h == 1 ? 0.25 : -24.0, hi = h == 1 ? 4.0 : 0.0;
        for (int it = 0; it < 40; ++it)
        {
            const double mid = h == 1 ? std::sqrt (lo * hi) : 0.5 * (lo + hi);
            auto c = c0; if (h == 1) c.bassMult = mid; else c.highShelf = mid;
            if (vm::rt60At (fh, mode, c, mean) < target) lo = mid; else hi = mid;
        }
        setReal (h == 1 ? "bassmult" : "highshelf", (float) (h == 1 ? std::sqrt (lo * hi) : 0.5 * (lo + hi)));
    }
    proc.presetDirty = true;
    repaint (screenRect().expanded (6).toNearestInt());
}

void LascauxEditor::mouseUp (const MouseEvent&)
{
    if (dragHandle < 0) return;
    for (auto* id : { kHandleX[dragHandle], kHandleY[dragHandle] }) if (id != nullptr) proc.apvts.getParameter (id)->endChangeGesture();
    dragHandle = -1;
    repaint (screenRect().expanded (6).toNearestInt());
}

void LascauxEditor::mouseDoubleClick (const MouseEvent& e)
{
    const int h = screenRect().contains (e.position) ? hitHandle (e.position) : -1;
    if (h < 0 || e.mods.isPopupMenu()) return;
    for (auto* id : { kHandleX[h], kHandleY[h] })
        if (id != nullptr) { auto* prm = proc.apvts.getParameter (id); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
    repaint();
}

void LascauxEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int h = screenRect().contains (e.position) ? hitHandle (e.position) : -1;
    if (h < 0) return;
    const char* id = kHandleY[h] != nullptr ? kHandleY[h] : kHandleX[h];
    auto* prm = proc.apvts.getParameter (id);
    const float step = (e.mods.isShiftDown() ? 0.01f : 0.03f) * (w.deltaY >= 0 ? 1.0f : -1.0f);
    prm->beginChangeGesture(); prm->setValueNotifyingHost (jlimit (0.0f, 1.0f, prm->getValue() + step)); prm->endChangeGesture();
    proc.presetDirty = true;
}

void LascauxEditor::prevNextPreset (int dir)
{
    const int n = (int) LascauxProcessor::factoryPresets().size();
    const int cur = proc.currentPreset.load();
    proc.loadFactoryPreset (((cur < 0 ? 0 : cur) + dir + n) % n);
    repaint();
}

void LascauxEditor::prevNextMode (int dir)
{
    const int n = vm::numModes();
    setChoice ("mode", ((int) proc.pMode->load() + dir + n) % n);
}

void LascauxEditor::showModeMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    const int cur = (int) proc.pMode->load();
    VmMenu::addHeader (m, fonts, VmMenu::icoShape, cAccent, "Reverb mode", vm::spec (cur).name);
    String fam;
    for (int i = 0; i < vm::numModes(); ++i)
    {
        const auto& S = vm::spec (i);
        if (fam != S.family) { fam = S.family; m.addSectionHeader (fam); }
        m.addItem (1 + i, S.name, true, i == cur);
    }
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (modeRect().toNearestInt())).withMinimumWidth (modeRect().toNearestInt().getWidth()),
                     [this] (int r) { if (r >= 1) setChoice ("mode", r - 1); });
}

static File presetFolder()
{
    auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Nine Hands DSP").getChildFile ("Lascaux");
    f.createDirectory();
    return f;
}

void LascauxEditor::savePreset()
{
    chooser = std::make_unique<FileChooser> ("Save Lascaux preset", presetFolder().getChildFile (proc.presetName + ".lascaux"), "*.lascaux");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("lascaux");
        if (auto xml = proc.savePresetTree().createXml()) xml->writeTo (f);
        proc.presetName = f.getFileNameWithoutExtension();
        proc.presetDirty = false; proc.currentPreset = -1;
        repaint();
    });
}

void LascauxEditor::loadPreset()
{
    chooser = std::make_unique<FileChooser> ("Load Lascaux preset", presetFolder(), "*.lascaux");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        if (auto xml = XmlDocument::parse (f))
            proc.loadPresetTree (ValueTree::fromXml (*xml), f.getFileNameWithoutExtension());
        repaint();
    });
}

void LascauxEditor::showStatus (const String& s) { status = s; statusTime = nowS(); }

//------------------------------------------------------------------ menus (toujours ouverts là où on clique)
void LascauxEditor::showParamMidiMenu (RangedAudioParameter* p)
{
    auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p);
    if (wp == nullptr) return;
    const int pi = proc.paramIndexOf (wp->paramID);
    if (pi < 0) return;
    const int cc = proc.ccForParam (pi);
    const String name = p->getName (40);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    VmMenu::addHeader (m, fonts, VmMenu::icoMidi, cAccent, name, cc >= 0 ? "MIDI: CC " + String (cc) : String ("MIDI: not assigned"));
    m.addItem (1, "MIDI Learn: " + name, true, proc.learnParam.load() == pi);
    m.addItem (2, "Clear MIDI: " + name, cc >= 0);
    m.addItem (3, "Cancel MIDI learn", proc.learnParam.load() >= 0);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [this, pi] (int r)
    {
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
    });
}

static const char* const kMidiIds[] = { "mix", "decay", "predelay", "size", "attack", "earlydiff", "latediff", "modrate", "moddepth",
                                        "lowcut", "highcut", "bassmult", "bassxover", "highshelf", "highfreq", "width", "mode", "color" };
static constexpr int kNumMidiIds = (int) (sizeof (kMidiIds) / sizeof (kMidiIds[0]));

PopupMenu LascauxEditor::buildContextMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    VmMenu::addHeader (m, fonts, VmMenu::icoShape, cAccent, "Lascaux", "Algorithmic studio reverb");
    PopupMenu fact, settings, modes, colors, midi, size, gl;
    const auto& fp = LascauxProcessor::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) fact.addItem (1 + i, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
    m.addSubMenu ("Factory presets", fact);
    m.addItem (90, "Load user preset...");
    m.addItem (91, "Save user preset...");
    m.addSeparator();
    String fam;
    for (int i = 0; i < vm::numModes(); ++i)
    {
        const auto& S = vm::spec (i);
        if (fam != S.family) { fam = S.family; modes.addSectionHeader (fam); }
        modes.addItem (300 + i, S.name, true, (int) proc.pMode->load() == i);
    }
    settings.addSubMenu ("Reverb mode", modes);
    for (int i = 0; i < 3; ++i) colors.addItem (150 + i, vm::colorName (i), true, (int) proc.pColor->load() == i);
    settings.addSubMenu ("Color", colors);
    settings.addItem (100, "Mix lock (presets keep the mix)", true, proc.mixLock.load());
    m.addSubMenu ("Settings", settings);
    m.addSeparator();
    midi.addSectionHeader ("MIDI LEARN");
    for (int i = 0; i < kNumMidiIds; ++i)
    {
        const int pi = proc.paramIndexOf (kMidiIds[i]);
        const int cc = proc.ccForParam (pi);
        midi.addItem (200 + i, "Learn: " + proc.getParameters()[pi]->getName (40) + (cc >= 0 ? "  (CC " + String (cc) + ")" : String ("  (not assigned)")), true, proc.learnParam.load() == pi);
    }
    midi.addSeparator();
    midi.addItem (250, "Cancel MIDI learn", proc.learnParam.load() >= 0);
    midi.addItem (251, "Clear all MIDI assignments");
    m.addSubMenu ("MIDI", midi);
    m.addSeparator();
    static const char* sz[3] = { "60 %", "75 %", "100 %" };
    const int cur = jmax (0, proc.uiSizeIdx.load());
    for (int i = 0; i < 3; ++i) size.addItem (130 + i, sz[i], true, cur == i);
    m.addSubMenu ("Plugin size", size);
    for (int i = 0; i < 4; ++i) gl.addItem (140 + i, "Glow " + String ((i + 1) * 25) + " %" + (i == 3 ? "  (default)" : ""), true, proc.glowIdx.load() == i);
    m.addSubMenu ("Glow intensity", gl);
    return m;
}

void LascauxEditor::showMainMenu()
{
    buildContextMenu().showMenuAsync (PopupMenu::Options().withMousePosition(), [this] (int r) { handleMainMenu (r); });
}

void LascauxEditor::handleMainMenu (int r)
{
    if (r >= 1 && r < 90) proc.loadFactoryPreset (r - 1);
    else if (r == 90) loadPreset();
    else if (r == 91) savePreset();
    else if (r == 100) { proc.mixLock = ! proc.mixLock.load(); showStatus (proc.mixLock.load() ? "MIX LOCK  ON" : "MIX LOCK  OFF"); }
    else if (r >= 150 && r < 153) setChoice ("color", r - 150);
    else if (r >= 300 && r < 300 + vm::numModes()) setChoice ("mode", r - 300);
    else if (r >= 200 && r < 200 + kNumMidiIds) proc.learnParam = proc.paramIndexOf (kMidiIds[r - 200]);
    else if (r == 250) proc.learnParam = -1;
    else if (r == 251) { for (auto& x : proc.ccMap) x = -1; proc.learnParam = -1; }
    else if (r >= 130 && r < 133) { proc.uiSizeIdx = r == 130 ? -1 : r - 130; setScaleIndex (r - 130); }
    else if (r >= 140 && r < 144) { proc.glowIdx = r - 140; showStatus ("GLOW  " + String ((r - 139) * 25) + " %"); }
    repaint();
}

//------------------------------------------------------------------ anti-gel v2
void LascauxEditor::useSoftwareRenderer()
{
    auto* peer = getPeer();
    if ((void*) peer != lastPeer) { lastPeer = (void*) peer; repaint(); }
    lastRendererCheck = nowS();
   #if JUCE_WINDOWS
    if (peer != nullptr)
    {
        int sw = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (sw < 0) sw = 0;
        if (peer->getCurrentRenderingEngine() != sw) peer->setCurrentRenderingEngine (sw);
    }
   #endif
}

void LascauxEditor::trackHostWindow()
{
    if (auto* peer = getPeer())
    {
        void* handle = peer->getNativeHandle();
        const float H = kRackH;
        if (handle != nullptr && ! hostLock.isAttachedTo (handle))
        {
            Component::SafePointer<Component> top (&peer->getComponent());
            hostLock.attach (handle, [top] { return top != nullptr ? top->getWidth() : 0; });
            hostLock.setMinimumSize ((int) std::round (kRefW * kDefaultScale), (int) std::round (H * kDefaultScale));
            hostLock.setMaximumSize ((int) std::round (kRefW * kMaxScale), (int) std::round (H * kMaxScale));
            hostLock.enforceNow();
        }
        if (getWidth() < (int) (kRefW * kDefaultScale) - 2) hostLock.enforceNow();
    }
    else hostLock.detach();
}

void LascauxEditor::parentHierarchyChanged() { useSoftwareRenderer(); trackHostWindow(); }
void LascauxEditor::visibilityChanged()      { useSoftwareRenderer(); if (isShowing()) repaint(); }

void LascauxEditor::askRepaint (Rectangle<int> r)
{
    if (pendingSince <= 0.0) pendingSince = nowS();
    repaint (r);
}

//------------------------------------------------------------------ 30 Hz
void LascauxEditor::timerCallback()
{
    const double t = nowS();
    if ((void*) getPeer() != lastPeer || t - lastRendererCheck > 1.0) { useSoftwareRenderer(); trackHostWindow(); }
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // réglages qui bougent (souris, automation, MIDI) -> ligne d'état
    auto& params = proc.getParameters();
    bool facadeChanged = false;
    for (int i = 0; i < params.size() && i < (int) lastParamValues.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - lastParamValues[(size_t) i]) > 0.0005f)
        {
            lastParamValues[(size_t) i] = v;
            showStatus (params[i]->getName (40).toUpperCase() + "   " + params[i]->getCurrentValueAsText());
            facadeChanged = true;
        }
    }
    if (facadeChanged) { updateGraphRange(); repaint(); }
    if (proc.glowIdx.load() != lastGlow) { lastGlow = proc.glowIdx.load(); repaint(); }

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0) showStatus ("MIDI LEARN  " + params[lp]->getName (40));
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + params[pi]->getName (40));
    }

    // analyseur : FFT de la réverbération (fenêtre de Hann), retombée douce
    {
        const int w = proc.scopeWrite.load();
        if (w != lastScopeWrite)
        {
            lastScopeWrite = w;
            const int N = 4096;
            for (int i = 0; i < N; ++i)
            {
                const float hw = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (N - 1));
                fftBuf[(size_t) i] = proc.scope[(w + i) & (LascauxProcessor::kScopeSize - 1)] * hw;
            }
            std::fill (fftBuf.begin() + N, fftBuf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (fftBuf.data());
            for (int b = 0; b < N / 2; ++b)
            {
                const float db = Decibels::gainToDecibels (fftBuf[(size_t) b] * 4.0f / (float) N, -120.0f);
                float& d = specDb[(size_t) b];
                d = db > d ? d + (db - d) * 0.6f : d + (db - d) * 0.12f;
            }
            askRepaint (graphRect().expanded (4).toNearestInt());
        }
    }

    // ligne d'état
    const float target = (t - statusTime < 2.5) ? 1.0f : 0.0f;
    const float na = target > statusAlpha ? jmin (1.0f, statusAlpha + 0.28f) : jmax (0.0f, statusAlpha - 0.11f);
    if (std::abs (na - statusAlpha) > 0.001f) { statusAlpha = na; askRepaint (pill().expanded (4).toNearestInt()); }

    for (auto* k : { &decayKnob, &mixKnob, &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &rateKnob, &depthKnob, &widthKnob, &loKnob, &hiKnob }) k->tick();
    pills.update();
}
