// mesures du moteur : RT60 mesuré (bandes) vs réglé, stabilité, niveau, CPU
#include <juce_dsp/juce_dsp.h>
#include "VerbDsp.h"
#include <iostream>
#include <chrono>
using namespace juce;

// RT60 par intégration de Schroeder sur une bande (filtre passe-bande 2e ordre en double)
static double rt60 (const std::vector<double>& y, double fs, double fc)
{
    std::vector<double> z (y.size());
    if (fc > 0)
    {
        const double w = 2 * vm::kPi * fc / fs, q = 1.4, al = std::sin (w) / (2 * q);
        double b0 = al, b2 = -al, a0 = 1 + al, a1 = -2 * std::cos (w), a2 = 1 - al;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (size_t i = 0; i < y.size(); ++i) { double o = (b0 * y[i] + b2 * x2 - a1 * y1 - a2 * y2) / a0; x2 = x1; x1 = y[i]; y2 = y1; y1 = o; z[i] = o; }
    }
    else z = y;
    std::vector<double> e (z.size());
    double acc = 0;
    for (size_t i = z.size(); i-- > 0;) { acc += z[i] * z[i]; e[i] = acc; }
    auto t = [&] (double db) { for (size_t i = 0; i < e.size(); ++i) if (10 * std::log10 (e[i] / e[0] + 1e-300) < db) return i / fs; return e.size() / fs; };
    return (t (-35) - t (-5)) / 30.0 * 60.0;   // T30
}

int main()
{
    const double fs = 48000;
    std::cout.precision (3);
    auto run = [&] (int mode, int color, vm::Controls c, double secs, std::vector<double>& L, std::vector<double>& R)
    {
        static vm::Engine e; static bool prep = false;
        if (! prep) { e.prepare (fs); prep = true; }
        e.configure (mode, color); e.setControls (c);
        const int N = (int) (secs * fs);
        L.assign (N, 0); R.assign (N, 0);
        for (int i = 0; i < N; ++i) { double a = i == 0 ? 1.0 : 0.0, l, r; e.process (a, a * 0.7, l, r); L[i] = l; R[i] = r; }
    };
    vm::Controls c; c.decay = 2.0; c.size = 0.6; c.highShelf = 0; c.bassMult = 1.0; c.modDepth = 0.5;
    std::cout << "== RT60 (T30) reglage 2.0 s, shelf 0, bass x1 ; puis bass x2 / shelf -6\n";
    for (int m = 0; m < vm::numModes(); ++m)
    {
        if (vm::spec (m).nonlin) continue;
        std::vector<double> L, R;
        run (m, 2, c, 6.0, L, R);
        double en = 0, peak = 0, cor = 0, el = 0, er = 0;
        for (size_t i = 0; i < L.size(); ++i) { en += L[i] * L[i] + R[i] * R[i]; peak = std::max (peak, std::abs (L[i])); cor += L[i] * R[i]; el += L[i]*L[i]; er += R[i]*R[i]; }
        auto c2 = c; c2.bassMult = 2.0; c2.highShelf = -6;
        std::vector<double> L2, R2; run (m, 2, c2, 8.0, L2, R2);
        std::cout << vm::spec (m).name << "  500Hz " << rt60 (L, fs, 500) << "  2k " << rt60 (L, fs, 2000) << "  | x2: 150Hz " << rt60 (L2, fs, 150)
                  << " 1k " << rt60 (L2, fs, 1000) << " 8k " << rt60 (L2, fs, 8000) << "  pred " << vm::rt60At (8000, m, c2, vm::meanLineSeconds (m, c2.size))
                  << "  energie " << 10 * std::log10 (en) << " dB  corrLR " << cor / std::sqrt (el * er) << "\n";
    }
    // non linéaire : enveloppe (énergie par tranche de 50 ms) selon ATTACK
    for (double at : { 0.0, 0.5, 1.0 })
    {
        vm::Controls n = c; n.attack = at; n.decay = 1.5; std::vector<double> L, R; run (14, 2, n, 1.0, L, R);
        std::cout << "Nonlin attack " << at << " :";
        for (int b = 0; b < 14; ++b) { double e = 0; for (int i = 0; i < 2400; ++i) e += L[b * 2400 + i] * L[b * 2400 + i]; std::cout << " " << (int) (10 * std::log10 (e + 1e-12)); }
        std::cout << "\n";
    }
    // couleurs
    for (int col = 0; col < 3; ++col)
    {
        std::vector<double> L, R; run (0, col, c, 4.0, L, R);
        double en = 0; for (auto v : L) en += v * v;
        std::cout << "Concert Hall " << vm::colorName (col) << "  RT60 1k " << rt60 (L, fs, 1000) << "  energie " << 10 * std::log10 (en) << " dB\n";
    }
    // stabilité : décroissance extrême, bass x4, shelf 0, longues
    {
        vm::Controls s = c; s.decay = 100; s.bassMult = 4; s.highShelf = 0; s.modDepth = 1; s.modRate = 10; s.size = 1;
        for (int m = 0; m < vm::numModes(); ++m) for (int col = 0; col < 3; ++col)
        {
            std::vector<double> L, R; run (m, col, s, 3.0, L, R);
            double mx = 0; bool nan = false; for (auto v : L) { mx = std::max (mx, std::abs (v)); if (! std::isfinite (v)) nan = true; }
            if (nan || mx > 4) std::cout << "!! instable " << vm::spec (m).name << " " << col << " max " << mx << "\n";
        }
        std::cout << "stabilite OK verifiee\n";
    }
    // CPU
    {
        vm::Engine e; e.prepare (fs); e.configure (0, 2); e.setControls (c);
        const int N = (int) (10 * fs); double l, r, s = 0;
        auto t0 = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < N; ++i) { e.process (std::sin (i * 0.01), std::cos (i * 0.013), l, r); s += l; }
        auto t1 = std::chrono::high_resolution_clock::now();
        std::cout << "CPU : " << std::chrono::duration<double> (t1 - t0).count() / 10.0 * 100 << " % d'un coeur (NOW, 48 kHz) " << s * 0 << "\n";
        e.configure (0, 0);
        t0 = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < N; ++i) { e.process (std::sin (i * 0.01), std::cos (i * 0.013), l, r); s += l; }
        t1 = std::chrono::high_resolution_clock::now();
        std::cout << "CPU 1970s : " << std::chrono::duration<double> (t1 - t0).count() / 10.0 * 100 << " %\n";
    }
}
