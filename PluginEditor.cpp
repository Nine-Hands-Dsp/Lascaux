#include "PluginEditor.h"
#include "NineHandsStatusText.h"
#include "BinaryData.h"

// ---- niveaux des vu-metres (NINE HANDS | DSP) ---------------------------------------------------------------
// Lit le niveau crete accumule par le thread audio depuis la derniere image. REAPER envoie l'audio par paquets :
// une image sans paquet recu lisait 0 et faisait retomber le vu-metre, qui remontait a l'image suivante
// (scintillement). -1 = aucun bloc audio depuis la derniere lecture : on redonne la derniere valeur recue
// pendant ~5 images (~165 ms), puis 0 (transport arrete, piste muette).
#include <unordered_map>
#include <atomic>
static float nhTakeLevel (std::atomic<float>& a)
{
    struct Hold { float last = 0.0f; int idle = 0; };
    static auto* holds = new std::unordered_map<const void*, Hold>();      // thread de messages uniquement, jamais detruit
    auto& h = (*holds)[(const void*) &a];
    const float v = a.exchange (-1.0f);
    if (v >= 0.0f) { h.last = v; h.idle = 0; return v; }
    if (++h.idle < 5) return h.last;
    h.last = 0.0f;
    return 0.0f;
}
// --------------------------------------------------------------------------------------------------------------


using namespace juce;
using namespace LxUi;
using NhMenu::fnt;

//==============================================================================
namespace
{
    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }
    String hzStr (double f) { return f >= 1000.0 ? String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : String ((int) std::round (f)) + " Hz"; }
    String secStr (double s) { return s < 1.0 ? String ((int) std::round (s * 1000.0)) + " ms" : String (s, s < 10.0 ? 2 : 1) + " s"; }
    const String dot = String (" ") + String::charToString (0xB7) + String (" ");

    // fiche de chaque mode : époque / année, inspiration, étiquette technique
    struct ModeInfo { const char* year; const char* ref; };
    const ModeInfo kInfo[] = {
        { "70s", "" },        { "80s", "" },     { "80s", "" },
        { "80s", "" },                { "80s", "" },         { "80s", "" },
        { "80s", "" },        { "80s", "" },        { "70s", "" },
        { "80s", "" },          { "80s", "" },     { "NOW", "" },
        { "80s", "" },         { "NOW", "" },   { "80s", "" },
        { "NOW", "" },        { "NOW", "" }, { "NOW", "" },
        { "NOW", "" },           { "80s", "" },
        { "1957", "" },            { "1976", "" },                    { "1978", "" },
        { "1986", "" },       { "1981", "" },         { "1981", "" },
        { "2007", "" },               { "1956", "" }, { "1961", "" },
        { "70s", "" },                { "80s", "" } };

    String tagFor (int m)
    {
        const auto& S = vm::spec (m);
        String a = S.nonlin ? "NONLINEAR" : String (S.name).containsIgnoreCase ("spring") ? "SPRING"
                 : S.er == vm::erHall ? "HALL" : S.er == vm::erPlate ? "PLATE" : S.er == vm::erRoom ? "ROOM" : S.er == vm::erChamber ? "CHAMBER"
                 : S.er == vm::erAmbience ? "AMBIENCE" : S.er == vm::erDiscrete ? "DISCRETE" : "NEUTRAL";
        String b = S.mod == vm::modChorus ? "CHORUS" : S.mod == vm::modRandom ? "RANDOM" : S.mod == vm::modChaotic ? "WOW & FLUTTER"
                 : S.mod == vm::modEnsemble ? "ENSEMBLE" : "STATIC";
        if (S.dirty) b = "DIRTY";
        if (S.sanct) b += dot + "12 BIT";
        if (S.disp > 0 && ! a.contains ("SPRING")) b += dot + "DISPERSION";
        return a + dot + b;
    }

    // lumière d'ambiance de la façade : source sur la diagonale haut gauche (45°)
    void paintFacade (Graphics& g, Rectangle<float> r)
    {
        g.setColour (col::bg); g.fillRect (r);
        const float d = r.getWidth() + r.getHeight();
        ColourGradient lit (Colours::white.withAlpha (0.045f), r.getX(), r.getY(), Colours::black.withAlpha (0.12f), r.getX() + d * 0.5f, r.getY() + d * 0.5f, false);
        g.setGradientFill (lit); g.fillRect (r);
        const float c = d * 0.36f;
        ColourGradient sat (Colours::transparentWhite, r.getX() + c * 0.5f - d * 0.08f, r.getY() + c * 0.5f - d * 0.08f,
                            Colours::transparentWhite, r.getX() + c * 0.5f + d * 0.08f, r.getY() + c * 0.5f + d * 0.08f, false);
        sat.addColour (0.5, Colours::white.withAlpha (0.03f));
        g.setGradientFill (sat); g.fillRect (r);
    }

    void paintPanel (Graphics& g, Rectangle<float> r, float s, Colour top = col::panelTop, Colour bottom = col::panelBottom)
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (1.5f * s, 2.0f * s), 7.0f * s);
        ColourGradient bg (top, r.getX(), r.getY(), bottom, r.getRight(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 7.0f * s);
        g.setColour (col::panelBorder);
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f * s, 1.0f);
        g.setColour (Colours::white.withAlpha (0.04f));
        g.drawLine (r.getX() + 8 * s, r.getY() + 1.0f, r.getRight() - 8 * s, r.getY() + 1.0f, 1.0f);
    }

    void paintChip (Graphics& g, Rectangle<float> r, const String& t, bool on, float s, const Font& f, float glow, bool dimText = false)
    {
        g.setColour (col::segBg);
        g.fillRoundedRectangle (r, 4.0f * s);
        if (on)
        {
            g.setColour (col::accent.withAlpha (0.10f * glow)); g.fillRoundedRectangle (r.expanded (2.5f * s), 6.0f * s);
            g.setColour (col::chipOn); g.fillRoundedRectangle (r, 4.0f * s);
        }
        g.setColour (on ? col::accent : col::segBorder);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f * s, 1.0f);
        g.setColour (on ? Colours::white : dimText ? col::dim : Colour (0xffc3cad3));
        g.setFont (f);
        g.drawFittedText (t, r.toNearestInt(), Justification::centred, 1, 0.8f);
    }

    void title (Graphics& g, const Font& f, const String& t, Rectangle<float> r, Justification j = Justification::centredLeft)
    {
        g.setFont (f); g.setColour (col::dim); g.drawText (t, r, j, false);
    }

    float gainToDb (float g) { return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f; }
}

//==============================================================================
//  Potard
//==============================================================================
Knob::Knob (LascauxEditor& e, String l) : label (std::move (l)), ed (e)
{
    ed.pills.add (this, [this] { return pill(); }, [this] { return ed.font (1, pillFont()); });
}

Knob::~Knob() { ed.pills.remove (this); }

void Knob::attach (RangedAudioParameter* p, bool bip)
{
    att.reset();
    param = p; bipolar = bip;
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v) { norm = param->convertTo0to1 (v); repaint(); });
    att->sendInitialUpdate();
    shownAngle = prevAngle = angleOf (norm);
}

float Knob::angleOf (float v) const { return MathConstants<float>::pi * (-0.75f + 1.5f * v); }

Point<float> Knob::centre() const
{
    const float s = ed.sc();
    const float d = jmin ((float) getWidth(), (float) getHeight() - 13.0f * s);
    return { getWidth() * 0.5f, d * 0.5f + (1.0f - ringScale) * d * 0.25f };
}

float Knob::ringRadius() const
{
    const float s = ed.sc();
    const float d = jmin ((float) getWidth(), (float) getHeight() - 13.0f * s);
    return (d * 0.5f - jmax (2.0f * s, d * 0.04f) - 1.0f * s) * ringScale;
}

String Knob::valueText() const
{
    if (param == nullptr) return {};
    return format ? format (param->convertFrom0to1 (norm)) : param->getCurrentValueAsText();
}

void Knob::touchPill() { lastActive = Time::getMillisecondCounterHiRes() * 0.001; }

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
    if (std::abs (shownAngle - prevAngle) > 1.0e-5f) { prevAngle = shownAngle; repaint(); }       // toujours net : aucun flou de mouvement
    const int px = jmax (8, (int) std::ceil (2.0f * nhrack::faceRadius (ringRadius()) * Component::getApproximateScaleFactorForComponent (this)));
    if (px != facePx) { facePx = px; face = nhrack::makeAnodisedFace (px); repaint(); }
}

void Knob::paint (Graphics& g)
{
    const float s = ed.sc();
    nhrack::Look k;
    k.c = centre(); k.ring = ringRadius(); k.angle = shownAngle;
    k.a0 = angleOf (0.0f); k.a1 = angleOf (1.0f); k.from = bipolar ? 0.0f : k.a0;
    k.s = s; k.glow = ed.glow(); k.alpha = 1.0f;
    k.colour = colour; k.face = &face;
    nhrack::paintKnob (g, k);
    g.setFont (ed.font (2, 8.4f * s).withExtraKerningFactor (0.14f));
    g.setColour (col::dim);
    g.drawText (label, labelBox(), Justification::centred, false);
}

Rectangle<float> Knob::labelBox() const
{
    const float s = ed.sc();
    const float ly = jmin ((float) getHeight() - 12.0f * s, centre().y + ringRadius() + 7.0f * s);
    return Rectangle<float> (-20.0f * s, ly, (float) getWidth() + 40.0f * s, 11.0f * s);
}

float Knob::pillFont() const
{
    const float s = ed.sc();
    return jlimit (valueFont, valueFont * 1.35f, ringRadius() / s * 0.19f) * s;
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
    {
        const auto lb = labelBox();
        const float lw = GlyphArrangement::getStringWidth (ed.font (2, 8.4f * s).withExtraKerningFactor (0.14f), label) + 4.0f * s;
        if (lw > 5.0f * s) p.labelBox = Rectangle<float> (lw, 9.0f * s).withCentre ({ lb.getCentreX(), lb.getY() + 5.5f * s });
    }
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
    if (e.mods.isPopupMenu()) { ed.showParamMidiMenu (param, param->getName (64)); return; }
    dragging = true; dragStart = norm;
    att->beginGesture();
    e.source.enableUnboundedMouseMovement (true);
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging || param == nullptr) return;
    const float k = e.mods.isShiftDown() ? 0.0008f : 0.0045f;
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

void Knob::mouseDoubleClick (const MouseEvent&)
{
    touchPill();
    if (param != nullptr) att->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    touchPill();
    if (param == nullptr) return;
    const float step = (e.mods.isShiftDown() ? 0.005f : 0.03f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * jmin (1.0f, std::abs (w.deltaY) * 4.0f);
    att->setValueAsCompleteGesture (param->convertFrom0to1 (jlimit (0.0f, 1.0f, norm + step)));
}

//==============================================================================
//  Liste des modes
//==============================================================================
ModeList::ModeList (LascauxEditor& e) : ed (e) {}

std::vector<int> ModeList::modesOf (int f) const
{
    std::vector<int> v;
    for (int m = 0; m < vm::numModes(); ++m) if ((String (vm::spec (m).family) == "VINTAGE") == (f == 0)) v.push_back (m);
    return v;
}

Rectangle<float> ModeList::tabRect (int f) const
{
    const float s = ed.sc();
    const float w = ((float) getWidth() - 24.0f * s - 4.0f * s) * 0.5f;
    return { 12.0f * s + (float) f * (w + 4.0f * s), 22.0f * s, w, 15.0f * s };
}

Rectangle<float> ModeList::rowRect (int idx) const
{
    const float s = ed.sc();
    const int n = (int) modesOf (tab).size();
    const float pitch = jmin (18.5f, 262.0f / (float) n);
    return { 6.0f * s, (44.0f + pitch * (float) idx) * s, (float) getWidth() - 12.0f * s, (pitch - 1.4f) * s };
}

void ModeList::followCurrent()
{
    const int cur = (int) ed.proc.pMode->load();
    if (cur != shownMode) { shownMode = cur; tab = String (vm::spec (cur).family) == "VINTAGE" ? 0 : 1; repaint(); }
}

void ModeList::paint (Graphics& g)
{
    const float s = ed.sc();
    paintPanel (g, getLocalBounds().toFloat(), s, Colour (0xff0b0e12), Colour (0xff090b0f));
    title (g, ed.font (2, 7.6f * s).withExtraKerningFactor (0.18f), "MODES", Rectangle<float> (12 * s, 7 * s, 120 * s, 10 * s));
    const int cur = (int) ed.proc.pMode->load();
    {
        g.setFont (ed.font (3, 7.0f * s));
        g.setColour (col::label);
        g.drawText (String (vm::numModes()) + " REVERBS", Rectangle<float> (60 * s, 7 * s, (float) getWidth() - 72 * s, 10 * s), Justification::centredRight, false);
    }
    static const char* tabs[2] = { "VINTAGE", "STUDIO LEGENDS" };
    for (int f = 0; f < 2; ++f)
        paintChip (g, tabRect (f), tabs[f], tab == f, s, ed.font (2, 6.6f * s).withExtraKerningFactor (0.12f), ed.glow());
    const auto list = modesOf (tab);
    const bool dense = list.size() > 12;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const int m = list[(size_t) i];
        const auto r = rowRect (i);
        const bool on = m == cur, hi = i == hover;
        if (on)
        {
            g.setColour (col::accent.withAlpha (0.08f * ed.glow())); g.fillRoundedRectangle (r.expanded (2.0f * s, 1.0f * s), 5.0f * s);
            g.setColour (col::chipOn); g.fillRoundedRectangle (r, 3.5f * s);
            g.setColour (col::accent.withAlpha (0.85f)); g.drawRoundedRectangle (r.reduced (0.5f), 3.5f * s, 1.0f);
        }
        else if (hi) { g.setColour (Colour (0xff141a21)); g.fillRoundedRectangle (r, 3.5f * s); }
        const float ld = (dense ? 4.0f : 5.0f) * s;
        const auto led = Rectangle<float> (ld, ld).withCentre ({ r.getX() + 9.0f * s, r.getCentreY() });
        if (on)
        {
            ColourGradient halo (col::accent.withAlpha (0.45f * ed.glow()), led.getCentreX(), led.getCentreY(), col::accent.withAlpha (0.0f), led.getCentreX() + 7.0f * s, led.getCentreY(), true);
            g.setGradientFill (halo); g.fillEllipse (led.expanded (5.0f * s));
            g.setColour (col::accentHi); g.fillEllipse (led);
            g.setColour (Colours::white.withAlpha (0.7f)); g.fillEllipse (led.reduced (1.3f * s));
        }
        else { g.setColour (Colour (0xff1e242c)); g.fillEllipse (led); g.setColour (Colour (0xff2c333d)); g.drawEllipse (led, 0.8f); }
        g.setFont (ed.font (1, (dense ? 8.2f : 9.4f) * s));
        g.setColour (on ? Colours::white : hi ? col::text : Colour (0xffc3cad3));
        g.drawText (vm::spec (m).name, r.withTrimmedLeft (17.0f * s), Justification::centredLeft, false);
        g.setFont (ed.font (3, (dense ? 6.6f : 7.2f) * s));
        g.setColour (on ? col::accentHi : col::label);
        g.drawText (kInfo[m].year, r.withTrimmedRight (6.0f * s), Justification::centredRight, false);
    }
}

void ModeList::mouseMove (const MouseEvent& e)
{
    int h = -1;
    const int n = (int) modesOf (tab).size();
    for (int i = 0; i < n; ++i) if (rowRect (i).contains (e.position)) h = i;
    if (h != hover) { hover = h; repaint(); }
}

void ModeList::mouseExit (const MouseEvent&) { if (hover >= 0) { hover = -1; repaint(); } }

void ModeList::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ed.showModeMenu(); return; }
    for (int f = 0; f < 2; ++f) if (tabRect (f).contains (e.position)) { tab = f; hover = -1; repaint(); return; }
    const auto list = modesOf (tab);
    for (int i = 0; i < (int) list.size(); ++i) if (rowRect (i).contains (e.position)) { ed.selectMode (list[(size_t) i]); return; }
}

//==============================================================================
//  Réponse impulsionnelle en arrière-plan : le vrai moteur, à 12 kHz (assez pour l'enveloppe), sur un fil à part
//==============================================================================
IrWorker::IrWorker() : Thread ("Lascaux IR")
{
    eng.prepare (12000.0);
    startThread (Thread::Priority::low);
}

IrWorker::~IrWorker() { stopThread (2000); }

void IrWorker::request (int mode, int color, const vm::Controls& c, double preMs)
{
    { const ScopedLock sl (lock); rqMode = mode; rqColor = color; rqC = c; rqPre = preMs; pending = true; }
    notify();
}

bool IrWorker::fetch (Result& out)
{
    const ScopedLock sl (lock);
    if (! ready) return false;
    out = res; ready = false;
    return true;
}

void IrWorker::run()
{
    while (! threadShouldExit())
    {
        wait (100);
        int mode, color; vm::Controls c; double pre;
        {
            const ScopedLock sl (lock);
            if (! pending) continue;
            pending = false; mode = rqMode; color = rqColor; c = rqC; pre = rqPre;
        }
        const double fs = 12000.0;
        const auto& S = vm::spec (mode);
        const double tail = S.nonlin ? jlimit (0.03, 1.6, c.decay * 0.35) * 1.25 + 0.15 : jmin (6.0, c.decay * 1.25 + 0.1);
        const double span = jlimit (0.25, 6.5, pre * 0.001 + tail);
        const int N = (int) (span * fs), preN = (int) std::round (pre * 0.001 * fs);
        eng.configure (mode, color == 0 ? 1 : color);   // 1970s : même enveloppe, le cœur à 12 kHz ne se sous-échantillonne pas
        eng.setControls (c);
        std::vector<float> y ((size_t) N, 0.0f);
        for (int i = 0; i < N && ! threadShouldExit(); ++i)
        {
            double l, r;
            const double x = i == preN ? 1.0 : 0.0;
            eng.process (x, x, l, r);
            y[(size_t) i] = (float) (0.5 * (l + r));
            if ((i & 4095) == 0) { const ScopedLock sl (lock); if (pending) break; }
        }
        { const ScopedLock sl (lock); if (pending) continue; }
        // enveloppe : crête et énergie par tranche, en dB relatifs au maximum
        const int B = 260;
        Result r; r.spanS = span; r.preS = pre * 0.001; r.mode = mode;
        r.peakDb.assign (B, -120.0f); r.rmsDb.assign (B, -120.0f);
        float mx = 1.0e-9f;
        for (auto v : y) mx = jmax (mx, std::abs (v));
        for (int b = 0; b < B; ++b)
        {
            const int a = b * N / B, e = jmax (a + 1, (b + 1) * N / B);
            float pk = 0; double en = 0;
            for (int i = a; i < e; ++i) { pk = jmax (pk, std::abs (y[(size_t) i])); en += (double) y[(size_t) i] * y[(size_t) i]; }
            r.peakDb[(size_t) b] = gainToDb (pk / mx);
            r.rmsDb[(size_t) b] = gainToDb ((float) std::sqrt (en / (e - a)) / mx);
        }
        // RT60 mesuré (intégration de Schroeder, pente entre -5 et -25 dB, extrapolée à -60 dB)
        {
            std::vector<double> sch ((size_t) N); double acc = 0;
            for (int i = N; i-- > 0;) { acc += (double) y[(size_t) i] * y[(size_t) i]; sch[(size_t) i] = acc; }
            auto tAt = [&] (double db) { for (int i = preN; i < N; ++i) if (10.0 * std::log10 (sch[(size_t) i] / sch[(size_t) preN] + 1e-300) < db) return (double) (i - preN) / fs; return -1.0; };
            const double t5 = tAt (-5.0), t25 = tAt (-25.0);
            r.rt60 = (t5 >= 0 && t25 > t5) ? (t25 - t5) * 3.0 : 0.0;
            if (S.nonlin) r.rt60 = 0.0;
        }
        const ScopedLock sl (lock);
        res = std::move (r); ready = true;
    }
}

//==============================================================================
//  Écran
//==============================================================================
Screen::Screen (LascauxEditor& e) : ed (e)
{
    fftBuf.assign (2 * 4096, 0.0f);
    specDb.assign (2048, -120.0f);
}

Rectangle<float> Screen::mapArea() const  { const float s = ed.sc(); return { 12 * s, 62 * s, (float) getWidth() - 24 * s, 156 * s }; }
Rectangle<float> Screen::toneArea() const { const float s = ed.sc(); return { 12 * s, 228 * s, 252 * s, 72 * s }; }
Rectangle<float> Screen::specArea() const { const float s = ed.sc(); return { 272 * s, 228 * s, (float) getWidth() - 284 * s, 72 * s }; }
Rectangle<float> Screen::tonePlot() const { const float s = ed.sc(); return toneArea().withTrimmedTop (13 * s).withTrimmedBottom (10 * s).reduced (6 * s, 0); }

float Screen::xOfHz (float hz) const
{
    const auto a = tonePlot();
    return a.getX() + a.getWidth() * (float) (std::log (jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f));
}
float Screen::hzOfX (float x) const
{
    const auto a = tonePlot();
    return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth()));
}
float Screen::yOfSec (float sec) const
{
    const auto a = tonePlot();
    const float t = (float) (std::log (jmax (1.0e-3f, sec) / toneBot) / std::log (toneTop / toneBot));
    return a.getBottom() - a.getHeight() * jlimit (-0.05f, 1.05f, t);
}
float Screen::secOfY (float y) const
{
    const auto a = tonePlot();
    return toneBot * std::pow (toneTop / toneBot, (a.getBottom() - y) / a.getHeight());
}

Point<float> Screen::handlePos (int h) const
{
    auto& P = ed.proc;
    const auto c = P.currentControls();
    const int mode = (int) P.pMode->load();
    const double mean = vm::meanLineSeconds (mode, c.size);
    const auto a = tonePlot();
    switch (h)
    {
        case 0: return { xOfHz (P.pLoCut->load()), a.getBottom() - 4 * ed.sc() };
        case 1: { const float f = jmax (30.0f, P.pBassX->load() * 0.35f); return { xOfHz (f), yOfSec ((float) vm::rt60At (f, mode, c, mean)) }; }
        case 2: { const float f = jmin (18000.0f, P.pHiFreq->load() * 1.8f); return { xOfHz (f), yOfSec ((float) vm::rt60At (f, mode, c, mean)) }; }
        case 3: return { xOfHz (P.pHiCut->load()), a.getBottom() - 4 * ed.sc() };
        default: return {};
    }
}

int Screen::hitHandle (Point<float> p) const
{
    if (! toneArea().contains (p)) return -1;
    int best = -1; float bd = 10.0f * ed.sc();
    for (int h = 0; h < 4; ++h) { const float d = handlePos (h).getDistanceFrom (p); if (d < bd) { bd = d; best = h; } }
    return best;
}

void Screen::tick()
{
    // enveloppe demandée au fil de calcul dès qu'un réglage change ; le résultat arrive quelques dizaines de ms plus tard
    if (dirty)
    {
        dirty = false;
        const float d = ed.proc.pDecay->load();
        toneTop = jlimit (1.0f, 400.0f, std::pow (2.0f, std::ceil (std::log2 (d * 3.0f))));
        toneBot = toneTop / 64.0f;
        worker.request ((int) ed.proc.pMode->load(), (int) ed.proc.pColor->load(), ed.proc.currentControls(), ed.proc.pPre->load());
        ed.askRepaint (getBoundsInParent());
    }
    if (worker.fetch (ir)) { measuredRt60 = ir.rt60; ed.askRepaint (getBoundsInParent()); ed.meters.repaint(); }

    // analyseur de la réverbération
    const int w = ed.proc.scopeWrite.load();
    if (w != lastScopeWrite)
    {
        lastScopeWrite = w;
        const int N = 4096;
        for (int i = 0; i < N; ++i)
        {
            const float hw = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (N - 1));
            fftBuf[(size_t) i] = ed.proc.scope[(w + i) & (LascauxProcessor::kScopeSize - 1)] * hw;
        }
        std::fill (fftBuf.begin() + N, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftBuf.data());
        for (int b = 0; b < N / 2; ++b)
        {
            const float db = Decibels::gainToDecibels (fftBuf[(size_t) b] * 4.0f / (float) N, -120.0f);
            float& dd = specDb[(size_t) b];
            dd = db > dd ? dd + (db - dd) * 0.6f : dd + (db - dd) * 0.12f;
        }
        ed.askRepaint (specArea().translated ((float) getX(), (float) getY()).getSmallestIntegerContainer().expanded (2));
    }
}

void Screen::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    g.setColour (col::screen);
    g.fillRoundedRectangle (r, 7.0f * s);

    const int mi = (int) ed.proc.pMode->load();
    const auto& S = vm::spec (mi);
    // fiche
    g.setColour (col::text);
    g.setFont (ed.font (2, 17.0f * s));
    g.drawText (S.name, Rectangle<float> (16 * s, 9 * s, 300 * s, 22 * s), Justification::centredLeft, false);
    g.setFont (ed.font (0, 8.2f * s));
    g.setColour (col::dim);
    g.drawText (String (kInfo[mi].year), Rectangle<float> (16 * s, 31 * s, 330 * s, 12 * s), Justification::centredLeft, false);
    g.setFont (ed.font (0, 7.8f * s));
    g.setColour (col::label);
    g.drawText (S.blurb, Rectangle<float> (16 * s, 43 * s, 400 * s, 12 * s), Justification::centredLeft, false);
    // étiquette technique + époque
    {
        const auto f = ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f);
        const String type = tagFor (mi);
        const float tw = GlyphArrangement::getStringWidth (f, type) + 16 * s;
        const auto tr = Rectangle<float> ((float) getWidth() - 14 * s - tw, 12 * s, tw, 15 * s);
        g.setColour (Colour (0xff12161b)); g.fillRoundedRectangle (tr, 7.5f * s);
        g.setColour (col::accent.withAlpha (0.55f)); g.drawRoundedRectangle (tr.reduced (0.5f), 7.5f * s, 1.0f);
        g.setFont (f); g.setColour (col::accentHi);
        g.drawText (type, tr, Justification::centred, false);
        const int cl = (int) ed.proc.pColor->load();
        g.setFont (ed.font (2, 6.6f * s).withExtraKerningFactor (0.16f));
        g.setColour (col::label);
        const String era = String ("ERA ") + String::charToString (0x25CF) + " " + vm::colorName (cl);
        const float ew = GlyphArrangement::getStringWidth (g.getCurrentFont(), era);
        g.drawText ("ERA", Rectangle<float> ((float) getWidth() - 14 * s - ew, 34 * s, ew, 14 * s), Justification::centredLeft, false);
        g.setColour (ed.ink());
        g.drawText (String::charToString (0x25CF) + " " + vm::colorName (cl), Rectangle<float> ((float) getWidth() - 14 * s - ew, 34 * s, ew, 14 * s), Justification::centredRight, false);
    }
    paintMap (g);
    paintTone (g);
    paintSpectrum (g);
    g.setColour (col::screenBorder);
    g.drawRoundedRectangle (r.reduced (0.5f), 7.0f * s, 1.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (r.reduced (1.5f), 6.5f * s, 1.5f);
}

void Screen::paintMap (Graphics& g)
{
    const float s = ed.sc();
    const auto a = mapArea();
    const Colour in = ed.ink();
    g.setColour (Colour (0xff090c10)); g.fillRoundedRectangle (a, 5.0f * s);
    const float x0 = a.getX() + 22.0f * s, x1 = a.getRight() - 10.0f * s;
    const float yTop = a.getY() + 14.0f * s, yBase = a.getBottom() - 18.0f * s;
    const float span = (float) jmax (0.05, ir.spanS);
    auto xOf = [&] (float t) { return x0 + (x1 - x0) * t / span; };
    auto yOf = [&] (float db) { return yBase - (yBase - yTop) * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    // grille
    g.setFont (ed.font (0, 7.0f * s));
    for (int db : { 0, -12, -24, -36, -48 })
    {
        const float y = yOf ((float) db);
        g.setColour (col::grid); g.drawHorizontalLine ((int) y, x0, x1);
        g.setColour (col::label.withAlpha (0.8f));
        g.drawText (String (db), Rectangle<float> (a.getX() + 2 * s, y - 5 * s, 18 * s, 10 * s), Justification::centredRight, false);
    }
    float step = 0.05f;
    for (float st : { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f }) { step = st; if (span / st <= 9.0f) break; }
    for (float t = 0; t <= span + 1.0e-3f; t += step)
    {
        const float x = xOf (t);
        g.setColour (col::grid); g.drawVerticalLine ((int) x, yTop, yBase);
        g.setColour (col::label);
        g.drawText (t >= 1.0f ? String (t, 2) + " s" : String ((int) std::round (t * 1000.0f)) + (t == 0 ? "" : " ms"), Rectangle<float> (x - 22 * s, yBase + 3 * s, 44 * s, 10 * s), Justification::centred, false);
    }
    // pré-délai
    if (ir.preS > 0.002)
    {
        const float xp = xOf ((float) ir.preS);
        g.setColour (Colours::white.withAlpha (0.025f));
        g.fillRect (Rectangle<float> (x0, yTop, xp - x0, yBase - yTop));
        g.setFont (ed.font (2, 6.2f * s).withExtraKerningFactor (0.12f));
        g.setColour (col::label);
        if (xp - x0 > 26 * s) g.drawText ("PRE", Rectangle<float> (x0, yBase - 11 * s, xp - x0, 9 * s), Justification::centred, false);
    }
    // son direct
    {
        const float x = xOf (0.0f);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.fillRoundedRectangle (Rectangle<float> (x - 1.2f * s, yOf (0.0f), 2.4f * s, yBase - yOf (0.0f)), 1.2f * s);
        g.setFont (ed.font (2, 6.4f * s).withExtraKerningFactor (0.12f));
        g.drawText ("DRY", Rectangle<float> (x + 3 * s, yTop - 9 * s, 30 * s, 9 * s), Justification::centredLeft, false);
    }
    const int B = (int) ir.peakDb.size();
    if (B > 1)
    {
        g.saveState();
        g.reduceClipRegion (Rectangle<float> (x0, yTop - 6 * s, x1 - x0 + 4 * s, yBase - yTop + 6 * s).toNearestInt());
        // énergie (aire pleine)
        Path env;
        env.startNewSubPath (xOf (0.0f), yBase);
        for (int b = 0; b < B; ++b) env.lineTo (xOf (span * ((float) b + 0.5f) / (float) B), yOf (ir.rmsDb[(size_t) b]));
        env.lineTo (x1, yBase); env.closeSubPath();
        g.setGradientFill (ColourGradient (in.withAlpha (0.30f), 0, yTop, in.withAlpha (0.04f), 0, yBase, false));
        g.fillPath (env);
        // échos : une tige par tranche, plus sombres avec le temps
        const float gl = ed.glow();
        const float bw = jmax (1.0f, (x1 - x0) / (float) B * 0.55f);
        for (int b = 0; b < B; ++b)
        {
            const float db = ir.peakDb[(size_t) b];
            if (db < -60.0f) continue;
            const float t = span * ((float) b + 0.5f) / (float) B;
            const float x = xOf (t), y = yOf (db);
            const Colour c = in.interpolatedWith (in.darker (1.6f), jlimit (0.0f, 0.8f, (float) b / (float) B * 1.4f));
            g.setGradientFill (ColourGradient (c.withAlpha (0.9f), x, y, c.withAlpha (0.10f), x, yBase, false));
            g.fillRect (Rectangle<float> (x - bw * 0.5f, y, bw, yBase - y));
            // pointes des premières réflexions
            const bool early = t < ir.preS + 0.16;
            if (early && db > -30.0f && b > 0 && b < B - 1 && db >= ir.peakDb[(size_t) b - 1] && db >= ir.peakDb[(size_t) b + 1])
            {
                g.setColour (c.withAlpha (0.22f * gl)); g.fillEllipse (Rectangle<float> (8.0f * s, 8.0f * s).withCentre ({ x, y }));
                g.setColour (Colours::white.withAlpha (0.85f)); g.fillEllipse (Rectangle<float> (2.6f * s, 2.6f * s).withCentre ({ x, y }));
            }
        }
        // repère du RT60 mesuré
        if (ir.rt60 > 0.0 && ir.preS + ir.rt60 < span)
        {
            const float x = xOf ((float) (ir.preS + ir.rt60));
            for (float y = yTop; y < yBase; y += 5 * s) { g.setColour (in.withAlpha (0.6f)); g.fillRect (Rectangle<float> (x - 0.5f * s, y, 1.0f * s, 2.5f * s)); }
            g.setFont (ed.font (2, 6.2f * s).withExtraKerningFactor (0.12f));
            g.setColour (in);
            g.drawText ("RT60", Rectangle<float> (x + 3 * s, yTop, 40 * s, 9 * s), Justification::centredLeft, false);
        }
        g.restoreState();
    }
    // légende
    g.setFont (ed.font (2, 6.6f * s).withExtraKerningFactor (0.14f));
    g.setColour (col::dim);
    const String leg = "DECAY MAP" + dot + "IMPULSE RESPONSE";
    const float lw = GlyphArrangement::getStringWidth (g.getCurrentFont(), leg);
    g.drawText (leg, Rectangle<float> (x1 - lw, a.getY() + 3 * s, lw + 2, 10 * s), Justification::centredLeft, false);
}

void Screen::paintTone (Graphics& g)
{
    const float s = ed.sc();
    const auto a = toneArea();
    const auto p = tonePlot();
    const Colour in = ed.ink();
    auto& P = ed.proc;
    g.setColour (Colour (0xff090c10)); g.fillRoundedRectangle (a, 5.0f * s);
    g.setFont (ed.font (2, 6.6f * s).withExtraKerningFactor (0.14f));
    g.setColour (col::dim);
    g.drawText ("DECAY / FREQUENCY", Rectangle<float> (a.getX() + 8 * s, a.getY() + 3 * s, 120 * s, 9 * s), Justification::centredLeft, false);
    {
        const auto c = P.currentControls();
        g.setColour (col::label);
        g.setFont (ed.font (0, 6.4f * s));
        g.drawText ("bass " + String (c.bassMult, 2) + "x" + dot + "high " + String (c.highShelf, 1) + " dB",
                    Rectangle<float> (a.getRight() - 128 * s, a.getY() + 3 * s, 120 * s, 9 * s), Justification::centredRight, false);
    }
    for (double f : { 100.0, 1000.0, 10000.0 })
    {
        const float x = xOfHz ((float) f);
        g.setColour (col::grid); g.drawVerticalLine ((int) x, p.getY(), p.getBottom());
        g.setColour (col::label);
        g.setFont (ed.font (0, 6.4f * s));
        g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), Rectangle<float> (x - 12 * s, p.getBottom() + 1 * s, 24 * s, 8 * s), Justification::centred, false);
    }
    g.saveState();
    g.reduceClipRegion (a.reduced (1.0f).toNearestInt());
    // zones coupées
    if (P.pLoCut->load() > 10.05f)
    {
        const float xl = xOfHz (P.pLoCut->load());
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), p.getX(), 0, Colours::black.withAlpha (0.2f), xl + 10 * s, 0, false));
        g.fillRect (Rectangle<float> (a.getX(), p.getY(), xl + 10 * s - a.getX(), p.getHeight()));
    }
    if (P.pHiCut->load() < 19900.0f)
    {
        const float xh = xOfHz (P.pHiCut->load());
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.2f), xh - 10 * s, 0, Colours::black.withAlpha (0.6f), p.getRight(), 0, false));
        g.fillRect (Rectangle<float> (xh - 10 * s, p.getY(), a.getRight() - xh + 10 * s, p.getHeight()));
    }
    // courbe exacte
    {
        const auto c = P.currentControls();
        const int mode = (int) P.pMode->load();
        const double mean = vm::meanLineSeconds (mode, c.size);
        Path curve, fill;
        for (int i = 0; i <= 120; ++i)
        {
            const float x = p.getX() + p.getWidth() * (float) i / 120.0f;
            const float y = yOfSec ((float) vm::rt60At (hzOfX (x), mode, c, mean));
            if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, p.getBottom()); } else curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (p.getRight(), p.getBottom()); fill.closeSubPath();
        g.setGradientFill (ColourGradient (in.withAlpha (0.24f), 0, p.getY(), in.withAlpha (0.0f), 0, p.getBottom(), false));
        g.fillPath (fill);
        g.setColour (in.withAlpha (0.25f * ed.glow())); g.strokePath (curve, PathStrokeType (3.5f * s));
        g.setColour (in); g.strokePath (curve, PathStrokeType (1.5f * s));
    }
    // poignées
    for (int h = 0; h < 4; ++h)
    {
        const auto q = handlePos (h);
        const bool hot = h == hoverHandle || h == dragHandle;
        const float rr = (hot ? 4.6f : 3.6f) * s;
        if (h == 0 || h == 3)
        {
            g.setColour (in.withAlpha (hot ? 0.55f : 0.28f));
            g.fillRect (Rectangle<float> (q.x - 0.5f * s, p.getY(), 1.0f * s, p.getHeight()));
            Path tri; tri.addTriangle (q.x - rr, q.y + rr * 0.8f, q.x + rr, q.y + rr * 0.8f, q.x, q.y - rr);
            g.setColour (in); g.fillPath (tri);
        }
        else
        {
            g.setColour (in.withAlpha (0.25f * ed.glow())); g.fillEllipse (Rectangle<float> (rr * 3.4f, rr * 3.4f).withCentre (q));
            g.setColour (Colour (0xff090c10)); g.fillEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (q));
            g.setColour (in); g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (q), 1.5f * s);
        }
    }
    g.restoreState();
}

void Screen::paintSpectrum (Graphics& g)
{
    const float s = ed.sc();
    const auto a = specArea();
    const Colour in = ed.ink();
    g.setColour (Colour (0xff090c10)); g.fillRoundedRectangle (a, 5.0f * s);
    g.setFont (ed.font (2, 6.6f * s).withExtraKerningFactor (0.14f));
    g.setColour (col::dim);
    g.drawText ("SPACE & MOTION", Rectangle<float> (a.getX() + 8 * s, a.getY() + 3 * s, 120 * s, 9 * s), Justification::centredLeft, false);
    g.setColour (col::label);
    g.setFont (ed.font (0, 6.4f * s));
    g.drawText ("live spectrum of the reverb", Rectangle<float> (a.getRight() - 160 * s, a.getY() + 3 * s, 152 * s, 9 * s), Justification::centredRight, false);
    const auto pa = a.withTrimmedTop (13 * s).reduced (6 * s, 3 * s);
    const int nb = (int) specDb.size();
    const double fsr = jmax (8000.0, ed.proc.getSampleRate() > 0 ? ed.proc.getSampleRate() : 48000.0);
    Path sp, line;
    sp.startNewSubPath (pa.getX(), pa.getBottom());
    for (int px = 0; px <= (int) pa.getWidth(); px += 2)
    {
        const float x = pa.getX() + (float) px;
        const float f = 20.0f * std::pow (1000.0f, (float) px / pa.getWidth());
        // graves : interpolation entre les points de la FFT (pas de marches) ; aigus : crête des points couverts par le pixel
        const float f2 = 20.0f * std::pow (1000.0f, (float) (px + 2) / pa.getWidth());
        const float bf = jlimit (1.0f, (float) nb - 2.0f, (float) (f / fsr * 2.0 * nb)), bf2 = jlimit (1.0f, (float) nb - 2.0f, (float) (f2 / fsr * 2.0 * nb));
        float db;
        if (bf2 - bf < 1.0f) { const int b0 = (int) bf; const float fr = bf - (float) b0; db = specDb[(size_t) b0] + (specDb[(size_t) b0 + 1] - specDb[(size_t) b0]) * fr; }
        else { db = -120.0f; for (int b = (int) bf; b <= (int) bf2; ++b) db = jmax (db, specDb[(size_t) b]); }
        const float y = pa.getBottom() - pa.getHeight() * jlimit (0.0f, 1.0f, (db + 96.0f) / 90.0f);
        sp.lineTo (x, y);
        if (px == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    sp.lineTo (pa.getRight(), pa.getBottom()); sp.closeSubPath();
    g.saveState();
    g.reduceClipRegion (a.reduced (1.0f).toNearestInt());
    for (double f : { 100.0, 1000.0, 10000.0 })
    {
        const float x = pa.getX() + pa.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
        g.setColour (col::grid); g.drawVerticalLine ((int) x, pa.getY(), pa.getBottom());
    }
    g.setGradientFill (ColourGradient (Colour (0x55d7dee8), 0, pa.getY(), Colour (0x08d7dee8), 0, pa.getBottom(), false));
    g.fillPath (sp);
    g.setColour (in.withAlpha (0.25f * ed.glow())); g.strokePath (line, PathStrokeType (3.0f * s));
    g.setColour (in); g.strokePath (line, PathStrokeType (1.1f * s));
    g.restoreState();
}

static const char* const kHandleX[4] = { "lowcut", "bassxover", "highfreq", "highcut" };
static const char* const kHandleY[4] = { nullptr, "bassmult", "highshelf", nullptr };

void Screen::mouseMove (const MouseEvent& e)
{
    const int h = hitHandle (e.position);
    if (h != hoverHandle) { hoverHandle = h; repaint (toneArea().toNearestInt().expanded (2)); }
    setMouseCursor (h >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void Screen::mouseExit (const MouseEvent&) { if (hoverHandle >= 0) { hoverHandle = -1; repaint(); } }

void Screen::mouseDown (const MouseEvent& e)
{
    const int h = hitHandle (e.position);
    if (e.mods.isPopupMenu())
    {
        if (h >= 0) { auto* p = ed.proc.apvts.getParameter (kHandleY[h] != nullptr && e.mods.isShiftDown() ? kHandleY[h] : kHandleX[h]); ed.showParamMidiMenu (p, p->getName (40)); }
        else ed.showMainMenu();
        return;
    }
    if (h < 0) return;
    dragHandle = h;
    for (auto* id : { kHandleX[h], kHandleY[h] }) if (id != nullptr) ed.proc.apvts.getParameter (id)->beginChangeGesture();
    mouseDrag (e);
}

void Screen::mouseDrag (const MouseEvent& e)
{
    if (dragHandle < 0) return;
    auto& P = ed.proc;
    auto setReal = [&P] (const char* id, float v) { auto* prm = P.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (prm->getNormalisableRange().snapToLegalValue (v))); };
    const int h = dragHandle;
    const float f = hzOfX (e.position.x);
    if (h == 0) setReal ("lowcut", f);
    if (h == 3) setReal ("highcut", f);
    if (h == 1) setReal ("bassxover", f / 0.35f);
    if (h == 2) setReal ("highfreq", f / 1.8f);
    if (h == 1 || h == 2)
    {
        // vertical : déclin visé sous la poignée -> multiplicateur grave / plateau aigu (dichotomie sur la courbe exacte)
        const float target = secOfY (e.position.y);
        const auto c0 = P.currentControls();
        const int mode = (int) P.pMode->load();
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
    repaint (toneArea().toNearestInt().expanded (2));
}

void Screen::mouseUp (const MouseEvent&)
{
    if (dragHandle < 0) return;
    for (auto* id : { kHandleX[dragHandle], kHandleY[dragHandle] }) if (id != nullptr) ed.proc.apvts.getParameter (id)->endChangeGesture();
    dragHandle = -1;
    repaint();
}

void Screen::mouseDoubleClick (const MouseEvent& e)
{
    const int h = hitHandle (e.position);
    if (h < 0 || e.mods.isPopupMenu()) return;
    for (auto* id : { kHandleX[h], kHandleY[h] })
        if (id != nullptr) { auto* prm = ed.proc.apvts.getParameter (id); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
}

void Screen::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int h = hitHandle (e.position);
    if (h < 0) return;
    auto* prm = ed.proc.apvts.getParameter (kHandleY[h] != nullptr ? kHandleY[h] : kHandleX[h]);
    const float step = (e.mods.isShiftDown() ? 0.01f : 0.03f) * (w.deltaY >= 0 ? 1.0f : -1.0f);
    prm->beginChangeGesture(); prm->setValueNotifyingHost (jlimit (0.0f, 1.0f, prm->getValue() + step)); prm->endChangeGesture();
}

//==============================================================================
//  Vumètres, déclin, CLEAR
//==============================================================================
Meters::Meters (LascauxEditor& e) : ed (e) {}

Rectangle<float> Meters::clearRect() const  { const float s = ed.sc(); return { 126 * s, 250 * s, 48 * s, 50 * s }; }
Rectangle<float> Meters::freezeRect() const { const float s = ed.sc(); return { 75 * s, 250 * s, 48 * s, 50 * s }; }

void Meters::tick()
{
    const double t = nowS();
    auto upd = [&] (float& lv, float& hd, double& ht, std::atomic<float>& src)
    {
        const float db = gainToDb (nhTakeLevel (src));
        lv = db > lv ? db : jmax (db, lv - 0.75f);
        if (db >= hd || t - ht > 1.5) { hd = db; ht = t; }
    };
    for (int c = 0; c < 2; ++c) { upd (lvIn[c], hold[c], holdT[c], ed.proc.inPeak[c]); upd (lvOut[c], hold[3 + c], holdT[3 + c], ed.proc.outPeak[c]); }
    upd (lvWet, hold[2], holdT[2], ed.proc.wetPeak);
    clearFlash *= 0.8f;
    const float fz = ed.proc.freezeActive.load() ? 1.0f : 0.0f;
    freezeGlow += (fz - freezeGlow) * 0.35f;
    ed.askRepaint (getBoundsInParent());
}

void Meters::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    auto& P = ed.proc;
    paintPanel (g, r, s, Colour (0xff0b0e12), Colour (0xff090b0f));
    const auto tf = ed.font (2, 7.6f * s).withExtraKerningFactor (0.18f);
    title (g, tf, "IN", Rectangle<float> (3 * s, 8 * s, 26 * s, 10 * s), Justification::centred);
    title (g, tf, "WET", Rectangle<float> (21 * s, 8 * s, 23 * s, 10 * s), Justification::centred);
    title (g, tf, "OUT", Rectangle<float> (38 * s, 8 * s, 26 * s, 10 * s), Justification::centred);
    const float top = 22 * s, h = 206 * s;
    auto yDb = [&] (float db) { return top + jlimit (0.0f, 1.0f, -db / 60.0f) * h; };
    auto bar = [&] (float x, float lv, float hd, int kind)
    {
        const auto br = Rectangle<float> (x * s, top, 7.0f * s, h);
        g.setColour (col::face); g.fillRoundedRectangle (br, 1.5f * s);
        g.setColour (Colour (0xff1d232c)); g.drawRoundedRectangle (br, 1.5f * s, 1.0f);
        if (lv > -60.0f)
        {
            auto fill = br.withTop (yDb (lv)).reduced (1.0f, 0.0f).withTrimmedBottom (1.0f);
            if (kind == 1) g.setGradientFill (ColourGradient (col::accentHi, 0, top, Colour (0xff3a2a66), 0, top + h, false));
            else if (kind == 2) g.setGradientFill (ColourGradient (Colour (0xffc9d3df), 0, top, Colour (0xff4a525d), 0, top + h, false));
            else
            {
                ColourGradient cg (Colour (0xffff4b4e), 0, top, Colour (0xff2f6f6a), 0, top + h, false);
                cg.addColour (0.1, col::amber); cg.addColour (0.3, col::green);
                g.setGradientFill (cg);
            }
            g.fillRect (fill);
        }
        g.setColour (Colours::white.withAlpha (0.8f));
        if (hd > -60.0f) g.fillRect (Rectangle<float> (x * s + 1.0f, yDb (hd) - 0.5f * s, 7.0f * s - 2.0f, 1.2f * s));
    };
    bar (8, lvIn[0], hold[0], 0); bar (16.5f, lvIn[1], hold[1], 0);
    bar (29, lvWet, hold[2], 1);
    bar (43, lvOut[0], hold[3], 2); bar (51.5f, lvOut[1], hold[4], 2);
    g.setFont (ed.font (0, 6.4f * s));
    g.setColour (col::label);
    for (int db : { 0, -12, -24, -36, -48, -60 })
        g.drawText (String (db), Rectangle<float> (58 * s, yDb ((float) db) - 5 * s, 13 * s, 10 * s), Justification::centredRight, false);
    g.setFont (ed.font (3, 8.0f * s));
    g.setColour (col::text);
    auto pk = [] (float a, float b) { const float m = jmax (a, b); return m <= -60.0f ? String ("-inf") : (m > 0.05f ? "+" : "") + String (m, 1); };
    g.drawText (pk (hold[0], hold[1]), Rectangle<float> (3 * s, top + h + 4 * s, 26 * s, 11 * s), Justification::centred, false);
    g.drawText (pk (hold[3], hold[4]), Rectangle<float> (36 * s, top + h + 4 * s, 26 * s, 11 * s), Justification::centred, false);

    // déclin
    const auto c = P.currentControls();
    const int mode = (int) P.pMode->load();
    const auto& S = vm::spec (mode);
    const double mean = vm::meanLineSeconds (mode, c.size);
    const double rtMid = S.nonlin ? jlimit (0.03, 1.6, c.decay * 0.35) : vm::rt60At (1000.0, mode, c, mean);
    title (g, tf, S.nonlin ? "GATE" : "DECAY", Rectangle<float> (75 * s, 8 * s, 60 * s, 10 * s));
    g.setFont (ed.font (3, 19.0f * s));
    g.setColour (col::text);
    g.drawText (rtMid < 1.0 ? String ((int) std::round (rtMid * 1000.0)) : String (rtMid, rtMid < 10.0 ? 2 : 1), Rectangle<float> (75 * s, 18 * s, 78 * s, 24 * s), Justification::centredRight, false);
    g.setFont (ed.font (1, 7.2f * s));
    g.setColour (col::dim);
    g.drawText (rtMid < 1.0 ? "ms" : "s", Rectangle<float> (155 * s, 25 * s, 20 * s, 12 * s), Justification::centredLeft, false);
    g.setFont (ed.font (1, 7.6f * s));
    g.drawText (S.nonlin ? String ("GATE LENGTH") : String ("RT60") + dot + "1 kHz", Rectangle<float> (75 * s, 44 * s, 99 * s, 11 * s), Justification::centredRight, false);
    g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (62 * s), 75 * s, 174 * s);

    auto row = [&] (float y, const String& k, const String& v, Colour cc)
    {
        g.setFont (ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f));
        g.setColour (col::dim);
        g.drawText (k, Rectangle<float> (75 * s, y * s, 99 * s, 9 * s), Justification::centredLeft, false);
        g.setFont (ed.font (3, 12.0f * s));
        g.setColour (cc);
        g.drawText (v, Rectangle<float> (75 * s, (y + 8) * s, 99 * s, 15 * s), Justification::centredRight, false);
    };
    const double meas = ed.screen.measuredRt60;
    row (68, "MEASURED RT60", S.nonlin ? String ("GATED") : meas > 0.0 ? secStr (meas) : String ("..."), ed.ink());
    row (96, "BASS" + dot + "150 Hz", secStr (vm::rt60At (150.0, mode, c, mean)), col::text);
    row (124, "TREBLE" + dot + "8 kHz", secStr (vm::rt60At (8000.0, mode, c, mean)), col::text);
    // pré-délai
    {
        const float pre = P.syncedPreMs.load();
        const int si = (int) P.pSync->load();
        g.setFont (ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f));
        g.setColour (col::dim);
        g.drawText ("PREDELAY", Rectangle<float> (75 * s, 156 * s, 99 * s, 9 * s), Justification::centredLeft, false);
        if (si > 0)
        {
            g.setColour (ed.ink());
            g.drawText ("SYNC " + LascauxProcessor::syncNames()[si], Rectangle<float> (75 * s, 156 * s, 99 * s, 9 * s), Justification::centredRight, false);
        }
        const auto br = Rectangle<float> (75 * s, 168 * s, 99 * s, 6 * s);
        g.setColour (col::face); g.fillRoundedRectangle (br, 3 * s);
        g.setColour (Colour (0xff1d232c)); g.drawRoundedRectangle (br, 3 * s, 1.0f);
        const float w = br.getWidth() * jlimit (0.0f, 1.0f, std::sqrt (pre / 500.0f));
        if (w > 0.5f) { g.setColour (col::accent); g.fillRoundedRectangle (br.withWidth (w), 3 * s); }
        g.setFont (ed.font (3, 9.0f * s));
        g.setColour (col::text);
        g.drawText (pre < 10.0f ? String (pre, 1) + " ms" : String ((int) std::round (pre)) + " ms", Rectangle<float> (75 * s, 177 * s, 99 * s, 12 * s), Justification::centredRight, false);
    }
    g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (198 * s), 75 * s, 174 * s);
    // sortie
    {
        const float wd = P.pWidth->load();
        g.setFont (ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f));
        g.setColour (col::dim);
        g.drawText ("OUTPUT", Rectangle<float> (75 * s, 204 * s, 99 * s, 9 * s), Justification::centredLeft, false);
        g.setFont (ed.font (1, 9.4f * s));
        g.setColour (col::text);
        g.drawText (wd < 0.5f ? String ("MONO") : "STEREO " + String ((int) std::round (wd)) + " %", Rectangle<float> (75 * s, 214 * s, 99 * s, 14 * s), Justification::centredRight, false);
        if (P.pDuck->load() > 0.05f)
        {
            const float gr = P.duckGr.load();
            g.setFont (ed.font (2, 6.4f * s).withExtraKerningFactor (0.14f));
            g.setColour (col::dim);
            g.drawText ("DUCK", Rectangle<float> (75 * s, 230 * s, 40 * s, 10 * s), Justification::centredLeft, false);
            const auto br = Rectangle<float> (100 * s, 233 * s, 40 * s, 4 * s);
            g.setColour (col::face); g.fillRoundedRectangle (br, 2 * s);
            const float w = br.getWidth() * jlimit (0.0f, 1.0f, gr / 24.0f);
            if (w > 0.5f) { g.setColour (col::amber); g.fillRoundedRectangle (br.withWidth (w), 2 * s); }
            g.setFont (ed.font (3, 7.4f * s));
            g.setColour (col::text);
            g.drawText ("-" + String (gr, 1), Rectangle<float> (140 * s, 229 * s, 34 * s, 11 * s), Justification::centredRight, false);
        }
    }
    // FREEZE (queue tenue) et CLEAR (queue effacée)
    {
        const bool nl = S.nonlin;
        const auto fr = freezeRect();
        g.setColour (col::segBg); g.fillRoundedRectangle (fr, 6 * s);
        if (freezeGlow > 0.02f)
        {
            g.setColour (col::cool.withAlpha (0.20f * freezeGlow * ed.glow())); g.fillRoundedRectangle (fr.expanded (3 * s), 8 * s);
            g.setColour (Colour (0xff0f1a2a).interpolatedWith (col::cool.withAlpha (0.35f), freezeGlow * 0.35f)); g.fillRoundedRectangle (fr, 6 * s);
        }
        g.setColour (freezeGlow > 0.5f ? col::cool : col::segBorder);
        g.drawRoundedRectangle (fr.reduced (0.5f), 6 * s, 1.0f);
        g.setFont (ed.font (2, 9.0f * s).withExtraKerningFactor (0.16f));
        g.setColour (nl ? col::label : (freezeGlow > 0.5f ? Colours::white : col::text));
        g.drawText ("FREEZE", fr.withTrimmedBottom (14 * s).withTrimmedTop (6 * s), Justification::centred, false);
        g.setFont (ed.font (2, 5.6f * s).withExtraKerningFactor (0.14f));
        g.setColour (freezeGlow > 0.5f ? col::cool : col::label);
        g.drawText (nl ? "N/A" : freezeGlow > 0.5f ? "HOLDING" : "HOLD TAIL", fr.withTrimmedTop (34 * s).withTrimmedBottom (7 * s), Justification::centred, false);

        const auto tr = clearRect();
        g.setColour (col::segBg); g.fillRoundedRectangle (tr, 6 * s);
        if (clearFlash > 0.02f)
        {
            g.setColour (col::accent.withAlpha (0.18f * clearFlash * ed.glow())); g.fillRoundedRectangle (tr.expanded (3 * s), 8 * s);
            g.setColour (col::chipOn.interpolatedWith (col::accent.withAlpha (0.4f), clearFlash * 0.4f)); g.fillRoundedRectangle (tr, 6 * s);
        }
        g.setColour (clearFlash > 0.02f ? col::accent : col::segBorder);
        g.drawRoundedRectangle (tr.reduced (0.5f), 6 * s, 1.0f);
        g.setFont (ed.font (2, 9.0f * s).withExtraKerningFactor (0.16f));
        g.setColour (col::text);
        g.drawText ("CLEAR", tr.withTrimmedBottom (14 * s).withTrimmedTop (6 * s), Justification::centred, false);
        g.setFont (ed.font (2, 5.6f * s).withExtraKerningFactor (0.14f));
        g.setColour (col::label);
        g.drawText ("REVERB TAIL", tr.withTrimmedTop (34 * s).withTrimmedBottom (7 * s), Justification::centred, false);
    }
}

void Meters::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (freezeRect().contains (e.position)) { ed.showParamMidiMenu (ed.proc.apvts.getParameter ("freeze"), "Freeze"); return; }
        ed.showMainMenu(); return;
    }
    if (clearRect().contains (e.position)) { clearFlash = 1.0f; ed.requestClear(); }
    if (freezeRect().contains (e.position))
    {
        if (vm::spec ((int) ed.proc.pMode->load()).nonlin) { ed.showStatus ("FREEZE  N/A IN NONLIN MODES"); return; }
        ed.toggleParam ("freeze");
        ed.showStatus (ed.proc.pFreeze->load() > 0.5f ? "FREEZE  ON" : "FREEZE  OFF");
    }
}

//==============================================================================
//  Fenêtre
//==============================================================================
LascauxEditor::LascauxEditor (LascauxProcessor& p)
    : AudioProcessorEditor (p), proc (p), modes (*this), screen (*this), meters (*this),
      decayKnob (*this, "DECAY"), mixKnob (*this, "MIX"), widthKnob (*this, "WIDTH"), preKnob (*this, "PREDELAY"), sizeKnob (*this, "SIZE"),
      attackKnob (*this, "ATTACK"), earlyKnob (*this, "EARLY DIFF"), lateKnob (*this, "LATE DIFF"), rateKnob (*this, "MOD RATE"),
      depthKnob (*this, "MOD DEPTH"), loKnob (*this, "LOW CUT"), hiKnob (*this, "HIGH CUT"), duckKnob (*this, "DUCK")
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    mono       = Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    menuLnf.f = fonts;
    logo = Drawable::createFromImageData (BinaryData::NineHandsLogoWhite_svg, BinaryData::NineHandsLogoWhite_svgSize);

    setOpaque (true);
    addAndMakeVisible (modes);
    addAndMakeVisible (screen);
    addAndMakeVisible (meters);
    auto& ap = proc.apvts;
    auto pct = [] (float v) { return String ((int) std::round (v)) + " %"; };
    decayKnob.attach (ap.getParameter ("decay"), false);      decayKnob.format = [] (float v) { return secStr (v); };
    mixKnob.attach (ap.getParameter ("mix"), false);          mixKnob.format = pct;
    widthKnob.attach (ap.getParameter ("width"), false);      widthKnob.format = pct;
    preKnob.attach (ap.getParameter ("predelay"), false);
    preKnob.format = [this] (float v)
    {
        const int si = (int) proc.pSync->load();
        if (si > 0) return LascauxProcessor::syncNames()[si] + "  " + String ((int) std::round (proc.syncedPreMs.load())) + " ms";
        return v < 10.0f ? String (v, 1) + " ms" : String ((int) std::round (v)) + " ms";
    };
    duckKnob.attach (ap.getParameter ("duck"), false);        duckKnob.format = [] (float v) { return v < 0.05f ? String ("OFF") : "-" + String (v, 1) + " dB"; };
    sizeKnob.attach (ap.getParameter ("size"), false);        sizeKnob.format = pct;
    attackKnob.attach (ap.getParameter ("attack"), false);    attackKnob.format = pct;
    earlyKnob.attach (ap.getParameter ("earlydiff"), false);  earlyKnob.format = pct;
    lateKnob.attach (ap.getParameter ("latediff"), false);    lateKnob.format = pct;
    rateKnob.attach (ap.getParameter ("modrate"), false);     rateKnob.format = [] (float v) { return String (v, v < 0.1f ? 3 : 2) + " Hz"; };
    depthKnob.attach (ap.getParameter ("moddepth"), false);   depthKnob.format = pct;
    loKnob.attach (ap.getParameter ("lowcut"), false);        loKnob.format = [] (float v) { return v <= 10.05f ? String ("OFF") : hzStr (v); };
    hiKnob.attach (ap.getParameter ("highcut"), false);       hiKnob.format = [] (float v) { return v >= 19900.0f ? String ("OFF") : hzStr (v); };
    for (auto* k : { &decayKnob, &mixKnob, &widthKnob, &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &rateKnob, &depthKnob, &loKnob, &hiKnob, &duckKnob })
        addAndMakeVisible (k);
    addAndMakeVisible (pills);

    setResizable (true, true);
    setResizeLimits (kW, kH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    setScaleIndex (nhsize::openIndex ("Lascaux", proc.uiSizeIdx.load(), 3));   // taille de l'instance, sinon taille par défaut choisie

    for (auto* prm : proc.getParameters()) lastVals.push_back (prm->getValue());
    powerGlow = proc.pPower->load() > 0.5f ? 1.0f : 0.0f;
    modes.followCurrent();
    startTimerHz (30);
}

LascauxEditor::~LascauxEditor() { stopTimer(); PopupMenu::dismissAllActiveMenus(); hostLock.detach(); }

Font LascauxEditor::font (int w, float h) const
{
    if (w == 3) return fnt (mono, h);
    return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h);
}

Colour LascauxEditor::ink() const
{
    const int c = (int) proc.pColor->load();
    return c == 0 ? col::ink70s : c == 1 ? col::ink80s : col::inkNow;
}

int LascauxEditor::scaleWidth (int idx)
{
    static const int ws[3] = { kW, 1200, 1600 };
    return ws[jlimit (0, 2, idx)];
}

void LascauxEditor::setScaleIndex (int idx)
{
    const int w = scaleWidth (idx);
    setSize (w, w * kH / kW);
}

void LascauxEditor::resized()
{
    const float s = sc();
    auto R = [s] (float x, float y, float w, float h) { return Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt(); };
    modes.setBounds (R (10, 47, 188, 310));
    screen.setBounds (R (206, 47, 554, 310));
    meters.setBounds (R (768, 47, 182, 310));
    decayKnob.setBounds (R (37, 392, 100, 112));
    mixKnob.setBounds (R (771, 418, 62, 72));
    duckKnob.setBounds (R (828, 418, 62, 72));
    widthKnob.setBounds (R (885, 418, 62, 72));
    int i = 0;
    for (auto* k : { &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &rateKnob, &depthKnob, &loKnob, &hiKnob })
    { k->ringScale = 0.78f; k->setBounds (R (188.0f + 63.4f * (float) i++, 418, 62, 72)); }
    decayKnob.ringScale = 0.88f; mixKnob.ringScale = 0.78f; widthKnob.ringScale = 0.78f; duckKnob.ringScale = 0.78f;
    pills.setBounds (getLocalBounds());
    pills.toFront (false);
    screen.invalidate();
    hostLock.setMinimumSize (kW, kH);
}

//------------------------------------------------------------------ zones de la façade
Rectangle<float> LascauxEditor::pill() const     { const float s = sc(); return Rectangle<float> (236 * s, 24 * s).withCentre ({ 480 * s, 23 * s }); }
Rectangle<float> LascauxEditor::pillPrev() const { const auto p = pill(); return p.withWidth (p.getHeight() * 0.9f); }
Rectangle<float> LascauxEditor::pillNext() const { const auto p = pill(); return p.withTrimmedLeft (p.getWidth() - p.getHeight() * 0.9f); }
Rectangle<float> LascauxEditor::powerRect() const { const float s = sc(); return Rectangle<float> (24 * s, 24 * s).withCentre ({ 930 * s, 23 * s }); }
Rectangle<float> LascauxEditor::outChip (int i) const
{
    const float s = sc();
    return { (780.0f + 53.0f * (float) i) * s, 496.0f * s, 50.0f * s, 19.0f * s };
}
Rectangle<float> LascauxEditor::colorChip (int i) const
{
    const float s = sc();
    return { (196.0f + 58.0f * (float) i) * s, 388.0f * s, 54.0f * s, 19.0f * s };
}

void LascauxEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    const float s = sc();
    g.fillAll (col::bg);
    paintFacade (g, getLocalBounds().toFloat());

    // en-tête
    if (auto* lg = logo.get())
        lg->drawWithin (g, Rectangle<float> (18 * s, 17 * s, 132 * s, 12 * s), RectanglePlacement::xLeft | RectanglePlacement::yMid, 0.92f);
    g.setColour (col::text.withAlpha (0.18f));
    g.fillRect (Rectangle<float> (162 * s, 14 * s, 1.0f, 18 * s));
    g.setColour (col::text);
    g.setFont (font (2, 18 * s));
    g.drawText ("Lascaux", Rectangle<float> (174 * s, 12 * s, 100 * s, 22 * s), Justification::centredLeft, false);
    g.setColour (col::dim);
    g.setFont (font (1, 8.0f * s).withExtraKerningFactor (0.2f));
    g.drawText ("LEGENDARY REVERBS", Rectangle<float> (256 * s, 15 * s, 130 * s, 18 * s), Justification::centredLeft, false);

    // pastille presets / ligne d'état
    {
        const auto p = pill();
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (p.translated (0, 1.0f), p.getHeight() * 0.5f);
        g.setColour (col::pillBorder.darker (0.3f));
        g.fillRoundedRectangle (p.expanded (1.0f), p.getHeight() * 0.5f + 1.0f);
        g.setColour (col::face);
        g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        g.setColour (col::pillBorder);
        g.drawRoundedRectangle (p.reduced (0.5f), p.getHeight() * 0.5f, 1.0f);
        g.setFont (font (1, 12.0f * s));
        for (int side = 0; side < 2; ++side)
        {
            const auto r = side == 0 ? pillPrev() : pillNext();
            const bool hl = hoverZone == (side == 0 ? 1 : 2);
            Path t;
            const float cx = r.getCentreX() + (side == 0 ? 2.0f : -2.0f) * s, cy = r.getCentreY(), h = 5.5f * 0.548f * s * 1.75f;
            if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
            else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
            g.setColour (hl ? Colours::white : col::text.withAlpha (0.6f));
            g.fillPath (t);
        }
        if (statusAlpha > 0.0f)                                // la ligne d'état remplace le nom entre les flèches, toujours affichées
        {
            g.setColour (col::accentHi);
            nhstatus::draw (g, status, p.reduced (p.getHeight() * 0.95f, 0), Justification::centred);   // chiffres à chasse fixe
        }
        else
        {
            g.setColour (col::text);
            g.drawFittedText (proc.presetName + (proc.presetDirty.load() ? " *" : ""), p.reduced (p.getHeight() * 0.95f, 0).toNearestInt(), Justification::centred, 1, 0.8f);
        }
    }

    // fréquence d'échantillonnage + latence
    {
        const double fsr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        const String t = String (fsr / 1000.0, 1) + " kHz" + dot + "ZERO LATENCY";
        const auto f = font (1, 7.6f * s).withExtraKerningFactor (0.2f);
        g.setFont (f);
        g.setColour (col::dim);
        g.drawText (t, Rectangle<float> (600 * s, 15 * s, 300 * s, 16 * s), Justification::centredRight, false);
    }

    // interrupteur général
    {
        const auto r = powerRect();
        if (powerGlow > 0.01f)
        {
            ColourGradient halo (col::accent.withAlpha (0.35f * glow() * powerGlow), r.getCentreX(), r.getCentreY(), col::accent.withAlpha (0.0f), r.getCentreX() + r.getWidth(), r.getCentreY(), true);
            g.setGradientFill (halo);
            g.fillEllipse (r.expanded (r.getWidth() * 0.5f));
        }
        g.setColour (Colour (0xff161b22)); g.fillEllipse (r);
        g.setColour (col::pillBorder); g.drawEllipse (r.reduced (0.5f), 1.0f);
        NhMenu::drawIco (g, NhMenu::icoBypass, r.reduced (5.5f * s), col::accent.interpolatedWith (col::dim.withAlpha (0.6f), 1.0f - powerGlow));
    }

    // panneaux du bas
    paintPanel (g, Rectangle<float> (10 * s, 365 * s, 165 * s, 165 * s), s);
    paintPanel (g, Rectangle<float> (183 * s, 365 * s, 577 * s, 165 * s), s);
    paintPanel (g, Rectangle<float> (768 * s, 365 * s, 182 * s, 165 * s), s);
    g.setFont (font (2, 8.0f * s).withExtraKerningFactor (0.2f));
    g.setColour (col::dim);
    g.drawText ("SPACE", Rectangle<float> (22 * s, 372 * s, 100 * s, 12 * s), Justification::centredLeft, false);
    g.drawText ("REVERB", Rectangle<float> (196 * s, 372 * s, 100 * s, 12 * s), Justification::centredLeft, false);
    g.drawText ("OUTPUT", Rectangle<float> (780 * s, 372 * s, 100 * s, 12 * s), Justification::centredLeft, false);

    // couleurs d'époque
    const int cl = (int) proc.pColor->load();
    for (int i = 0; i < 3; ++i) paintChip (g, colorChip (i), vm::colorName (i), cl == i, s, font (1, 10.0f * s), glow());
    {
        static const char* hints[3] = { "Core at ~24 kHz, 10 kHz bandwidth, coarse modulation, 11-bit gain-ranged maths: the first digital reverbs",
                                        "Full bandwidth, dark and noisy modulation, linear interpolation, 13-bit: the grain of the 80s machines",
                                        "Full bandwidth, double precision, lossless allpass interpolation, clean modulation: the most transparent" };
        const auto last = colorChip (2);
        const auto hr = Rectangle<float> (last.getRight() + 12 * s, 384 * s, 748 * s - last.getRight() - 12 * s, 28 * s);
        g.setFont (font (0, 8.2f * s));
        g.setColour (col::dim);
        g.drawFittedText (hints[jlimit (0, 2, cl)], hr.toNearestInt(), Justification::centredLeft, 2, 0.9f);
    }

    // sortie : verrou du mix, 100 % wet, mono
    const String outT[3] = { "MIX LOCK", "WET ONLY", "MONO" };
    const bool outOn[3] = { proc.mixLock.load(), proc.pMix->load() >= 99.95f, proc.pWidth->load() < 0.5f };
    for (int i = 0; i < 3; ++i) paintChip (g, outChip (i), outT[i], outOn[i], s, font (1, 7.6f * s).withExtraKerningFactor (0.04f), glow());
}

void LascauxEditor::mouseMove (const MouseEvent& e)
{
    const int z = pillPrev().contains (e.position) ? 1 : pillNext().contains (e.position) ? 2 : 0;
    if (z != hoverZone) { hoverZone = z; repaint (pill().expanded (4).toNearestInt()); }
}

bool LascauxEditor::toggleParam (const char* id)
{
    auto* p = proc.apvts.getParameter (id);
    const bool on = p->getValue() < 0.5f;
    p->beginChangeGesture(); p->setValueNotifyingHost (on ? 1.0f : 0.0f); p->endChangeGesture();
    return on;
}

void LascauxEditor::selectMode (int m)
{
    proc.setParam ("mode", (float) m);
    proc.presetDirty = true;
    screen.invalidate();
    modes.followCurrent();
    repaint();
}

void LascauxEditor::requestClear()
{
    proc.clearRequest = true;
    showStatus ("REVERB TAIL CLEARED");
}

void LascauxEditor::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (e.mods.isPopupMenu())
    {
        for (int i = 0; i < 3; ++i) if (colorChip (i).contains (p)) { showColorMenu(); return; }
        if (outChip (1).contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("mix"), "Mix"); return; }
        if (outChip (2).contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("width"), "Width"); return; }
        if (powerRect().contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("power"), "Power"); return; }
        showMainMenu();
        return;
    }
    if (pill().contains (p))
    {
        statusTime = -10.0;                                    // la ligne d'état ne bloque pas les clics
        if (pillPrev().contains (p)) prevNextPreset (-1);
        else if (pillNext().contains (p)) prevNextPreset (1);
        else
        {
            PopupMenu m; m.setLookAndFeel (&menuLnf);
            NhMenu::addHeader (m, fonts, NhMenu::icoPreset, col::accent, "Presets", proc.presetName);
            const auto& fp = LascauxProcessor::factoryPresets();
            for (int i = 0; i < (int) fp.size(); ++i)
                m.addItem (i + 1, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
            m.addSeparator();
            m.addItem (900, "Save Preset...");
            m.addItem (901, "Load Preset...");
            m.showMenuAsync (NineHandsWindow::centredOn (m, menuLnf, localAreaToGlobal (pill().toNearestInt())), [this, alive = Component::SafePointer<Component> (this)] (int r)
            {
                if (alive == nullptr) return;
                if (r >= 1 && r < 900) proc.loadFactoryPreset (r - 1);
                else if (r == 900) savePreset();
                else if (r == 901) loadPreset();
                screen.invalidate(); modes.followCurrent();
                repaint();
            });
        }
        return;
    }
    if (powerRect().contains (p)) { toggleParam ("power"); return; }
    for (int i = 0; i < 3; ++i)
        if (colorChip (i).contains (p)) { proc.setParam ("color", (float) i); proc.presetDirty = true; screen.invalidate(); repaint(); return; }
    if (outChip (0).contains (p))
    {
        proc.mixLock = ! proc.mixLock.load();
        showStatus (proc.mixLock.load() ? "MIX LOCK  ON" : "MIX LOCK  OFF");
        repaint(); return;
    }
    if (outChip (1).contains (p))
    {
        const float mx = proc.pMix->load();
        if (mx >= 99.95f) proc.setParam ("mix", wetRestore < 99.0f ? wetRestore : 35.0f);
        else { wetRestore = mx; proc.setParam ("mix", 100.0f); }
        repaint(); return;
    }
    if (outChip (2).contains (p))
    {
        const float wd = proc.pWidth->load();
        if (wd < 0.5f) proc.setParam ("width", widthRestore > 1.0f ? widthRestore : 100.0f);
        else { widthRestore = wd; proc.setParam ("width", 0.0f); }
        repaint(); return;
    }
}

void LascauxEditor::prevNextPreset (int dir)
{
    const int n = (int) LascauxProcessor::factoryPresets().size();
    const int cur = proc.currentPreset.load();
    proc.loadFactoryPreset (((cur < 0 ? 0 : cur) + dir + n) % n);
    screen.invalidate(); modes.followCurrent();
    repaint();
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
        f = NineHandsSettings::withExtension (f, "lascaux");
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
        screen.invalidate(); modes.followCurrent();
        repaint();
    });
}

void LascauxEditor::showStatus (const String& s) { status = s; statusTime = nowS(); }

//------------------------------------------------------------------ menus (toujours ouverts là où on clique)
PopupMenu::Options LascauxEditor::menuAt() const { return PopupMenu::Options().withMousePosition(); }

void LascauxEditor::showParamMidiMenu (RangedAudioParameter* p, const String& ttl)
{
    if (p == nullptr) return;
    const int pi = proc.paramIndexOf (p->paramID);
    if (pi < 0) return;
    const int cc = proc.ccForParam (pi);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    NhMenu::addHeader (m, fonts, NhMenu::icoMidi, col::accent, ttl, cc >= 0 ? "MIDI CC " + String (cc) : String ("No MIDI CC"));
    m.addItem (1, "MIDI Learn", true, proc.learnParam.load() == pi);
    if (cc >= 0) m.addItem (2, "Clear MIDI");
    if (proc.learnParam.load() >= 0) m.addItem (3, "Cancel MIDI Learn");
    const bool isPre = p->paramID == "predelay";
    if (isPre)
    {
        PopupMenu sync;
        const int cur = (int) proc.pSync->load();
        const auto& nm = LascauxProcessor::syncNames();
        for (int i = 0; i < nm.size(); ++i) sync.addItem (200 + i, i == 0 ? String ("Off (Milliseconds)") : nm[i], true, cur == i);
        m.addSeparator();
        m.addSubMenu ("Tempo Sync", sync, true, juce::Image(), cur > 0);
    }
    m.showMenuAsync (menuAt(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
        else if (r >= 200 && r < 220)
        {
            proc.setParam ("presync", (float) (r - 200));
            proc.presetDirty = true;
            showStatus (r == 200 ? String ("PREDELAY  MILLISECONDS") : "PREDELAY  SYNC " + LascauxProcessor::syncNames()[r - 200]);
        }
    });
}

void LascauxEditor::showModeMenu()
{
    const int pi = proc.paramIndexOf ("mode");
    const int cur = (int) proc.pMode->load();
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    NhMenu::addHeader (m, fonts, NhMenu::icoShape, col::accent, "Reverb Mode", String (vm::spec (cur).name) + dot + kInfo[cur].year);
    String fam;
    for (int k = 0; k < vm::numModes(); ++k)
    {
        if (fam != vm::spec (k).family) { fam = vm::spec (k).family; m.addSectionHeader (fam); }
        m.addItem (100 + k, String (vm::spec (k).name) + "   (" + kInfo[k].year + ")", true, cur == k);
    }
    m.addSeparator();
    PopupMenu midi;
    midi.addItem (1, "MIDI Learn" + (proc.ccForParam (pi) >= 0 ? "  (CC " + String (proc.ccForParam (pi)) + ")" : String()), true, proc.learnParam.load() == pi);
    if (proc.ccForParam (pi) >= 0) midi.addItem (2, "Clear MIDI");
    m.addSubMenu ("MIDI", midi);
    m.showMenuAsync (menuAt(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 100) selectMode (r - 100);
        else if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
    });
}

void LascauxEditor::showColorMenu()
{
    const int pi = proc.paramIndexOf ("color");
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    NhMenu::addHeader (m, fonts, NhMenu::icoShape, col::accent, "Era (Color)", vm::colorName ((int) proc.pColor->load()));
    for (int i = 0; i < 3; ++i) m.addItem (100 + i, vm::colorName (i), true, (int) proc.pColor->load() == i);
    m.addSeparator();
    PopupMenu midi;
    midi.addItem (1, "MIDI Learn" + (proc.ccForParam (pi) >= 0 ? "  (CC " + String (proc.ccForParam (pi)) + ")" : String()), true, proc.learnParam.load() == pi);
    if (proc.ccForParam (pi) >= 0) midi.addItem (2, "Clear MIDI");
    m.addSubMenu ("MIDI", midi);
    m.showMenuAsync (menuAt(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 100) { proc.setParam ("color", (float) (r - 100)); proc.presetDirty = true; }
        else if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        screen.invalidate(); repaint();
    });
}

void LascauxEditor::showMainMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    NhMenu::addHeader (m, fonts, NhMenu::icoAnalyzer, col::accent, "Lascaux", "Legendary Reverbs");
    PopupMenu pres, md, cl, midi, size, gl;
    const auto& fp = LascauxProcessor::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) pres.addItem (1 + i, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
    pres.addSeparator();
    pres.addItem (90, "Save Preset...");
    pres.addItem (91, "Load Preset...");
    String fam;
    for (int k = 0; k < vm::numModes(); ++k)
    {
        if (fam != vm::spec (k).family) { fam = vm::spec (k).family; md.addSectionHeader (fam); }
        md.addItem (300 + k, vm::spec (k).name, true, (int) proc.pMode->load() == k);
    }
    for (int i = 0; i < 3; ++i) cl.addItem (120 + i, vm::colorName (i), true, (int) proc.pColor->load() == i);
    midi.addItem (160, "Right-Click A Knob Or Button To Learn", false, false);
    if (proc.learnParam.load() >= 0) midi.addItem (161, "Cancel MIDI Learn");
    midi.addItem (162, "Clear All MIDI");
    static const char* sz[3] = { "60 %", "75 %", "100 %" };
    const int defSz = nhsize::defaultIndex ("Lascaux", 3);
    const int cur = nhsize::openIndex ("Lascaux", proc.uiSizeIdx.load(), 3);
    PopupMenu defSizes;
    for (int i = 0; i < 3; ++i)
    {
        size.addItem (170 + i, String (sz[i]) + (i == defSz ? "  (Default)" : ""), true, cur == i);
        defSizes.addItem (nhsize::idDefault + i, sz[i], true, i == defSz);
    }
    size.addSeparator();
    size.addSubMenu ("Default Size", defSizes);     // taille des nouvelles fenêtres, commune à toutes les instances
    for (int i = 0; i < 4; ++i) gl.addItem (180 + i, String ((i + 1) * 25) + " %", true, proc.glowIdx.load() == i);
    m.addSubMenu ("Presets", pres);
    m.addSubMenu ("Reverb Mode", md);
    m.addSubMenu ("Era (Color)", cl);
    m.addItem (140, "Mix Lock (Presets Keep The Mix)", true, proc.mixLock.load());
    m.addItem (141, "Clear Reverb Tail");
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSubMenu ("Plugin Size", size);
    m.addSubMenu ("Glow Intensity", gl);
    m.showMenuAsync (menuAt(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 1 && r < 90) proc.loadFactoryPreset (r - 1);
        else if (r == 90) savePreset();
        else if (r == 91) loadPreset();
        else if (r >= 300 && r < 300 + vm::numModes()) selectMode (r - 300);
        else if (r >= 120 && r < 123) { proc.setParam ("color", (float) (r - 120)); proc.presetDirty = true; }
        else if (r == 140) { proc.mixLock = ! proc.mixLock.load(); showStatus (proc.mixLock.load() ? "MIX LOCK  ON" : "MIX LOCK  OFF"); }
        else if (r == 141) requestClear();
        else if (r == 161) proc.learnParam = -1;
        else if (r == 162) { for (auto& x : proc.ccMap) x = -1; proc.learnParam = -1; }
        else if (r >= 170 && r < 173) { proc.uiSizeIdx = r - 170; setScaleIndex (r - 170); }
        else if (r >= nhsize::idDefault && r < nhsize::idDefault + 3) { nhsize::setDefaultIndex ("Lascaux", r - nhsize::idDefault); proc.uiSizeIdx = -1; setScaleIndex (r - nhsize::idDefault); }
        else if (r >= 180 && r < 184) proc.glowIdx = r - 180;
        screen.invalidate(); modes.followCurrent();
        repaint(); modes.repaint(); meters.repaint();
    });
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
        if (handle != nullptr && ! hostLock.isAttachedTo (handle))
        {
            Component::SafePointer<Component> top (&peer->getComponent());
            hostLock.attach (handle, [top] { return top != nullptr ? top->getWidth() : 0; });
            hostLock.setMinimumSize (kW, kH);
            hostLock.setMaximumSize (kMaxW, kMaxH);
            hostLock.enforceNow();
        }
        if (getWidth() < kW - 2) hostLock.enforceNow();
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
    sizeKeeper.tick (*this, getWidth(), [this] { return scaleWidth (nhsize::openIndex ("Lascaux", proc.uiSizeIdx.load(), 3)); }, [this] (int) { setScaleIndex (nhsize::openIndex ("Lascaux", proc.uiSizeIdx.load(), 3)); });
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // changements de réglages (souris, automation, MIDI) -> ligne d'état
    auto& params = proc.getParameters();
    bool facade = false;
    const String nhStatus0 = status; const double nhStatusT0 = statusTime; const bool nhDirty0 = proc.presetDirty.load(); int nhChanged = 0;
    const int serial = proc.presetSerial.load(); const bool presetLoaded = serial != lastPresetSerial; lastPresetSerial = serial;
    for (int i = 0; i < params.size() && i < (int) lastVals.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - lastVals[(size_t) i]) > 1.0e-5f)
        {
            lastVals[(size_t) i] = v; ++nhChanged;
            auto* rp = dynamic_cast<RangedAudioParameter*> (params[i]);
            if (rp == nullptr) continue;
            const String id = rp->paramID;
            String txt = rp->getName (40).toUpperCase() + "  " + rp->getCurrentValueAsText();
            if (id == "mode") { const int m = (int) rp->convertFrom0to1 (v); txt = String (vm::spec (m).name).toUpperCase() + dot + kInfo[m].year; }
            if (id == "power") txt = v > 0.5f ? "LASCAUX ON" : "LASCAUX BYPASSED";
            showStatus (txt);
            screen.invalidate();
            if (id == "mode" || id == "color" || id == "width" || id == "mix") facade = true;
            if (id == "mode") modes.followCurrent();
            if (id != "power") proc.presetDirty = true;
        }
    }
    if (nhChanged > 2 || presetLoaded)   // changement de preset (flèches, menu, A / B, MIDI) : le nom du preset, pas un réglage, ni étoile « modifié »
    {
        proc.presetDirty = nhDirty0;
        if (nowS () - nhStatusT0 < 0.15) { status = nhStatus0; statusTime = nhStatusT0; }   // message voulu juste avant (A / B…)
        else statusTime = -10.0;
    }
    if (proc.glowIdx.load() != lastGlow) { lastGlow = proc.glowIdx.load(); facade = true; modes.repaint(); }
    if (facade) askRepaint (getLocalBounds());

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0) showStatus ("MIDI LEARN  " + proc.getParameters()[lp]->getName (40));
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + proc.getParameters()[pi]->getName (40));
    }

    const float na = t - statusTime < 2.5 && status.isNotEmpty() ? 1.0f : 0.0f;       // ligne d'état sans fondu ; ensuite le nom revient, jamais d'écran vide
    if (std::abs (na - statusAlpha) > 0.001f || (na > 0.0f && status != lastStatusDrawn)) { statusAlpha = na; lastStatusDrawn = status; askRepaint (pill().expanded (4).toNearestInt()); }
    const bool pw = proc.pPower->load() > 0.5f;
    const float pg = pw ? jmin (1.0f, powerGlow + 0.45f) : jmax (0.0f, powerGlow - 0.28f);
    if (std::abs (pg - powerGlow) > 0.001f) { powerGlow = pg; askRepaint (powerRect().expanded (powerRect().getWidth()).toNearestInt()); }

    screen.tick();
    meters.tick();
    for (auto* k : { &decayKnob, &mixKnob, &widthKnob, &preKnob, &sizeKnob, &attackKnob, &earlyKnob, &lateKnob, &rateKnob, &depthKnob, &loKnob, &hiKnob, &duckKnob }) k->tick();
    pills.update();
}
