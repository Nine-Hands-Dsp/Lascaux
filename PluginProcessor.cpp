#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
static constexpr double kPiD = 3.14159265358979323846;

static NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi, [] (float a, float b, float v) { return a * std::pow (b / a, v); },
                     [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }, nullptr };
}

static String hzText (float v)
{
    if (v >= 1000.0f) return String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz";
    return String ((int) std::round (v)) + " Hz";
}

const StringArray& LascauxProcessor::syncNames()
{
    static const StringArray n { "Off", "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4" };
    return n;
}

double LascauxProcessor::syncBeats (int idx)
{
    static const double b[] = { 0.0, 1.0 / 16, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0 };
    return b[jlimit (0, 10, idx)];
}

static String secText (float v)
{
    if (v < 1.0f) return String ((int) std::round (v * 1000.0f)) + " ms";
    return String (v, v < 10.0f ? 2 : 1) + " s";
}

AudioProcessorValueTreeState::ParameterLayout LascauxProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return String ((int) std::round (v)) + " %"; };
    auto add = [&] (std::unique_ptr<RangedAudioParameter> p) { l.add (std::move (p)); };
    using F = AudioParameterFloat; using A = AudioParameterFloatAttributes;

    StringArray modes; for (int i = 0; i < vm::numModes(); ++i) modes.add (vm::spec (i).name);

    add (std::make_unique<F> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 35.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "predelay", 1 }, "Predelay", NormalisableRange<float> (0.0f, 500.0f, 0.01f, 0.45f), 10.0f,
                              A().withStringFromValueFunction ([] (float v, int) { return String (v < 10.0f ? v : std::round (v), v < 10.0f ? 1 : 0) + " ms"; })));
    add (std::make_unique<F> (ParameterID { "decay", 1 }, "Decay", logRange (0.1f, 100.0f), 2.5f, A().withStringFromValueFunction ([] (float v, int) { return secText (v); })));
    add (std::make_unique<F> (ParameterID { "size", 1 }, "Size", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 50.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 50.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "earlydiff", 1 }, "Early Diffusion", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 70.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "latediff", 1 }, "Late Diffusion", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 70.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "modrate", 1 }, "Mod Rate", logRange (0.01f, 10.0f), 0.5f,
                              A().withStringFromValueFunction ([] (float v, int) { return String (v, v < 0.1f ? 3 : 2) + " Hz"; })));
    add (std::make_unique<F> (ParameterID { "moddepth", 1 }, "Mod Depth", NormalisableRange<float> (0.0f, 100.0f, 0.01f), 50.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<F> (ParameterID { "highcut", 1 }, "High Cut", logRange (200.0f, 20000.0f), 10000.0f,
                              A().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? String ("Off") : hzText (v); })));
    add (std::make_unique<F> (ParameterID { "lowcut", 1 }, "Low Cut", logRange (10.0f, 2000.0f), 40.0f,
                              A().withStringFromValueFunction ([] (float v, int) { return v <= 10.05f ? String ("Off") : hzText (v); })));
    add (std::make_unique<F> (ParameterID { "bassmult", 1 }, "Bass Mult", logRange (0.25f, 4.0f), 1.2f,
                              A().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + "x"; })));
    add (std::make_unique<F> (ParameterID { "bassxover", 1 }, "Bass Xover", logRange (100.0f, 2000.0f), 600.0f, A().withStringFromValueFunction ([] (float v, int) { return hzText (v); })));
    add (std::make_unique<F> (ParameterID { "highshelf", 1 }, "High Shelf", NormalisableRange<float> (-24.0f, 0.0f, 0.01f), -4.0f,
                              A().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    add (std::make_unique<F> (ParameterID { "highfreq", 1 }, "High Freq", logRange (1000.0f, 20000.0f), 5000.0f, A().withStringFromValueFunction ([] (float v, int) { return hzText (v); })));
    add (std::make_unique<F> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 150.0f, 0.01f), 100.0f, A().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", modes, 0));
    add (std::make_unique<AudioParameterChoice> (ParameterID { "color", 1 }, "Color", StringArray { "1970s", "1980s", "NOW" }, 1));
    add (std::make_unique<AudioParameterBool> (ParameterID { "power", 1 }, "Power", true));
    // 1.2.0 : DUCK (le wet s'efface sous le son direct), FREEZE (queue tenue), pré-délai calé sur le tempo
    add (std::make_unique<F> (ParameterID { "duck", 2 }, "Duck", NormalisableRange<float> (0.0f, 24.0f, 0.01f), 0.0f,
                              A().withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("Off") : "-" + String (v, 1) + " dB"; })));
    add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 2 }, "Freeze", false));
    add (std::make_unique<AudioParameterChoice> (ParameterID { "presync", 2 }, "Predelay Sync", syncNames(), 0));
    return l;
}

//==============================================================================
LascauxProcessor::LascauxProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LASCAUX", createLayout())
{
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pMix = P ("mix"); pPre = P ("predelay"); pDecay = P ("decay"); pSize = P ("size"); pAttack = P ("attack");
    pEarly = P ("earlydiff"); pLate = P ("latediff"); pRate = P ("modrate"); pDepth = P ("moddepth");
    pHiCut = P ("highcut"); pLoCut = P ("lowcut"); pBassMult = P ("bassmult"); pBassX = P ("bassxover");
    pHiShelf = P ("highshelf"); pHiFreq = P ("highfreq"); pWidth = P ("width"); pMode = P ("mode"); pColor = P ("color"); pPower = P ("power");
    pDuck = P ("duck"); pFreeze = P ("freeze"); pSync = P ("presync");
    for (int i = 0; i < 128; ++i) { ccMap[i] = -1; ccMin[i] = 127; ccMax[i] = 0; }
    for (int i = 0; i < kMaxParams; ++i) { pendingValue[i] = 0.0f; pendingSet[i] = false; }
    jassert (getParameters().size() <= kMaxParams);
    startTimerHz (60);
}

LascauxProcessor::~LascauxProcessor() { stopTimer(); }

bool LascauxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

double LascauxProcessor::getTailLengthSeconds() const
{
    if (pFreeze->load() > 0.5f) return 600.0;          // FREEZE : la queue tient (≈ 10 min)
    return (double) pDecay->load() * 1.6 + (double) pPre->load() * 0.001 + 0.5;
}

vm::Controls LascauxProcessor::currentControls() const
{
    vm::Controls c;
    c.decay = pDecay->load(); c.size = pSize->load() * 0.01; c.attack = pAttack->load() * 0.01;
    c.earlyDiff = pEarly->load() * 0.01; c.lateDiff = pLate->load() * 0.01;
    c.modRate = pRate->load(); c.modDepth = pDepth->load() * 0.01;
    c.bassMult = pBassMult->load(); c.bassXover = pBassX->load(); c.highShelf = pHiShelf->load(); c.highFreq = pHiFreq->load();
    return c;
}

void LascauxProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = jmax (64, samplesPerBlock);
    const int m = (int) pMode->load(), c = (int) pColor->load();
    for (auto& e : eng) { e.prepare (sr); e.configure (m, c); e.setControls (currentControls()); }
    active = 0; oldGain = 0.0; pendingMode = pendingColor = -1;
    preBuf.setSize (2, (int) (0.52 * sr) + maxBlock + 8); preBuf.clear(); prePos = 0;
    sPre = std::round (pPre->load() * 0.001 * sr); sMix = pMix->load() * 0.01; sWidth = pWidth->load() * 0.01;
    sLo = pLoCut->load(); sHi = pHiCut->load();
    sPow = pPower->load() > 0.5f ? 1.0 : 0.0; clearGain = 1.0; clearState = 0;
    duckEnv = 0.0; duckG = 1.0; bpm = 120.0;
    for (int ch = 0; ch < 2; ++ch) { loF[ch].reset(); hiF[ch].reset(); loF[ch].set (sLo, sr); hiF[ch].set (sHi, sr); }
}

//==============================================================================
void LascauxProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int numIn = jmin (2, getTotalNumInputChannels()), numOut = jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    if (n == 0 || numOut == 0) return;

    //-------------------------------------------------------------- MIDI : Learn + CC appris (file vers le thread de messages)
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isController()) continue;
        const int cc = msg.getControllerNumber(), v = msg.getControllerValue();
        const int lp = learnParam.load();
        if (lp >= 0)
        {
            for (auto& x : ccMap) if (x.load() == lp) x = -1;
            ccMap[cc] = lp; learnParam = -1; lastLearnedCc = cc;
            ccMin[cc] = v; ccMax[cc] = v;
        }
        const int pi = ccMap[cc].load();
        if (pi < 0 || pi >= kMaxParams) continue;
        if (v < ccMin[cc].load()) ccMin[cc] = v;
        if (v > ccMax[cc].load()) ccMax[cc] = v;
        const int lo = ccMin[cc].load(), hi = ccMax[cc].load();
        float x = (float) v / 127.0f;
        if (hi - lo >= 64) x = jlimit (0.0f, 1.0f, ((float) (v - lo) - 1.0f) / jmax (1.0f, (float) (hi - lo) - 2.0f));
        pendingValue[pi] = x;
        pendingSet[pi] = true;
    }

    //-------------------------------------------------------------- mode / couleur : nouveau moteur, l'ancien s'efface avec sa queue
    {
        const int m = jlimit (0, vm::numModes() - 1, (int) pMode->load()), c = jlimit (0, 2, (int) pColor->load());
        if (m != eng[active].mode() || c != eng[active].color())
        {
            if (oldGain <= 0.0)
            {
                active ^= 1;
                eng[active].configure (m, c);
                oldGain = 1.0; oldStep = 1.0 / (1.2 * sr);
            }
            else oldStep = jmax (oldStep, 1.0 / (0.03 * sr));       // changement en rafale : l'ancienne queue part vite d'abord
        }
    }
    // CLEAR : fondu de 15 ms, remise à zéro des moteurs et du pré-délai, puis retour
    if (clearRequest.exchange (false) && clearState == 0) clearState = 1;
    const auto ctl = currentControls();
    eng[0].setControls (ctl); eng[1].setControls (ctl);
    const bool frz = pFreeze->load() > 0.5f;
    eng[0].setFreeze (frz); eng[1].setFreeze (frz);
    freezeActive = frz && ! vm::spec ((int) pMode->load()).nonlin;

    // pré-délai calé sur le tempo de l'hôte (500 ms au plus)
    const int syncIdx = jlimit (0, 10, (int) pSync->load());
    if (syncIdx > 0)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) if (*b > 1.0) bpm = *b;
    const double preMs = syncIdx > 0 ? jmin (500.0, syncBeats (syncIdx) * 60000.0 / bpm) : (double) pPre->load();
    syncedPreMs = (float) preMs;

    const float* inL = buffer.getReadPointer (0);
    const float* inR = buffer.getReadPointer (numIn > 1 ? 1 : 0);
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getWritePointer (numOut > 1 ? 1 : 0);

    const double aS = 1.0 - std::exp (-1.0 / (0.03 * sr)), aP = 1.0 - std::exp (-1.0 / (0.12 * sr));
    const double preT = std::round (preMs * 0.001 * sr), mixT = pMix->load() * 0.01, widthT = pWidth->load() * 0.01;
    // DUCK : suiveur d'enveloppe du son direct (attaque 3 ms, relâche 280 ms) ; réduction pleine dès -12 dBFS en entrée
    const double duckAmt = pDuck->load();
    const double dAtt = 1.0 - std::exp (-1.0 / (0.003 * sr)), dRel = 1.0 - std::exp (-1.0 / (0.28 * sr)), dGs = 1.0 - std::exp (-1.0 / (0.01 * sr));
    const double loT = pLoCut->load(), hiT = pHiCut->load();
    const bool loOn = loT > 10.05, hiOn = hiT < 19900.0;
    const int P = preBuf.getNumSamples();
    double wetSum = 0.0;
    float pkIn[2] { 0, 0 }, pkOut[2] { 0, 0 }, pkWet = 0;
    const double powT = pPower->load() > 0.5f ? 1.0 : 0.0, clrStep = 1.0 / (0.015 * sr);
    int sw = scopeWrite.load();

    for (int i = 0; i < n; ++i)
    {
        if ((i & 31) == 0)
        {
            const double k = 1.0 - std::exp (-32.0 / (0.04 * sr));
            sLo *= std::pow (loT / sLo, k); sHi *= std::pow (hiT / sHi, k);
            for (int ch = 0; ch < 2; ++ch) { loF[ch].set (sLo, sr); hiF[ch].set (sHi, sr); }
        }
        sPre += (preT - sPre) * aP; sMix += (mixT - sMix) * aS; sWidth += (widthT - sWidth) * aS;

        const double xl = inL[i], xr = inR[i];
        sPow += (powT - sPow) * aS;
        if (clearState == 1)
        {
            clearGain -= clrStep;
            if (clearGain <= 0.0)
            {
                clearGain = 0.0; clearState = 2;
                const int m = (int) pMode->load(), cc = (int) pColor->load();
                for (auto& e : eng) { e.configure (m, cc); e.setControls (ctl); }
                active = 0; oldGain = 0.0;
                preBuf.clear();
            }
        }
        else if (clearState == 2) { clearGain += clrStep; if (clearGain >= 1.0) { clearGain = 1.0; clearState = 0; } }
        preBuf.setSample (0, prePos, (float) xl); preBuf.setSample (1, prePos, (float) xr);
        double pl = xl, pr = xr;
        if (sPre > 0.01)
        {
            // cible entière (pré-délai réglé = retard entier exact, aucune perte d'aigus) ; pendant le glissement : cubique
            if (std::abs (preT - sPre) < 0.002) sPre = preT;
            const int ip = (int) sPre; const double f = sPre - ip;
            if (f < 1.0e-9)
            {
                const int a = (prePos - ip + P) % P;
                pl = preBuf.getSample (0, a); pr = preBuf.getSample (1, a);
            }
            else
            {
                auto at = [&] (int ch, int k) { return (double) preBuf.getSample (ch, ((prePos - k) % P + P) % P); };
                auto herm = [&] (int ch)
                {
                    const double xm = at (ch, ip - 1), x0 = at (ch, ip), x1 = at (ch, ip + 1), x2 = at (ch, ip + 2);
                    const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
                    return ((c3 * f + c2) * f + c1) * f + x0;
                };
                pl = herm (0); pr = herm (1);
            }
        }
        prePos = (prePos + 1) % P;

        double wl, wr;
        eng[active].process (pl * sPow, pr * sPow, wl, wr);
        if (oldGain > 0.0)
        {
            double ol, orr;
            eng[active ^ 1].process (0.0, 0.0, ol, orr);
            const double g = 0.5 - 0.5 * std::cos (kPiD * oldGain);
            wl += ol * g; wr += orr * g;
            oldGain -= oldStep;
            if (oldGain <= 0.0) { oldGain = 0.0; oldStep = 0.0; }
        }

        // filtres de sortie (12 dB/oct) puis largeur
        double lp, hp;
        for (int ch = 0; ch < 2; ++ch)
        {
            double& w = ch == 0 ? wl : wr;
            if (loOn || sLo > 10.5) { loF[ch].tick (w, lp, hp); w = hp; }
            if (hiOn || sHi < 19800.0) { hiF[ch].tick (w, lp, hp); w = lp; }
        }
        const double mid = 0.5 * (wl + wr), side = 0.5 * (wl - wr) * sWidth;
        wl = mid + side; wr = mid - side;

        // DUCK
        {
            const double pk = jmax (std::abs (xl), std::abs (xr));
            duckEnv += (pk - duckEnv) * (pk > duckEnv ? dAtt : dRel);
            double gT = 1.0;
            if (duckAmt > 0.05)
            {
                const double envDb = 20.0 * std::log10 (duckEnv + 1.0e-9);
                gT = std::pow (10.0, -duckAmt * jlimit (0.0, 1.0, (envDb + 42.0) / 30.0) / 20.0);
            }
            duckG += (gT - duckG) * dGs;
            wl *= duckG; wr *= duckG;
        }

        // MIX à puissance constante
        wl *= clearGain; wr *= clearGain;
        const double gW = std::sin (0.5 * kPiD * sMix), gD = std::cos (0.5 * kPiD * sMix);
        // POWER : fondu vers le son direct (30 ms)
        const double yl = xl + ((xl * gD + wl * gW) - xl) * sPow, yr = xr + ((xr * gD + wr * gW) - xr) * sPow;
        pkIn[0] = jmax (pkIn[0], (float) std::abs (xl)); pkIn[1] = jmax (pkIn[1], (float) std::abs (xr));
        pkOut[0] = jmax (pkOut[0], (float) std::abs (yl)); pkOut[1] = jmax (pkOut[1], (float) std::abs (yr));
        pkWet = jmax (pkWet, (float) (0.5 * (std::abs (wl) + std::abs (wr))));
        if (numOut > 1) { outL[i] = (float) yl; outR[i] = (float) yr; }
        else outL[i] = (float) (0.5 * (yl + yr));                 // sortie mono : somme des deux canaux de la reverb

        wetSum += 0.5 * (wl * wl + wr * wr);
        scope[sw] = (float) (0.5 * (wl + wr));
        sw = (sw + 1) & (kScopeSize - 1);
    }
    scopeWrite = sw;
    auto bump = [] (std::atomic<float>& a, float v) { float o = a.load(); while (v > o && ! a.compare_exchange_weak (o, v)) {} };
    bump (inPeak[0], pkIn[0]); bump (inPeak[1], pkIn[1]); bump (outPeak[0], pkOut[0]); bump (outPeak[1], pkOut[1]); bump (wetPeak, pkWet);
    wetRms = (float) std::sqrt (wetSum / n);
    duckGr = (float) (-20.0 * std::log10 (jmax (1.0e-6, duckG)));
}

//==============================================================================
void LascauxProcessor::timerCallback()
{
    auto& params = getParameters();
    for (int i = 0; i < params.size() && i < kMaxParams; ++i)
        if (pendingSet[i].exchange (false))
        {
            auto* p = params[i];
            p->beginChangeGesture();
            p->setValueNotifyingHost (pendingValue[i].load());
            p->endChangeGesture();
        }
}

int LascauxProcessor::paramIndexOf (const String& id) const
{
    auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (params[i]))
            if (wp->paramID == id) return i;
    return -1;
}

int LascauxProcessor::ccForParam (int pi) const
{
    for (int c = 0; c < 128; ++c) if (ccMap[c].load() == pi) return c;
    return -1;
}

void LascauxProcessor::clearMidiFor (int pi)
{
    for (auto& x : ccMap) if (x.load() == pi) x = -1;
    if (learnParam.load() == pi) learnParam = -1;
}

void LascauxProcessor::setParam (const String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

//==============================================================================
const std::vector<LascauxProcessor::FactoryPreset>& LascauxProcessor::factoryPresets()
{
    // mode : voir vm::specs() (0 Concert Hall ... 19 Palace, 20 Steel Plate ... 28 Spring Tank, 29 Retro Chamber, 30 Retro Hall) ; color : 0 1970s, 1 1980s, 2 NOW
    static const std::vector<FactoryPreset> p = {
        { "Default",                {} },
        { "Big Vocal Hall",         { { "mode", 0 }, { "color", 1 }, { "decay", 3.2f }, { "size", 70 }, { "predelay", 28 }, { "highcut", 7500 }, { "lowcut", 120 }, { "mix", 25 } } },
        { "Bright Pop Hall",        { { "mode", 1 }, { "color", 2 }, { "decay", 2.4f }, { "size", 60 }, { "predelay", 20 }, { "highcut", 12000 }, { "lowcut", 150 }, { "mix", 22 } } },
        { "Vocal Plate",            { { "mode", 2 }, { "color", 1 }, { "decay", 1.8f }, { "size", 45 }, { "predelay", 18 }, { "highcut", 9000 }, { "lowcut", 180 }, { "mix", 22 } } },
        { "Snare Room",             { { "mode", 3 }, { "color", 1 }, { "decay", 0.7f }, { "size", 35 }, { "attack", 25 }, { "highcut", 8000 }, { "lowcut", 120 }, { "mix", 25 } } },
        { "Tight Chamber",          { { "mode", 4 }, { "color", 2 }, { "decay", 1.1f }, { "size", 40 }, { "predelay", 8 }, { "lowcut", 100 }, { "mix", 20 } } },
        { "Deep Random Space",      { { "mode", 5 }, { "color", 1 }, { "decay", 6.0f }, { "size", 90 }, { "attack", 70 }, { "highcut", 6500 }, { "mix", 30 } } },
        { "Chorus Pad Space",       { { "mode", 6 }, { "color", 1 }, { "decay", 8.0f }, { "size", 85 }, { "moddepth", 80 }, { "modrate", 0.8f }, { "mix", 35 } } },
        { "Air Ambience",           { { "mode", 7 }, { "color", 2 }, { "decay", 0.9f }, { "size", 40 }, { "attack", 30 }, { "lowcut", 200 }, { "mix", 18 } } },
        { "Sanctuary 70s",          { { "mode", 8 }, { "color", 0 }, { "decay", 4.0f }, { "size", 75 }, { "predelay", 25 }, { "mix", 30 } } },
        { "Dirty Synth Hall",       { { "mode", 9 }, { "color", 0 }, { "decay", 5.5f }, { "size", 80 }, { "moddepth", 70 }, { "mix", 35 } } },
        { "Metal Sheen Plate",      { { "mode", 10 }, { "color", 1 }, { "decay", 2.6f }, { "size", 55 }, { "mix", 25 } } },
        { "Smooth Vocal Plate",     { { "mode", 11 }, { "color", 2 }, { "decay", 2.2f }, { "size", 50 }, { "predelay", 22 }, { "lowcut", 160 }, { "highcut", 11000 }, { "mix", 20 } } },
        { "Clear Room",             { { "mode", 12 }, { "color", 2 }, { "decay", 1.2f }, { "size", 45 }, { "mix", 18 } } },
        { "Smooth Random Huge",     { { "mode", 13 }, { "color", 2 }, { "decay", 12.0f }, { "size", 100 }, { "attack", 60 }, { "mix", 35 } } },
        { "Gated Drums",            { { "mode", 14 }, { "color", 1 }, { "decay", 1.0f }, { "size", 30 }, { "attack", 0 }, { "lowcut", 120 }, { "mix", 30 } } },
        { "Reverse Swell",          { { "mode", 14 }, { "color", 2 }, { "decay", 2.2f }, { "size", 50 }, { "attack", 100 }, { "mix", 40 } } },
        { "Tape Hall",              { { "mode", 15 }, { "color", 1 }, { "decay", 4.0f }, { "size", 70 }, { "modrate", 0.4f }, { "mix", 28 } } },
        { "Tape Chamber",           { { "mode", 16 }, { "color", 1 }, { "decay", 1.6f }, { "size", 50 }, { "mix", 22 } } },
        { "Neutral Glue",           { { "mode", 17 }, { "color", 2 }, { "decay", 1.4f }, { "size", 40 }, { "moddepth", 30 }, { "mix", 15 } } },
        { "Cathedral",              { { "mode", 18 }, { "color", 2 }, { "decay", 9.0f }, { "size", 95 }, { "predelay", 40 }, { "highcut", 7000 }, { "mix", 35 } } },
        { "Palace",                 { { "mode", 19 }, { "color", 2 }, { "decay", 3.0f }, { "size", 75 }, { "mix", 25 } } },
        { "Steel Vocal Plate",        { { "mode", 20 }, { "color", 2 }, { "decay", 2.0f }, { "size", 60 }, { "predelay", 30 }, { "lowcut", 200 }, { "highshelf", -2 }, { "mix", 22 } } },
        { "Steel Snare Plate",        { { "mode", 20 }, { "color", 2 }, { "decay", 1.4f }, { "size", 50 }, { "lowcut", 250 }, { "mix", 28 } } },
        { "First Digital Dream",              { { "mode", 21 }, { "color", 1 }, { "decay", 4.5f }, { "size", 75 }, { "predelay", 20 }, { "mix", 30 } } },
        { "Grain Large Hall",         { { "mode", 22 }, { "color", 0 }, { "decay", 3.4f }, { "size", 80 }, { "predelay", 24 }, { "mix", 26 } } },
        { "Studio Random Hall",        { { "mode", 23 }, { "color", 1 }, { "decay", 2.8f }, { "size", 72 }, { "predelay", 22 }, { "lowcut", 120 }, { "mix", 24 } } },
        { "Studio Ballad Hall",        { { "mode", 23 }, { "color", 2 }, { "decay", 4.2f }, { "size", 85 }, { "predelay", 45 }, { "highcut", 8000 }, { "mix", 26 } } },
        { "Drum Ambience"     ,      { { "mode", 24 }, { "color", 1 }, { "decay", 0.6f }, { "size", 35 }, { "attack", 20 }, { "mix", 30 } } },
        { "Nonlin 80s Snare"    ,   { { "mode", 25 }, { "color", 1 }, { "decay", 1.1f }, { "size", 25 }, { "attack", 10 }, { "lowcut", 150 }, { "mix", 35 } } },
        { "Modern Concert Hall",        { { "mode", 26 }, { "color", 2 }, { "decay", 2.9f }, { "size", 80 }, { "predelay", 24 }, { "highcut", 12000 }, { "mix", 22 } } },
        { "Modern Vocal Hall",          { { "mode", 26 }, { "color", 2 }, { "decay", 2.1f }, { "size", 60 }, { "predelay", 35 }, { "lowcut", 180 }, { "mix", 18 } } },
        { "Studio Echo Chamber",    { { "mode", 27 }, { "color", 2 }, { "decay", 1.9f }, { "size", 55 }, { "predelay", 12 }, { "mix", 25 } } },
        { "Surf Spring",            { { "mode", 28 }, { "color", 2 }, { "decay", 2.2f }, { "size", 50 }, { "mix", 35 } } },
        { "70s Lo-Fi Plate",        { { "mode", 2 }, { "color", 0 }, { "decay", 2.5f }, { "size", 60 }, { "mix", 28 } } },
        { "Guitar Ambient Wash",    { { "mode", 6 }, { "color", 2 }, { "decay", 14.0f }, { "size", 100 }, { "attack", 75 }, { "moddepth", 70 }, { "lowcut", 150 }, { "mix", 40 } } },
        { "Retro Chamber Vocal",    { { "mode", 29 }, { "color", 1 }, { "decay", 1.6f }, { "size", 55 }, { "predelay", 20 }, { "lowcut", 160 }, { "highcut", 9500 }, { "mix", 22 } } },
        { "Retro Chamber Short",    { { "mode", 29 }, { "color", 0 }, { "decay", 0.45f }, { "size", 35 }, { "lowcut", 120 }, { "mix", 25 } } },
        { "Retro Hall Strings",     { { "mode", 30 }, { "color", 1 }, { "decay", 3.6f }, { "size", 80 }, { "predelay", 30 }, { "highcut", 9000 }, { "mix", 28 } } },
        { "Retro Hall Synth Pad",   { { "mode", 30 }, { "color", 0 }, { "decay", 9.0f }, { "size", 100 }, { "moddepth", 70 }, { "mix", 38 } } },
        { "Ducked Vocal Hall",      { { "mode", 23 }, { "color", 2 }, { "decay", 2.6f }, { "size", 70 }, { "predelay", 24 }, { "lowcut", 180 }, { "duck", 8 }, { "mix", 26 } } },
        { "Ducked Guitar Plate",    { { "mode", 11 }, { "color", 2 }, { "decay", 2.4f }, { "size", 55 }, { "lowcut", 150 }, { "duck", 10 }, { "mix", 30 } } },
        { "Synced Slap Room",       { { "mode", 12 }, { "color", 1 }, { "decay", 0.8f }, { "size", 35 }, { "presync", 4 }, { "lowcut", 150 }, { "mix", 22 } } },
    };
    return p;
}

int LascauxProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const String LascauxProcessor::getProgramName (int i) { return isPositiveAndBelow (i, (int) factoryPresets().size()) ? String (factoryPresets()[(size_t) i].name) : String(); }
void LascauxProcessor::setCurrentProgram (int i) { if (isPositiveAndBelow (i, getNumPrograms())) loadFactoryPreset (i); }

void LascauxProcessor::loadFactoryPreset (int index)
{
    const auto& fp = factoryPresets()[(size_t) jlimit (0, (int) factoryPresets().size() - 1, index)];
    const bool lock = mixLock.load();
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (! (lock && wp->paramID == "mix") && wp->paramID != "power" && wp->paramID != "freeze")
            {
                p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
            }
    for (const auto& v : fp.values)
        if (! (lock && String (v.first) == "mix")) setParam (v.first, v.second);
    currentPreset = index;
    presetName = fp.name;
    presetDirty = false;
    ++presetSerial;
}

ValueTree LascauxProcessor::savePresetTree() const
{
    ValueTree t ("LASCAUXPRESET");
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            t.setProperty (wp->paramID, p->getValue(), nullptr);
    return t;
}

void LascauxProcessor::loadPresetTree (const ValueTree& t, const String& name)
{
    const bool lock = mixLock.load();
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (t.hasProperty (wp->paramID) && ! (lock && wp->paramID == "mix") && wp->paramID != "power" && wp->paramID != "freeze")
                p->setValueNotifyingHost ((float) t[wp->paramID]);
    presetName = name;
    currentPreset = -1;
    presetDirty = false;
    ++presetSerial;
}

//==============================================================================
void LascauxProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeProperty ("uiSize", nullptr);
    state.setProperty ("glow", glowIdx.load(), nullptr);
    state.setProperty ("mixLock", mixLock.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetDirty", presetDirty.load(), nullptr);
    String map;
    for (int c = 0; c < 128; ++c)
        if (ccMap[c].load() >= 0)
            if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (getParameters()[ccMap[c].load()]))
                map << c << "=" << wp->paramID << ";";
    state.setProperty ("midiMap", map, nullptr);
    if (auto xml = state.createXml()) { ownSize.save (*xml); copyXmlToBinary (*xml, dest); }
}

void LascauxProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        ownSize.load (*xml);
        auto t = ValueTree::fromXml (*xml);
        if (! t.isValid()) return;
        apvts.replaceState (t);
        glowIdx       = jlimit (0, 3, (int) t.getProperty ("glow", 3));
        mixLock       = (bool) t.getProperty ("mixLock", false);
        currentPreset = (int) t.getProperty ("preset", 0);
        presetName    = t.getProperty ("presetName", "Default").toString();
        presetDirty   = (bool) t.getProperty ("presetDirty", false);
        ++presetSerial;
        for (auto& x : ccMap) x = -1;
        for (auto& e : StringArray::fromTokens (t.getProperty ("midiMap").toString(), ";", ""))
        {
            const int c = e.upToFirstOccurrenceOf ("=", false, false).getIntValue();
            const int pi = paramIndexOf (e.fromFirstOccurrenceOf ("=", false, false));
            if (isPositiveAndBelow (c, 128) && pi >= 0) ccMap[c] = pi;
        }
    }
}

AudioProcessorEditor* LascauxProcessor::createEditor() { return new LascauxEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LascauxProcessor(); }
