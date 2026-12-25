// Analyse du moteur de Lascaux : précision du RT60 (plusieurs DECAY / SIZE), niveau (bruit rose) par mode et couleur,
// coloration (ondulation du spectre de la queue), densité d'échos (kurtosis), corrélation gauche / droite.
// usage : LxAnalyze [rt|level|color|all]
#include <juce_dsp/juce_dsp.h>
#include "VerbDsp.h"
#include <iostream>
#include <iomanip>
using namespace juce;
static double fs = 48000;

static void ir (vm::Engine& e, int mode, int color, vm::Controls c, double secs, std::vector<double>& L, std::vector<double>& R)
{
    e.configure (mode, color); e.setControls (c);
    const int N = (int) (secs * fs); L.assign ((size_t) N, 0); R.assign ((size_t) N, 0);
    for (int i = 0; i < N; ++i) { double a = i == 0 ? 1.0 : 0.0, l, r; e.process (a, a, l, r); L[(size_t) i] = l; R[(size_t) i] = r; }
}

// passe-bande d'octave (deux passe-bande 2e ordre en cascade : pentes plus raides, moins de fuite des bandes voisines)
static std::vector<double> band (const std::vector<double>& y, double fc)
{
    std::vector<double> z = y;
    for (int pass = 0; pass < 2; ++pass)
    {
        const double w = 2 * vm::kPi * fc / fs, q = 1.6, al = std::sin (w) / (2 * q);
        const double b0 = al, b2 = -al, a0 = 1 + al, a1 = -2 * std::cos (w), a2 = 1 - al;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : z) { const double o = (b0 * v + b2 * x2 - a1 * y1 - a2 * y2) / a0; x2 = x1; x1 = v; y2 = y1; y1 = o; v = o; }
    }
    return z;
}

// T20 (de -5 à -25 dB) sur la courbe d'intégration de Schroeder, ×3
static double t20 (const std::vector<double>& z)
{
    std::vector<double> e (z.size()); double acc = 0;
    for (size_t i = z.size(); i-- > 0;) { acc += z[i] * z[i]; e[i] = acc; }
    auto t = [&] (double db) { for (size_t i = 0; i < e.size(); ++i) if (10 * std::log10 (e[i] / e[0] + 1e-300) < db) return (double) i / fs; return (double) e.size() / fs; };
    return (t (-25) - t (-5)) * 3.0;
}

static double ripple (const std::vector<double>& y, double decay)
{
    const int order = 15, N = 1 << order; dsp::FFT f (order);
    std::vector<float> d ((size_t) N * 2, 0.0f);
    const int a = (int) (0.15 * fs);
    const double k = 6.9078 / decay;     // déroule le déclin (60 dB / DECAY)
    for (int i = 0; i < N && a + i < (int) y.size(); ++i) d[(size_t) i] = (float) (y[(size_t) (a + i)] * std::exp (k * i / fs));
    f.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> db ((size_t) N / 2); for (int b = 1; b < N / 2; ++b) db[(size_t) b] = 20 * std::log10 (d[(size_t) b] + 1e-20);
    std::vector<double> dev;
    for (int b = 1; b < N / 2; ++b)
    {
        const double fr = b * fs / N; if (fr < 200 || fr > 6000) continue;
        const int lo = (int) (b / 1.122), hi = (int) (b * 1.122); double s = 0; for (int q = lo; q <= hi; ++q) s += std::pow (10.0, db[(size_t) q] / 10); s /= (hi - lo + 1);
        dev.push_back (db[(size_t) b] - 10 * std::log10 (s));
    }
    std::sort (dev.begin(), dev.end()); return dev[(size_t) (dev.size() * 0.99)];
}

static double kurt (const std::vector<double>& y, double t0)
{
    const int a = (int) (t0 * fs), n = (int) (0.01 * fs); double m2 = 0, m4 = 0;
    for (int i = a; i < a + n; ++i) { m2 += y[(size_t) i] * y[(size_t) i]; m4 += y[(size_t) i] * y[(size_t) i] * y[(size_t) i] * y[(size_t) i]; }
    m2 /= n; m4 /= n; return m4 / (m2 * m2 + 1e-300);
}

// niveau du wet avec un bruit rose continu (dB par rapport à l'entrée)
static double pinkLevel (vm::Engine& e, int mode, int color, vm::Controls c)
{
    e.configure (mode, color); e.setControls (c);
    Random rnd (7); double b0 = 0, b1 = 0, b2 = 0, ei = 0, eo = 0;
    const int N = (int) (6.0 * fs), skip = (int) (2.5 * fs);
    for (int i = 0; i < N; ++i)
    {
        const double w = rnd.nextFloat() * 2 - 1;
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        const double x = (b0 + b1 + b2 + w * 0.1848) * 0.1;
        double l, r; e.process (x, x, l, r);
        if (i >= skip) { ei += x * x; eo += 0.5 * (l * l + r * r); }
    }
    return 10 * std::log10 (eo / ei);
}

int main (int argc, char** argv)
{
    const String what = argc > 1 ? String (argv[1]) : String ("all");
    std::cout << std::fixed << std::setprecision (2);
    static vm::Engine e; e.prepare (fs);
    vm::Controls c; c.bassMult = 1.0; c.highShelf = 0.0; c.highFreq = 20000; c.modDepth = 0.5;

    if (what == "rt" || what == "all")
    {
        std::cout << "== RT60 mesure / regle (octave 1 kHz), NOW. colonnes : DECAY 0.3 / 1 / 3 s a SIZE 50 %, puis 2 s a SIZE 0 / 100 %\n";
        double worst = 0, sum = 0; int n = 0;
        for (int m = 0; m < vm::numModes(); ++m)
        {
            if (vm::spec (m).nonlin) continue;
            std::cout << std::setw (16) << vm::spec (m).name << " :";
            for (auto [dec, sz] : { std::pair<double,double> { 0.3, 0.5 }, { 1.0, 0.5 }, { 3.0, 0.5 }, { 2.0, 0.0 }, { 2.0, 1.0 } })
            {
                auto cc = c; cc.decay = dec; cc.size = sz;
                std::vector<double> L, R; ir (e, m, 2, cc, std::max (1.5, dec * 1.6), L, R);
                std::vector<double> s (L.size()); for (size_t i = 0; i < L.size(); ++i) s[i] = L[i] + R[i];
                const double r = t20 (band (s, 1000)) / dec;
                std::cout << "  " << r; worst = std::max (worst, std::abs (std::log (r))); sum += std::abs (std::log (r)); ++n;
            }
            std::cout << "\n";
        }
        std::cout << "ecart moyen " << (std::exp (sum / n) - 1) * 100 << " %, pire " << (std::exp (worst) - 1) * 100 << " %\n";
        // bandes : grave x2 (xover 600 Hz), aigu -6 dB (6 kHz) ; mesure vs prevision de l'ecran
        std::cout << "== bandes (DECAY 2 s, SIZE 60 %, bass x2 / 600 Hz, shelf -6 dB / 6 kHz) : mesure (prevision)  125 Hz | 1 kHz | 4 kHz\n";
        for (int m : { 0, 2, 3, 12, 26, 27 })
        {
            auto cc = c; cc.decay = 2.0; cc.size = 0.6; cc.bassMult = 2.0; cc.bassXover = 600; cc.highShelf = -6; cc.highFreq = 6000;
            std::vector<double> L, R; ir (e, m, 2, cc, 6.0, L, R);
            std::vector<double> s (L.size()); for (size_t i = 0; i < L.size(); ++i) s[i] = L[i] + R[i];
            const double ms = vm::meanLineSeconds (m, cc.size);
            std::cout << std::setw (16) << vm::spec (m).name << " : ";
            for (double f : { 125.0, 1000.0, 4000.0 }) std::cout << t20 (band (s, f)) << " (" << vm::rt60At (f, m, cc, ms) << ")  ";
            std::cout << "\n";
        }
    }
    if (what == "color" || what == "all")
    {
        std::cout << "== coloration (ondulation, bruit ideal ~6.5 dB) / kurtosis 30, 60, 120 ms (3 = dense) / correlation G-D, NOW, DECAY 2 s, SIZE 60 %\n";
        double rs = 0; int n = 0;
        for (int m = 0; m < vm::numModes(); ++m)
        {
            if (vm::spec (m).nonlin) continue;
            auto cc = c; cc.decay = 2.0; cc.size = 0.6;
            std::vector<double> L, R; ir (e, m, 2, cc, 1.0, L, R);
            double cor = 0, el = 0, er = 0; for (size_t i = 0; i < L.size(); ++i) { cor += L[i] * R[i]; el += L[i] * L[i]; er += R[i] * R[i]; }
            const double rp = ripple (L, 2.0); rs += rp; ++n;
            std::cout << std::setw (16) << vm::spec (m).name << " : ripple " << rp << "  kurt " << kurt (L, 0.03) << " " << kurt (L, 0.06) << " " << kurt (L, 0.12)
                      << "  corr " << cor / std::sqrt (el * er) << "\n";
        }
        std::cout << "ripple moyen " << rs / n << " dB\n";
    }
    if (what == "level" || what == "all")
    {
        std::cout << "== niveau du wet (bruit rose, DECAY 2 s, SIZE 50 %, reglages par defaut) dB : 1970s / 1980s / NOW\n";
        vm::Controls d;   // réglages par défaut du plugin
        d.decay = 2.0; d.size = 0.5; d.bassMult = 1.2; d.bassXover = 600; d.highShelf = -4; d.highFreq = 5000;
        double lo = 99, hi = -99;
        for (int m = 0; m < vm::numModes(); ++m)
        {
            std::cout << std::setw (16) << vm::spec (m).name << " :";
            for (int col = 0; col < 3; ++col) { const double l = pinkLevel (e, m, col, d); lo = std::min (lo, l); hi = std::max (hi, l); std::cout << "  " << l; }
            std::cout << "\n";
        }
        std::cout << "ecart total " << hi - lo << " dB\n";
    }
    if (what == "hf")
    {
        // résidu au-dessus de 6 kHz avec un sinus de 300 Hz (SIZE 0, DECAY 1.5 s) : pics du spectre (bruit large ou raies ?)
        for (int m : { 0, 26 })
        {
            vm::Controls cc = c; cc.size = 0; cc.decay = 1.5; e.configure (m, 2); e.setControls (cc);
            const int order = 16, N = 1 << order; std::vector<float> d ((size_t) N * 2, 0.0f);
            for (int i = 0; i < (int) (0.5 * fs) + N; ++i)
            {
                double l, r; const double x = 0.3 * std::sin (2 * vm::kPi * 300 * i / fs); e.process (x, x, l, r);
                if (i >= (int) (0.5 * fs)) { const int k = i - (int) (0.5 * fs); d[(size_t) k] = (float) (l * (0.5 - 0.5 * std::cos (2 * vm::kPi * k / N))); }
            }
            dsp::FFT f (order); f.performFrequencyOnlyForwardTransform (d.data());
            std::vector<std::pair<float,int>> pk; float ref = 0; for (int b = 1; b < N / 2; ++b) ref = std::max (ref, d[(size_t) b]);
            for (int b = (int) (6000.0 * N / fs); b < N / 2; ++b) pk.push_back ({ d[(size_t) b], b });
            std::sort (pk.rbegin(), pk.rend());
            std::cout << vm::spec (m).name << " : pics > 6 kHz (dB sous le max) :";
            for (int k = 0; k < 8; ++k) std::cout << "  " << (int) (pk[(size_t) k].second * fs / N) << " Hz " << 20 * std::log10 (pk[(size_t) k].first / ref);
            std::cout << "\n";
        }
    }
    if (what == "sr")
    {
        std::cout << "== frequences d'echantillonnage : RT60 1 kHz mesure / regle (DECAY 2 s, SIZE 60 %) et stabilite\n";
        for (double rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            fs = rate; vm::Engine e2; e2.prepare (rate);
            double worst = 0; bool bad = false;
            for (int m = 0; m < vm::numModes(); ++m)
                for (int col = 0; col < 3; ++col)
                {
                    if (vm::spec (m).nonlin) continue;
                    auto cc = c; cc.decay = 2.0; cc.size = 0.6;
                    std::vector<double> L, R; ir (e2, m, col, cc, 3.2, L, R);
                    for (auto v : L) if (! std::isfinite (v) || std::abs (v) > 4) bad = true;
                    if (col != 2) continue;
                    std::vector<double> sm (L.size()); for (size_t i = 0; i < L.size(); ++i) sm[i] = L[i] + R[i];
                    worst = std::max (worst, std::abs (std::log (t20 (band (sm, 1000)) / 2.0)));
                }
            std::cout << "  " << (int) rate << " Hz : pire ecart RT60 " << (std::exp (worst) - 1) * 100 << " %" << (bad ? "  !! INSTABLE" : "  stable") << "\n";
        }
        fs = 48000;
    }
    if (what == "freeze")
    {
        // bruit 1 s, FREEZE, puis bruit fort 2 s (ne doit pas entrer), puis silence : niveau par seconde, sur 30 s
        std::cout << "== FREEZE : niveau du wet par tranche (dB), tous modes, NOW / 1970s\n";
        for (int col : { 2, 0 })
            for (int m = 0; m < vm::numModes(); ++m)
            {
                vm::Controls d; d.decay = 2.0; d.size = 0.6; d.modDepth = 0.6;
                e.configure (m, col); e.setControls (d); e.setFreeze (false);
                Random rnd (3); std::vector<double> lv; double acc = 0, mx = 0; bool bad = false;
                const int N = (int) (30 * fs);
                for (int i = 0; i < N; ++i)
                {
                    if (i == (int) fs) e.setFreeze (true);
                    const double x = (i < (int) fs ? 0.3 : (i < 3 * (int) fs ? 0.9 : 0.0)) * (rnd.nextFloat() * 2 - 1);
                    double l, r; e.process (x, x, l, r);
                    if (! std::isfinite (l) || std::abs (l) > 8) bad = true;
                    acc += l * l; mx = std::max (mx, std::abs (l));
                    if ((i + 1) % (int) fs == 0) { lv.push_back (10 * std::log10 (acc / fs + 1e-30)); acc = 0; }
                }
                std::cout << std::setw (16) << vm::spec (m).name << " " << vm::colorName (col) << " : 1s " << lv[0] << "  2s " << lv[1] << "  3s " << lv[2] << "  5s " << lv[4]
                          << "  15s " << lv[14] << "  30s " << lv[29] << "  max " << mx << (bad ? "  !! INSTABLE" : "") << "\n";
                e.setFreeze (false);
            }
    }
    if (what == "table")
    {
        // à compiler avec LX_CALIBRATE (table neutre) : écrit LevelTable.inc (cible -5 dB au bruit rose, réglages par défaut)
        vm::Controls d; d.decay = 2.5; d.size = 0.5; d.bassMult = 1.2; d.bassXover = 600; d.highShelf = -4; d.highFreq = 5000;
        String out = "        // mode : 1970s, 1980s, NOW (dB), genere par tools/analyze table\n";
        for (int m = 0; m < vm::numModes(); ++m)
        {
            out << "        { ";
            for (int col = 0; col < 3; ++col) out << String (-5.0 - pinkLevel (e, m, col, d), 2) << "f" << (col < 2 ? ", " : "");
            out << " },   // " << vm::spec (m).name << "\n";
        }
        File (argc > 2 ? String (argv[2]) : String ("LevelTable.inc")).replaceWithText (out);
        std::cout << out;
    }
}
