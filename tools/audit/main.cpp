// Audit du moteur de Lascaux : densité d'échos, coloration, pertes d'aigus dans la boucle, temps réel, processeur
#include <juce_dsp/juce_dsp.h>
#include "VerbDsp.h"
#include <iostream>
#include <chrono>
using namespace juce;
static const double fs = 48000;

static void ir (vm::Engine& e, int mode, int color, vm::Controls c, double secs, std::vector<double>& L, std::vector<double>& R)
{
    e.configure (mode, color); e.setControls (c);
    const int N = (int) (secs * fs); L.assign (N, 0); R.assign (N, 0);
    for (int i = 0; i < N; ++i) { double a = i == 0 ? 1.0 : 0.0, l, r; e.process (a, a, l, r); L[i] = l; R[i] = r; }
}
// RT (T20) dans une bande étroite (passe-bande 2e ordre, Q 4) : mesure la perte propre aux aigus
static double rtBand (const std::vector<double>& y, double fc)
{
    const double w = 2 * vm::kPi * fc / fs, q = 4, al = std::sin (w) / (2 * q);
    double b0 = al, b2 = -al, a0 = 1 + al, a1 = -2 * std::cos (w), a2 = 1 - al, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    std::vector<double> e (y.size()); double acc = 0;
    std::vector<double> z (y.size());
    for (size_t i = 0; i < y.size(); ++i) { double o = (b0 * y[i] + b2 * x2 - a1 * y1 - a2 * y2) / a0; x2 = x1; x1 = y[i]; y2 = y1; y1 = o; z[i] = o; }
    for (size_t i = z.size(); i-- > 0;) { acc += z[i] * z[i]; e[i] = acc; }
    auto t = [&] (double db) { for (size_t i = 0; i < e.size(); ++i) if (10 * std::log10 (e[i] / e[0] + 1e-300) < db) return i / fs; return e.size() / fs; };
    return (t (-25) - t (-5)) / 20.0 * 60.0;
}
// densité d'échos : kurtosis par fenêtre de 10 ms (3 = gaussien, dense ; >> 3 = échos distincts)
static double kurt (const std::vector<double>& y, double t0)
{
    const int a = (int) (t0 * fs), n = (int) (0.01 * fs); double m2 = 0, m4 = 0;
    for (int i = a; i < a + n; ++i) { m2 += y[i] * y[i]; m4 += y[i] * y[i] * y[i] * y[i]; }
    m2 /= n; m4 /= n; return m4 / (m2 * m2 + 1e-300);
}
// coloration : écart des pics du spectre de la queue (200 ms - 1,2 s) au spectre lissé au 1/3 d'octave, 300 Hz - 8 kHz
// (bruit gaussien de référence ≈ 8,5 dB au centile 99 ; plus haut = résonances métalliques)
static double ripple (const std::vector<double>& y)
{
    const int order = 15, N = 1 << order; dsp::FFT f (order);
    std::vector<float> d ((size_t) N * 2, 0.0f);
    const int a = (int) (0.2 * fs);
    for (int i = 0; i < N && a + i < (int) y.size(); ++i) d[(size_t) i] = (float) (y[(size_t) (a + i)] * std::exp (3.0 * i / fs * 2.0));   // déroule le déclin (~2 s)
    f.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> db (N / 2); for (int b = 1; b < N / 2; ++b) db[(size_t) b] = 20 * std::log10 (d[(size_t) b] + 1e-20);
    std::vector<double> dev;
    for (int b = 1; b < N / 2; ++b)
    {
        const double fr = b * fs / N; if (fr < 300 || fr > 8000) continue;
        const int lo = (int) (b / 1.122), hi = (int) (b * 1.122); double s = 0; for (int k = lo; k <= hi; ++k) s += std::pow (10.0, db[(size_t) k] / 10); s /= (hi - lo + 1);
        dev.push_back (db[(size_t) b] - 10 * std::log10 (s));
    }
    std::sort (dev.begin(), dev.end()); return dev[(size_t) (dev.size() * 0.99)];
}

int main()
{
    std::cout.precision (3);
    static vm::Engine e; e.prepare (fs);
    vm::Controls c; c.decay = 2.0; c.size = 0.6; c.bassMult = 1.0; c.highShelf = 0.0; c.highFreq = 20000; c.modDepth = 0.5;
    // référence : bruit gaussien
    { Random r (1); std::vector<double> n ((size_t) (2.5 * fs)); for (size_t i = 0; i < n.size(); ++i) n[i] = r.nextFloat() * 2 - 1 > 0 ? std::exp (-3.45 * i / fs) * r.nextFloat() : -std::exp (-3.45 * i / fs) * r.nextFloat();
      std::cout << "reference bruit : ripple " << ripple (n) << " dB\n"; }
    std::cout << "mode | RT 1k / 12k (depth .5) | RT 12k depth 0 | kurt 30/60/120 ms | ripple dB\n";
    for (int m = 0; m < vm::numModes(); ++m)
    {
        if (vm::spec (m).nonlin) continue;
        std::vector<double> L, R, L0, R0;
        ir (e, m, 2, c, 2.6, L, R);
        auto c0 = c; c0.modDepth = 0; ir (e, m, 2, c0, 2.6, L0, R0);
        std::cout << vm::spec (m).name << " | " << rtBand (L, 1000) << " / " << rtBand (L, 12000) << " | " << rtBand (L0, 12000)
                  << " | " << kurt (L, 0.03) << " " << kurt (L, 0.06) << " " << kurt (L, 0.12) << " | " << ripple (L) << "\n";
    }
    // clics à l'automation : sinus 300 Hz, balayage de SIZE (0 -> 100 % en 1 s) ; énergie au-dessus de 6 kHz relative au cas fixe
    {
        auto hfRatio = [&] (bool sweep, int mode, const char* what)
        {
            e.configure (mode, 2); vm::Controls cc = c; cc.size = 0.0; cc.decay = 1.5; e.setControls (cc);
            const int N = (int) (2.0 * fs); double eh = 0, es = 0;
            vm::Svf h1, h2; h1.set (6000, fs); h2.set (6000, fs);
            for (int i = 0; i < N; ++i)
            {
                if (sweep && (i % 64) == 0 && i > fs * 0.5 && i < fs * 1.5)
                {
                    const double u = (i - fs * 0.5) / fs;
                    if (what[0] == 's') cc.size = u; else cc.decay = 0.3 + 6.0 * u;
                    e.setControls (cc);
                }
                double l, r; const double x = 0.3 * std::sin (2 * vm::kPi * 300 * i / fs);
                e.process (x, x, l, r);
                double lp, hp, hp2; h1.tick (l, lp, hp); h2.tick (hp, lp, hp2);
                if (i > fs * 0.5 && i < fs * 1.5) { eh += hp2 * hp2; es += l * l; }
            }
            if (what[0] == 'x') return eh / es;
            return eh;
        };
        auto sig = [&] (int mode) { e.configure (mode, 2); vm::Controls cc = c; cc.size = 0; cc.decay = 1.5; e.setControls (cc); double es = 0; for (int i = 0; i < (int) (1.5 * fs); ++i) { double l, r; const double x = 0.3 * std::sin (2 * vm::kPi * 300 * i / fs); e.process (x, x, l, r); if (i > fs * 0.5) es += l * l; } return es; };
        for (int m : { 0, 2, 7, 14, 26 })
        {
            const double a0 = hfRatio (false, m, "size"), a1 = hfRatio (true, m, "size"), a2 = hfRatio (true, m, "decay");
            std::cout << "automation " << vm::spec (m).name << " : bruit > 6 kHz (fixe) " << 10 * std::log10 (hfRatio (false, m, "x")) << " dB sous le signal ; SIZE balaye " << 10 * std::log10 (a1 / a0) << " dB, DECAY balaye " << 10 * std::log10 (a2 / a0) << " dB (0 = aucun bruit ajoute)\n";
        }
    }
    // temps réel : coût de configure() (appelé sur le thread audio au changement de mode)
    {
        double worst = 0;
        for (int m = 0; m < vm::numModes(); ++m) for (int col = 0; col < 3; ++col)
        {
            auto t0 = std::chrono::high_resolution_clock::now(); e.configure (m, col); auto t1 = std::chrono::high_resolution_clock::now();
            worst = std::max (worst, std::chrono::duration<double, std::milli> (t1 - t0).count());
        }
        std::cout << "configure() pire cas : " << worst << " ms (bloc de 64 ech. a 48 kHz = 1,33 ms)\n";
    }
    // processeur
    {
        e.configure (0, 2); e.setControls (c); const int N = (int) (10 * fs); double l, r, s = 0;
        auto t0 = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < N; ++i) { e.process (std::sin (i * 0.01), std::cos (i * 0.013), l, r); s += l; }
        auto t1 = std::chrono::high_resolution_clock::now();
        std::cout << "CPU NOW : " << std::chrono::duration<double> (t1 - t0).count() / 10.0 * 100 << " %" << (s > 1e30 ? "!" : "") << "\n";
    }
}
