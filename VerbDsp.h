#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
#include <complex>

//==============================================================================
//  Lascaux (NINE HANDS | DSP) : moteur de reverb algorithmique
//  Cœur : réseau de retards à rétroaction (FDN) de 16 lignes, matrice de Hadamard
//  orthonormée (sans perte), lignes modulées à retard fractionnaire, un passe-tout
//  de diffusion et une chaîne de dispersion par ligne, amortissement en trois bandes
//  calculé pour tenir EXACTEMENT le temps de déclin demandé (RT60) à chaque longueur
//  de ligne. Avant le cœur : réflexions précoces par motif (salle, hall, chambre,
//  plaque, ambiance mobile, réflexions discrètes), diffuseurs précoces et tardifs,
//  montée progressive (ATTACK). Mode non linéaire (gate / reverse) à part.
//  Couleurs d'époque :
//   1970s : cœur sous-échantillonné (~22-24 kHz, bande passante 10 kHz par filtres
//           elliptiques), modulation à pas grossier, interpolation linéaire,
//           arithmétique à virgule fixe ~14 bits (troncature en module) ;
//   1980s : pleine bande, modulation sombre et bruitée (pas, gigue), 16 bits ;
//   NOW   : pleine bande, double précision, interpolation cubique, modulation propre.
//==============================================================================
namespace vm
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr int    kLines = 16;

    enum Er  { erNone, erRoom, erHall, erChamber, erPlate, erAmbience, erDiscrete };
    enum Mod { modChorus, modRandom, modChaotic, modEnsemble, modStill };
    enum Color { c1970s = 0, c1980s = 1, cNow = 2 };

    struct Spec
    {
        const char* name;
        const char* family;
        double minMs, maxMs;   // longueurs des lignes à SIZE 100 %
        double sizeLo;         // facteur de longueur à SIZE 0 %
        int    er;  double erGain, erMs;
        int    inDiff; double inDiffMax;
        double loopAp;         // passe-tout dans la boucle (× LATE DIFF)
        int    disp; double dispG;
        int    mod; double modDepth, modRate;
        double hfAir;          // amortissement propre des aigus (dB/s vers 8 kHz)
        double bassTilt;       // multiplicateur propre du déclin grave
        double lpHz, hpHz;     // bande propre de sortie (0 = aucune)
        double tiltDb;         // inclinaison de sortie (dB à 8 kHz, plateau)
        double build;          // étalement de montée à ATTACK 100 % (s)
        bool   dirty, chaotic, nonlin, sanct;
        double trim;           // dB
        const char* blurb;
        bool   nested = false;     // diffusion de boucle à passe-tout imbriqués (déclin court précis, moins métallique)
        bool   aperture = false;   // filtre d'ouverture des convertisseurs d'époque (couleurs 1970s / 1980s)
        bool   evenMod = false;    // modulation répartie uniformément sur toutes les lignes
    };

    //------------------------------------------------------------------ les modes
    // famille 0 : VINTAGE
    // famille 1 : STUDIO LEGENDS (les machines et espaces des grands studios)
    inline const std::vector<Spec>& specs()
    {
        static const std::vector<Spec> s = {
            //  name               family        min   max   sLo  er           erG   erMs  inD inDm  lAp  dsp dG    mod          mD    mR    hfAir bassT lp     hp   tilt  build dirty chao  nonl  sanct trim
            { "Concert Hall",    "VINTAGE",     38,  142, 0.22, erHall,      0.55, 95,  4, 0.62, 0.55, 0, 0.0,  modChorus,   1.00, 1.00, 10,  1.00, 0,     0,   0.0, 0.30, false,false,false,false, 0.0, "Late-70s / early-80s hall: huge image, adjustable density, lush chorus" },
            { "Bright Hall",     "VINTAGE",     36,  136, 0.22, erHall,      0.50, 90,  4, 0.62, 0.55, 0, 0.0,  modChorus,   1.35, 1.10, 4,   0.95, 0,     0,   2.5, 0.30, false,false,false,false,-0.5, "Concert Hall, brighter onset, deeper chorus" },
            { "Plate",           "VINTAGE",     18,   74, 0.30, erPlate,     0.35, 22,  5, 0.72, 0.62, 2, 0.35, modChorus,   0.90, 1.00, 6,   0.90, 0,     0,   1.5, 0.12, false,false,false,false, 1.0, "Early-80s plate: very diffuse, bright, dense, chorused" },
            { "Room",            "VINTAGE",     12,   58, 0.25, erRoom,      0.80, 48,  3, 0.55, 0.45, 0, 0.0,  modChorus,   0.70, 0.90, 26,  1.00, 0,     0,  -1.5, 0.08, false,false,false,false, 1.0, "Early-80s room: medium diffusion, darker, chorused" },
            { "Chamber",         "VINTAGE",     16,   70, 0.28, erChamber,   0.60, 55,  4, 0.68, 0.58, 0, 0.0,  modChorus,   0.60, 0.80, 12,  1.00, 0,     0,   0.0, 0.10, false,false,false,false, 0.5, "Dense, transparent chamber, less colored than Plate or Room" },
            { "Random Space",    "VINTAGE",     44,  168, 0.25, erHall,      0.30, 120, 6, 0.72, 0.62, 0, 0.0,  modRandom,   1.00, 0.80, 8,   1.00, 0,     0,   0.0, 0.55, false,false,false,false, 0.5, "Late-80s random hall, more diffusion: deep, wide, slow attack" },
            { "Chorus Space",    "VINTAGE",     44,  168, 0.25, erHall,      0.30, 120, 6, 0.72, 0.62, 0, 0.0,  modChorus,   1.25, 0.90, 8,   1.00, 0,     0,   0.0, 0.55, false,false,false,false, 0.5, "Random Space with lush chorused modulation" },
            { "Ambience",        "VINTAGE",     14,   64, 0.25, erAmbience,  1.00, 70,  3, 0.55, 0.50, 0, 0.0,  modRandom,   0.60, 0.70, 16,  1.00, 0,     0,   0.0, 0.05, false,false,false,false, 2.0, "Time-varying early reflections + tail; ATTACK sets early / late" },
            { "Sanctuary",       "VINTAGE",     30,  120, 0.25, erDiscrete,  0.75, 80,  4, 0.66, 0.60, 0, 0.0,  modEnsemble, 1.10, 0.90, 14,  1.05, 0,     0,   0.0, 0.10, false,false,false,true,  0.0, "70s European digital reverb: discrete reflections, fast build, detuned" },
            { "Dirty Hall",      "VINTAGE",     38,  146, 0.22, erHall,      0.50, 95,  5, 0.68, 0.60, 0, 0.0,  modChorus,   1.30, 1.00, 14,  1.05, 0,     0,  -0.5, 0.30, true, false,false,false, 0.0, "Early-80s artifacts: warm, gritty, roughly hewn hall" },
            { "Dirty Plate",     "VINTAGE",     18,   78, 0.30, erPlate,     0.35, 22,  5, 0.74, 0.64, 2, 0.35, modChorus,   1.20, 1.00, 8,   0.90, 0,     0,   1.0, 0.12, true, false,false,false, 1.0, "Old-school digital plate with Dirty artifacts: wide, metallic sheen" },
            { "Smooth Plate",    "VINTAGE",     17,   72, 0.30, erPlate,     0.30, 20,  6, 0.75, 0.66, 1, 0.25, modChorus,   0.70, 0.90, 7,   0.95, 0,     0,   0.5, 0.10, false,false,false,false, 0.0, "Modern, transparent plate: smooth decay at every size" },
            { "Smooth Room",     "VINTAGE",     14,   62, 0.25, erRoom,      0.65, 45,  5, 0.70, 0.62, 0, 0.0,  modChorus,   0.45, 0.80, 18,  1.00, 0,     0,   0.0, 0.08, false,false,false,false, 1.0, "Late-80s room / hall, clear and low coloration" },
            { "Smooth Random",   "VINTAGE",     20,  150, 0.15, erHall,      0.35, 80,  6, 0.74, 0.64, 0, 0.0,  modRandom,   0.70, 0.70, 9,   1.00, 0,     0,   0.0, 0.12, false,false,false,false,-0.5, "Random room / hall from tiny to huge: tight attack, smooth decay" },
            { "Nonlin",          "VINTAGE",     20,   80, 0.30, erNone,      0.00, 0,   3, 0.60, 0.40, 0, 0.0,  modChorus,   0.60, 1.00, 10,  1.00, 0,     0,   0.0, 0.00, false,false,true, false, -1.0, "Gated, reverse and nonlinear reverbs; ATTACK morphs the envelope" },
            { "Chaotic Hall",    "VINTAGE",     38,  142, 0.22, erHall,      0.45, 95,  4, 0.62, 0.55, 0, 0.0,  modChaotic,  1.00, 1.00, 12,  1.00, 0,     0,  -0.5, 0.30, false,true, false,false, 0.0, "Concert Hall with tape-echo wow & flutter: lush and warm" },
            { "Chaotic Chamber", "VINTAGE",     16,   70, 0.28, erChamber,   0.45, 50,  5, 0.70, 0.60, 0, 0.0,  modChaotic,  0.80, 0.90, 14,  1.00, 0,     0,  -0.5, 0.10, false,true, false,false, 0.5, "Dimensionless chamber with wow & flutter, subtle tape saturation" },
            { "Chaotic Neutral", "VINTAGE",     22,  110, 0.20, erNone,      0.00, 0,   6, 0.74, 0.64, 0, 0.0,  modChaotic,  0.70, 0.80, 6,   1.00, 0,     0,   0.0, 0.10, false,true, false,false, 0.5, "Colorless architecture with chaotic modulation: sounds like the input" },
            { "Cathedral",       "VINTAGE",     60,  190, 0.30, erHall,      0.35, 140, 6, 0.70, 0.62, 0, 0.0,  modEnsemble, 0.90, 0.60, 12,  1.10, 0,     0,   0.0, 0.45, false,false,false,false, 0.0, "Big but clear, realistic high-frequency rolloff, ensemble modulation" },
            { "Palace",          "VINTAGE",     26,  132, 0.18, erChamber,   0.55, 85,  6, 0.74, 0.64, 0, 0.0,  modChorus,   0.80, 0.80, 10,  1.00, 0,     0,   0.0, 0.15, false,false,false,false,-0.5, "80s room simulator, denser: open and realistic, room to cathedral" },
            // ---- STUDIO LEGENDS
            { "Steel Plate",     "STUDIO LEGENDS",22,  64, 0.45, erPlate,     0.25, 12,  6, 0.78, 0.66, 6, 0.55, modStill,    0.15, 0.50, 5,   0.75, 0,    60,   2.0, 0.04, false,false,false,false, 2.0, "Classic steel plate of the 50s: instant dense attack, dispersive shimmer, short lows" },
            { "First Digital",   "STUDIO LEGENDS",28,  110, 0.25, erHall,     0.40, 70,  4, 0.66, 0.58, 0, 0.0,  modEnsemble, 1.00, 0.70, 18,  1.05, 12000, 0,  -1.0, 0.15, false,false,false,true,  0.0, "The very first digital reverbs (mid-70s): dark, dense, rich ensemble movement" },
            { "Grain Hall",      "STUDIO LEGENDS",40,  150, 0.22, erHall,     0.50, 100, 4, 0.60, 0.54, 0, 0.0,  modChorus,   1.15, 0.75, 14,  1.05, 0,     0,  -0.5, 0.30, true, false,false,false, 0.0, "Late-70s digital hall: grainy chorused tail, the sound of the late 70s" },
            { "Studio Hall",     "STUDIO LEGENDS",42,  158, 0.22, erHall,     0.45, 105, 5, 0.70, 0.62, 0, 0.0,  modRandom,   0.85, 0.80, 9,   1.00, 0,     0,   0.5, 0.30, false,false,false,false,-0.5, "Mid-80s random hall: polished, wide, the pop and film reference" },
            { "Drum Ambience",   "STUDIO LEGENDS",10,   52, 0.30, erAmbience, 1.10, 55,  3, 0.58, 0.50, 0, 0.0,  modRandom,   0.50, 0.80, 20,  1.00, 0,    40,   0.5, 0.04, false,false,false,false, 2.5, "Early-80s ambience: dense early field that thickens drums and vocals" },
            { "Drum Nonlin",     "STUDIO LEGENDS",20,   80, 0.30, erNone,     0.00, 0,   4, 0.66, 0.40, 0, 0.0,  modRandom,   0.40, 1.00, 8,   1.00, 0,    50,   1.0, 0.00, false,false,true, false, -0.5, "Early-80s non-linear program: the gated drum sound, reverse at high ATTACK" },
            { "Modern Hall",     "STUDIO LEGENDS",46,  166, 0.22, erChamber,  0.45, 110, 7, 0.76, 0.66, 0, 0.0,  modRandom,   0.35, 0.60, 11,  1.00, 0,     0,   0.0, 0.25, false,false,false,false,-0.5, "Modern high-end hall: ultra dense, smooth, near-natural decay" },
            { "Echo Chamber",    "STUDIO LEGENDS",14,   60, 0.35, erChamber,  0.80, 50,  5, 0.70, 0.60, 0, 0.0,  modStill,    0.12, 0.40, 22,  1.15, 9500,  80,  0.0, 0.08, false,false,false,false, 1.0, "Live concrete echo chamber of the classic studios: speaker, room, mics" },
            { "Spring Tank",     "STUDIO LEGENDS",24,   46, 0.60, erNone,     0.00, 0,   1, 0.40, 0.30, 14,0.66, modChorus,   0.25, 1.60, 30,  0.80, 4800, 140,  1.0, 0.00, false,false,false,false, 0.5, "Spring tank: dispersive chirp and drip, bandwidth of the real springs" },
            // ---- ajouts 1.2.0 (famille VINTAGE, à la fin du tableau : index des anciens modes inchangés)
            { "Retro Chamber",   "VINTAGE",     14,   62, 0.25, erChamber,   0.55, 50,  4, 0.66, 0.60, 0, 0.0,  modEnsemble, 0.85, 0.85, 12,  1.00, 0,     0,   0.5, 0.10, false,false,false,false, 0.0, "Late-70s chamber, rebuilt: nested diffusion, lush even modulation, clean short decays", true, true, true },
            { "Retro Hall",      "VINTAGE",     40,  150, 0.22, erHall,      0.45, 100, 5, 0.66, 0.56, 0, 0.0,  modChorus,   1.00, 0.85, 10,  1.00, 0,     0,   0.5, 0.45, false,false,false,false, 0.0, "Mid-80s concert hall, rebuilt: open and spacious, less metallic, precise decay control", true, true, true },
        };
        return s;
    }
    inline int numModes() { return (int) specs().size(); }

    // égalisation de niveau : écart (dB) de chaque mode et de chaque couleur, mesuré au bruit rose avec les réglages par défaut
    // (tools/analyze table) ; appliqué au wet pour que changer de mode ou d'époque ne change pas le volume
    inline double levelTrimDb (int mode, int color)
    {
#ifdef LX_CALIBRATE
        juce::ignoreUnused (mode, color); return 0.0;
#else
        static const float t[][3] = {
#include "LevelTable.inc"
        };
        constexpr int n = (int) (sizeof (t) / sizeof (t[0]));
        return mode >= 0 && mode < n ? (double) t[mode][juce::jlimit (0, 2, color)] : 0.0;
#endif
    }
    inline const Spec& spec (int m) { return specs()[(size_t) juce::jlimit (0, numModes() - 1, m)]; }
    inline const char* colorName (int c) { return c == c1970s ? "1970s" : c == c1980s ? "1980s" : "NOW"; }

    //------------------------------------------------------------------ outils
    struct Rng   // xorshift, déterministe et sans allocation
    {
        uint32_t s = 0x9e3779b9u;
        explicit Rng (uint32_t seed = 1) : s (seed * 2654435761u + 0x6d2b79f5u) { if (s == 0) s = 1; }
        uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        double uni() { return (next() >> 8) * (1.0 / 16777216.0); }     // [0, 1)
        double bi()  { return uni() * 2.0 - 1.0; }                        // [-1, 1)
    };

    // réduction de bits à gain variable (comme les convertisseurs des machines d'époque) : on garde
    // `bits` bits de mantisse, troncature vers zéro (jamais de cycle limite, la queue n'est pas raccourcie)
    inline double mantissaTrunc (double x, int bits)
    {
        float f = (float) x;
        uint32_t u; std::memcpy (&u, &f, 4);
        u &= ~((1u << (23 - bits)) - 1u);
        std::memcpy (&f, &u, 4);
        return f;
    }

    // sinus d'une phase en tours (0..1), polynôme de degré 7 : erreur < 2e-4 (inaudible sur un LFO), bien plus rapide que std::sin
    inline double fastSin (double ph)
    {
        ph -= std::floor (ph);
        double x = ph < 0.5 ? ph : ph - 1.0;                  // [-0.5, 0.5)
        x = x > 0.25 ? 0.5 - x : (x < -0.25 ? -0.5 - x : x);  // repli sur [-0.25, 0.25]
        const double t = 2.0 * kPi * x, t2 = t * t;
        return t * (1.0 + t2 * (-1.0 / 6.0 + t2 * (1.0 / 120.0 + t2 * (-1.0 / 5040.0))));
    }

    inline double softSat (double x)                  // saturation bande douce (transparente à bas niveau)
    {
        const double h = 1.6, u = x / h;
        if (u > 3.0 || u < -3.0) return u > 0 ? h : -h;
        return h * u * (27.0 + u * u) / (27.0 + 9.0 * u * u);
    }

    // ligne à retard circulaire (taille puissance de 2, allouée une fois)
    struct Delay
    {
        std::vector<float> b;
        int mask = 0, w = 0, used = 0;
        void allocate (int maxLen) { int n = 1; while (n < maxLen + 8) n <<= 1; b.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; used = n; }
        void clear (int len)
        {
            int n = 1; while (n < len + 8) n <<= 1;
            n = juce::jmin (n, mask + 1);
            used = n;
            std::memset (b.data(), 0, sizeof (float) * (size_t) n);
            w = 0;
        }
        int  m() const { return used - 1; }
        void push (double x) { b[(size_t) w] = (float) x; w = (w + 1) & m(); }
        double at (int d) const { return b[(size_t) ((w - 1 - d) & m())]; }
        double linear (double d) const
        {
            const int i = (int) d; const double f = d - i;
            const double a = at (i), c = at (i + 1);
            return a + (c - a) * f;
        }
        double hermite (double d) const          // cubique de Hermite (4 points), pas de bosse au-dessus de 1
        {
            const int i = (int) d; const double f = d - i;
            const double xm = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
            const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }
    };

    // passe-tout de Schroeder (forme en treillis)
    // longueur réglable en continu : quand SIZE bouge, elle glisse échantillon par échantillon (lecture linéaire),
    // puis se cale sur un nombre entier d'échantillons (lecture exacte, sans aucune perte d'aigus)
    struct Allpass
    {
        Delay d; double g = 0.5, lenF = 1.0, step = 0.0, target = 1.0; int left = 0;
        Allpass* inner = nullptr;     // passe-tout imbriqué dans le retard (structure de Gardner) : reste un passe-tout
        void setLength (double L, bool snap, int steps = 16)
        {
            L = std::round (juce::jlimit (1.0, (double) d.m() - 3.0, L));
            if (snap) { lenF = target = L; left = 0; step = 0; return; }
            if (L == target) return;
            target = L; left = steps; step = (L - lenF) / steps;
        }
        double process (double x)
        {
            double z;
            if (left > 0) { lenF += step; if (--left == 0) lenF = target; }
            const int li = (int) lenF;
            if (lenF == (double) li) z = d.at (li - 1);
            else z = d.linear (lenF - 1.0);
            if (inner != nullptr) z = inner->process (z);
            const double v = x - g * z;
            d.push (v);
            return z + g * v;
        }
    };

    // passe-tout du 1er ordre (dispersion : plaque, ressort)
    struct Ap1
    {
        double a = 0.0, x1 = 0.0, y1 = 0.0;
        double process (double x) { const double y = a * x + x1 - a * y1; x1 = x; y1 = y; return y; }
    };

    // filtre d'état variable TPT (Simper) : passe-bas / passe-haut 2e ordre, réglable sans clic
    struct Svf
    {
        double g = 0, k = 1.41421356, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
        void set (double fc, double fs, double q = 0.70710678)
        {
            g = std::tan (kPi * juce::jlimit (5.0, 0.49 * fs, fc) / fs);
            k = 1.0 / q;
            a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        void reset() { ic1 = ic2 = 0; }
        void tick (double x, double& lp, double& hp)
        {
            const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
            lp = v2; hp = x - k * v1 - v2;
        }
    };

    // plateau du 1er ordre (inclinaison de sortie)
    struct Shelf1
    {
        double a = 0, z = 0, gain = 1;
        void set (double fc, double fs, double dB) { a = std::exp (-2.0 * kPi * fc / fs); gain = std::pow (10.0, dB / 20.0); }
        double process (double x) { z = (1 - a) * x + a * z; return z + gain * (x - z); }
    };

    // longueurs (ms, à SIZE 100 %) des passe-tout de boucle et des passe-tout imbriqués : tirées d'un générateur propre
    // au mode, pour que l'écran puisse recalculer exactement la longueur effective de la boucle
    inline void loopApLengths (int mode, double* outerMs, double* innerMs)
    {
        Rng ra (4321u + (uint32_t) mode * 131u);
        for (int i = 0; i < kLines; ++i) { outerMs[i] = 1.2 + 4.6 * ra.uni(); innerMs[i] = 0.35 + 0.95 * ra.uni(); }
    }
    // retard de groupe d'un passe-tout du 1er ordre (coefficient a) à la fréquence w (rad / échantillon)
    inline double ap1Delay (double a, double w) { return (1.0 - a * a) / std::max (1e-9, 1.0 + 2.0 * a * std::cos (w) + a * a); }

    //==========================================================================
    //  Cœur de la reverb (tourne à sa propre fréquence : hôte, ou réduite en 1970s)
    //==========================================================================
    struct Controls
    {
        double decay = 2.5, size = 0.5, attack = 0.5, earlyDiff = 0.7, lateDiff = 0.7;
        double modRate = 0.5, modDepth = 0.5;
        double bassMult = 1.2, bassXover = 500.0, highShelf = -4.0, highFreq = 6000.0;
    };

    class Core
    {
    public:
        static double maxLineSeconds() { double m = 0; for (auto& s : specs()) m = std::max (m, s.maxMs); return m * 0.001; }

        void allocate (double maxRate)
        {
            const int lineMax = (int) std::ceil (maxLineSeconds() * 1.12 * maxRate) + 64;
            for (auto& d : line) d.allocate (lineMax);
            for (auto& a : loopAp) a.d.allocate ((int) (0.012 * maxRate) + 8);
            for (auto& a : nestAp) a.d.allocate ((int) (0.004 * maxRate) + 8);
            for (int c = 0; c < 2; ++c)
            {
                hist[c].allocate ((int) (1.70 * maxRate));
                for (auto& a : inAp[c]) a.d.allocate ((int) (0.030 * maxRate) + 8);
                for (auto& a : erAp[c]) a.d.allocate ((int) (0.020 * maxRate) + 8);
            }
        }

        void configure (int modeIndex, int colorIndex, double rate)
        {
            mode = juce::jlimit (0, numModes() - 1, modeIndex);
            color = juce::jlimit (0, 2, colorIndex);
            fs = rate;
            const auto& S = spec (mode);
            Rng r (1234u + (uint32_t) mode * 97u);

            // longueurs de base : réparties en géométrique, décorrélées (±3,5 %), entrelacées gauche / droite
            for (int i = 0; i < kLines; ++i)
            {
                const double t = (double) i / (kLines - 1);
                baseLen[i] = S.minMs * std::pow (S.maxMs / S.minMs, t) * (1.0 + 0.035 * r.bi()) * 0.001;
            }
            static const int perm[kLines] = { 0, 9, 3, 12, 6, 15, 1, 10, 4, 13, 7, 14, 2, 11, 5, 8 };
            double tmp[kLines]; for (int i = 0; i < kLines; ++i) tmp[i] = baseLen[perm[i]];
            double sum = 0; for (int i = 0; i < kLines; ++i) { baseLen[i] = tmp[i]; sum += tmp[i]; }
            meanLen = sum / kLines;

            loopApLengths (mode, loopApMs, nestApMs);
            for (int i = 0; i < kLines; ++i)
            {
                line[i].clear ((int) std::ceil (S.maxMs * 0.00112 * fs) + 64);
                loopAp[i].d.clear ((int) (0.012 * fs) + 8);
                nestAp[i].d.clear ((int) (0.004 * fs) + 8);
                loopAp[i].inner = S.nested ? &nestAp[i] : nullptr;
                (void) r.uni();     // garde la suite des tirages identique aux versions précédentes
                for (auto& a : disp[i]) { a.x1 = a.y1 = 0; a.a = 0; }
                lpLow[i] = lpHigh[i] = 0.0;
                curLen[i] = -1.0;
                lfoPh[i] = r.uni();
                lfoRate[i] = 0.62 + 0.76 * r.uni();
                lfoAmp[i] = 0.65 + 0.7 * r.uni();
                if (S.evenMod) lfoAmp[i] = 0.9 + 0.2 * (double) ((i * 5) % kLines) / (kLines - 1);   // profondeur presque égale sur toutes les lignes
                rndA[i] = r.bi(); rndB[i] = r.bi(); rndPh[i] = r.uni();
                outSignL[i] = (i & 1) == 0 ? ((i & 2) ? -1.0 : 1.0) : ((i % 3) == 0 ? 0.35 : -0.35);
                outSignR[i] = (i & 1) == 1 ? ((i & 4) ? -1.0 : 1.0) : ((i % 3) == 1 ? 0.35 : -0.35);
                injSign[i] = (r.next() & 1) ? 1.0 : -1.0;
                fb[i] = 0.0; modHold[i] = 0.0; apY[i] = 0.0;
                microPh[i] = r.uni(); microRate[i] = 1.1 + 1.4 * r.uni(); microA[i] = r.bi(); microB[i] = r.bi();
                tapSgn1[i] = (r.next() & 1) ? 1.0 : -1.0; tapSgn2[i] = (r.next() & 1) ? 1.0 : -1.0;
                tapK1[i] = 0.33 + 0.08 * (i & 3) / 3.0; tapK2[i] = 0.64 + 0.10 * ((i >> 2) & 3) / 3.0;
            }
            for (int c = 0; c < 2; ++c)
            {
                hist[c].clear ((int) ((spec (mode).nonlin ? 1.65 : 0.80) * fs));
                for (int k = 0; k < 6; ++k) { inAp[c][k].d.clear ((int) (0.030 * fs) + 8); inApMs[c][k] = (2.2 + 9.5 * std::pow ((double) k / 5.0, 1.3)) * (1.0 + 0.11 * (c == 0 ? 1 : -1) * (k & 1 ? 1 : -1)); }
                for (int k = 0; k < 4; ++k) { erAp[c][k].d.clear ((int) (0.020 * fs) + 8); erApMs[c][k] = (1.1 + 4.2 * k) * (c == 0 ? 1.0 : 1.13); }
            }

            // réflexions précoces : motif propre au mode (gauche et droite différents)
            nTaps = 0;
            if (S.er != erNone)
            {
                int n = 16; double t0 = 0.004, t1 = 1.0, decayDb = 18.0, signP = 0.5;
                switch (S.er)
                {
                    case erRoom:     n = 18; t0 = 0.05; decayDb = 20; break;
                    case erHall:     n = 20; t0 = 0.12; decayDb = 12; break;
                    case erChamber:  n = 22; t0 = 0.03; decayDb = 14; break;
                    case erPlate:    n = 14; t0 = 0.02; decayDb = 10; break;
                    case erAmbience: n = 24; t0 = 0.03; decayDb = 16; break;
                    case erDiscrete: n = 8;  t0 = 0.12; decayDb = 9;  signP = 0.3; break;
                    default: break;
                }
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < n; ++k)
                    {
                        const double u = (k + 0.15 + 0.7 * r.uni()) / n;
                        const double t = t0 + (t1 - t0) * std::pow (u, S.er == erHall ? 1.25 : 1.0);
                        auto& tp = taps[nTaps++];
                        tp.ch = c; tp.pos = t; tp.jit = r.bi();
                        tp.g = std::pow (10.0, -decayDb * t / 20.0) * (0.75 + 0.25 * r.uni()) * (r.uni() < signP ? -1.0 : 1.0);
                        tp.cross = S.er == erDiscrete ? 0.0 : 0.22 * r.uni();
                    }
                double e = 0; for (int k = 0; k < nTaps; ++k) e += taps[k].g * taps[k].g;
                tapNorm = 1.0 / std::sqrt (std::max (1e-9, e * 0.5));
            }

            // montée étalée (ATTACK) : 12 prises de forme fixe, la durée suit ATTACK et SIZE en continu
            {
                double wsum = 0;
                for (int k = 0; k < kSmear; ++k)
                {
                    const double u = (k + 0.5) / kSmear;
                    smearK[k] = u * (0.92 + 0.16 * ((k * 7919) % 13) / 13.0);
                    smearW[k] = std::sin (kPi * std::pow (u, 0.7));          // montée puis relâche (fondu en cloche)
                    wsum += smearW[k] * smearW[k];
                }
                const double nrm = 1.0 / std::sqrt (wsum);
                for (int k = 0; k < kSmear; ++k) smearW[k] *= nrm * ((k & 1) ? -1.0 : 1.0);
            }

            // non linéaire : prises denses dans l'histoire de l'entrée
            if (S.nonlin)
            {
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < kNl; ++k)
                    {
                        nl[c][k].u = juce::jlimit (0.0, 1.0, (k + 0.5 + 0.45 * r.bi()) / kNl);
                        nl[c][k].sign = (r.uni() < 0.5 ? -1.0 : 1.0) * (0.7 + 0.3 * r.uni());
                    }
                for (int c = 0; c < 2; ++c)                 // rang aléatoire : la densité (SIZE) allume ou éteint les prises en fondu
                {
                    for (int k = 0; k < kNl; ++k) nl[c][k].rank = k;
                    for (int k = kNl - 1; k > 0; --k) { const int j = (int) (r.uni() * (k + 1)); std::swap (nl[c][k].rank, nl[c][j].rank); }
                }
            }

            // qualité selon l'époque
            qBits = 0;
            if (color == c1970s) qBits = 11;
            if (color == c1980s) qBits = 13;
            if (S.dirty || S.sanct) qBits = qBits == 0 ? 10 : std::min (qBits, 9);
            nInDiff = juce::jlimit (0, 6, S.inDiff);          // 6 diffuseurs d'entrée au plus (taille du tableau)
            nDisp = juce::jlimit (0, 16, S.disp);
            modStep = color == c1970s ? 16 : color == c1980s ? 8 : 1;
            if (S.dirty) modStep = std::max (modStep, 32);
            cubic = color == cNow && ! S.dirty;
            modCount = 0;
            wowPh = 0; flutPh = 0.3; wowA = r.bi(); wowB = r.bi(); wowRph = 0;
            subCount = 0;
            ctlInit = false;
            erPh = 0.0;
            jitter = Rng (77u + (uint32_t) mode);
            freezeAmt = freezeT;
        }

        void setControls (const Controls& c) { ctl = c; }
        void setFreeze (bool on) { freezeT = on ? 1.0 : 0.0; }

        // un échantillon stéréo à la fréquence du cœur
        void process (double inL, double inR, double& outL, double& outR)
        {
            const auto& S = spec (mode);
            hist[0].push (inL); hist[1].push (inR);
            if (subCount-- <= 0) { subCount = 15; update(); }

            //------------------------------------------------ non linéaire (gate / reverse)
            if (S.nonlin)
            {
                double y[2] = { 0, 0 };
                for (int c = 0; c < 2; ++c)
                {
                    double acc = 0;
                    if (c == 0)
                    {
                        nlLenCur += (nlLen - nlLenCur) * lenGlide;
                        nlMoving = std::abs (nlLen - nlLenCur) > 1.0e-3;
                        if (! nlMoving) nlLenCur = nlLen;
                    }
                    for (int k = 0; k < kNl; ++k)
                    {
                        auto& t = nl[c][k];
                        t.g += t.gI;
                        if (t.g == 0.0 && t.gI == 0.0) continue;
                        const double dd = juce::jlimit (0.0, (double) hist[c].m() - 4, t.u * nlLenCur);
                        acc += (nlMoving ? hist[c].hermite (dd) : hist[c].at ((int) (dd + 0.5))) * t.g;
                    }
                    y[c] = acc;
                }
                double l = y[0], rr = y[1];
                for (int k = 0; k < 2; ++k) { l = erAp[0][k].process (l); rr = erAp[1][k].process (rr); }
                // un soupçon de queue diffuse pour lier les prises
                double late[2]; fdn (l * 0.25, rr * 0.25, late);
                outL = (l + late[0] * 0.35) * trimG; outR = (rr + late[1] * 0.35) * trimG;
                return;
            }

            //------------------------------------------------ réflexions précoces
            double er[2] = { 0, 0 };
            if (nTaps > 0)
            {
                if (S.er == erAmbience) { erPh += erRate; if (erPh > 1.0) erPh -= 1.0; }
                erSpanCur += (erSpan - erSpanCur) * lenGlide;
                const bool erMoving = std::abs (erSpan - erSpanCur) > 1.0e-3;
                if (! erMoving) erSpanCur = erSpan;
                for (int k = 0; k < nTaps; ++k)
                {
                    const auto& t = taps[k];
                    double d = t.pos * erSpanCur;
                    if (S.er == erAmbience) d *= 1.0 + 0.06 * fastSin (erPh + 0.37 * t.jit) * (0.5 + 0.5 * t.jit);
                    // réflexions fixes : retard entier (aucune perte d'aigus) ; Ambience (réflexions mobiles) : cubique
                    const double dd = juce::jlimit (1.0, (double) hist[t.ch].m() - 4, d);
                    const double v = (S.er == erAmbience || erMoving) ? hist[t.ch].hermite (dd) : hist[t.ch].at ((int) (dd + 0.5));
                    er[t.ch] += t.g * v * (1.0 - t.cross);
                    er[1 - t.ch] += t.g * v * t.cross;
                }
                for (int c = 0; c < 2; ++c)
                {
                    double x = er[c] * tapNorm;
                    for (int k = 0; k < 4; ++k) x = erAp[c][k].process (x);
                    er[c] = x;
                }
            }

            //------------------------------------------------ injection tardive : montée étalée (ATTACK)
            double inj[2];
            for (int c = 0; c < 2; ++c)
            {
                if (c == 0)
                {
                    smearSpanCur += (smearSpan - smearSpanCur) * lenGlide;
                    smearMoving = std::abs (smearSpan - smearSpanCur) > 1.0e-3;
                    if (! smearMoving) smearSpanCur = smearSpan;
                    smearBlend = juce::jlimit (0.0, 1.0, smearSpanCur / (0.004 * fs));      // ATTACK ~0 : injection directe, sans saut
                }
                const double direct = hist[c].at (0);
                if (smearBlend <= 0.0) inj[c] = direct;
                else
                {
                    double acc = 0;
                    for (int k = 0; k < kSmear; ++k)
                    {
                        const double dd = smearSpanCur * smearK[k];
                        acc += (smearMoving ? hist[c].hermite (dd) : hist[c].at ((int) (dd + 0.5))) * smearW[k];
                    }
                    inj[c] = direct + (acc - direct) * smearBlend;
                }
                for (int k = 0; k < nInDiff; ++k) inj[c] = inAp[c][k].process (inj[c]);
            }
            // un peu de réflexions dans la queue (densité initiale)
            inj[0] += er[0] * 0.3; inj[1] += er[1] * 0.3;

            double late[2];
            fdn (inj[0], inj[1], late);

            erLevel += erLevelI; lateLevel += lateLevelI;
            outL = (er[0] * erLevel + late[0] * lateLevel) * trimG;
            outR = (er[1] * erLevel + late[1] * lateLevel) * trimG;
        }

        double rate() const { return fs; }

    private:
        //------------------------------------------------ boucle FDN
        void fdn (double injL, double injR, double* out)
        {
            const auto& S = spec (mode);
            double y[kLines];

            // modulation (pas grossier en 1970s / 1980s / Dirty)
            const bool stepMod = modStep > 1;
            const bool doMod = ! stepMod || (modCount-- <= 0);
            if (stepMod && doMod) modCount = modStep - 1;
            const double dtMod = (double) (stepMod ? modStep : 1) / fs;
            if (S.chaotic && doMod)
            {
                wowPh += wowRate * dtMod;      if (wowPh >= 1.0) wowPh -= 1.0;
                flutPh += flutRate * dtMod;    if (flutPh >= 1.0) flutPh -= 1.0;
                wowRph += wowRate * 0.37 * dtMod;
                if (wowRph >= 1.0) { wowRph -= 1.0; wowA = wowB; wowB = jitter.bi(); }
            }

            for (int i = 0; i < kLines; ++i)
            {
                // longueur lissée (SIZE glisse sans clic, comme une bande qu'on accélère)
                curLen[i] += (tgtLen[i] - curLen[i]) * lenGlide;
                if (doMod)
                {
                    double m = 0.0;
                    lfoPh[i] += modRateHz * lfoRate[i] * dtMod; if (lfoPh[i] >= 1.0) lfoPh[i] -= 1.0;
                    switch (S.mod)
                    {
                        case modChorus:   m = fastSin (lfoPh[i]); break;
                        case modEnsemble: m = 0.55 * fastSin (lfoPh[i]) + 0.30 * fastSin (lfoPh[i] * 2.31 + 0.13 * i) + 0.15 * fastSin (lfoPh[i] * 4.17 + 0.29 * i); break;
                        case modRandom:
                        {
                            rndPh[i] += modRateHz * lfoRate[i] * 2.2 * dtMod;
                            if (rndPh[i] >= 1.0) { rndPh[i] -= 1.0; rndA[i] = rndB[i]; rndB[i] = jitter.bi(); }
                            const double t = 0.5 - 0.5 * std::cos (kPi * rndPh[i]);
                            m = rndA[i] + (rndB[i] - rndA[i]) * t;
                            break;
                        }
                        case modChaotic:
                        {
                            const double tw = 0.5 - 0.5 * std::cos (kPi * wowRph);
                            m = 0.55 * (wowA + (wowB - wowA) * tw) + 0.25 * fastSin (wowPh) + 0.08 * fastSin (flutPh)
                              + 0.25 * fastSin (lfoPh[i]);
                            break;
                        }
                        default: m = 0.25 * fastSin (lfoPh[i]); break;
                    }
                    double md = m * modDepthSmp * lfoAmp[i];
                    // décorrélation permanente (≈ 1 centième de demi-ton) : casse les résonances fixes de la boucle, même MOD DEPTH à 0
                    microPh[i] += microRate[i] * dtMod;
                    if (microPh[i] >= 1.0) { microPh[i] -= 1.0; microA[i] = microB[i]; microB[i] = jitter.bi(); }
                    md += (microA[i] + (microB[i] - microA[i]) * (0.5 - 0.5 * fastSin (0.25 + 0.5 * microPh[i]))) * microSmp;
                    if (color == c1980s) md += jitter.bi() * 0.06;                     // modulation « sombre et bruitée »
                    if (color == c1970s) md = std::round (md * 4.0) * 0.25;            // pas de 1/4 d'échantillon
                    modHold[i] = md;
                }
                const double d = juce::jlimit (2.0, (double) line[i].m() - 4.0, curLen[i] + modHold[i]);
                const bool lossless = cubic || freezeAmt > 0.5;    // FREEZE : interpolation sans perte quelle que soit l'époque (sinon la boucle s'éteint)
                if (lossless && std::abs (tgtLen[i] - curLen[i]) > 0.5)
                {
                    // SIZE en mouvement rapide : cubique (le passe-tout ferait des transitoires à chaque échantillon franchi) ;
                    // l'état du passe-tout suit, pour reprendre sans saut quand la taille se pose
                    y[i] = line[i].hermite (d); apY[i] = y[i];
                }
                else if (lossless)
                {
                    // NOW : interpolation passe-tout (Thiran 1er ordre, fraction dans [0,5 ; 1,5[) : gain exactement 1 à toutes
                    // les fréquences, donc aucune perte d'aigus cumulée à chaque passage dans la boucle
                    const int di = (int) (d - 0.5);
                    const double fr = d - di, a = (1.0 - fr) / (1.0 + fr);
                    const double v = a * line[i].at (di) + line[i].at (di + 1) - a * apY[i];
                    apY[i] = v; y[i] = v;
                }
                else { y[i] = line[i].linear (d); apY[i] = y[i]; }   // 1970s / 1980s / Dirty : interpolation linéaire (le grain sombre d'époque)
            }

            // sortie stéréo : fin de chaque ligne + deux prises internes (densité d'échos ×3, sans toucher au déclin)
            double oL = 0, oR = 0;
            for (int i = 0; i < kLines; ++i)
            {
                const double v = y[i] + 0.55 * tapSgn1[i] * line[i].linear (curLen[i] * tapK1[i]) + 0.45 * tapSgn2[i] * line[i].linear (curLen[i] * tapK2[i]);
                oL += outSignL[i] * v; oR += outSignR[i] * v;
            }
            out[0] = oL * outNorm; out[1] = oR * outNorm;

            // amortissement en 3 bandes + diffusion dans la boucle + dispersion
            for (int i = 0; i < kLines; ++i)
            {
                double x = y[i];
                gLow[i] += gLowI[i]; gMid[i] += gMidI[i]; gHigh[i] += gHighI[i];
                lpLow[i] += (x - lpLow[i]) * cLow;
                x = gLow[i] * lpLow[i] + gMid[i] * (x - lpLow[i]);
                lpHigh[i] += (x - lpHigh[i]) * cHigh;
                x = lpHigh[i] + gHigh[i] * (x - lpHigh[i]);
                x = loopAp[i].process (x);      // toujours traité : à diffusion nulle c'est un simple retard (pas de saut de longueur)
                for (int k = 0; k < nDisp; ++k) x = disp[i][(size_t) k].process (x);
                if (S.chaotic) x = softSat (x);
                y[i] = x;
            }

            // matrice de Hadamard 16 (transformée rapide, orthonormée)
            for (int h = 1; h < kLines; h <<= 1)
                for (int i = 0; i < kLines; i += h << 1)
                    for (int j = i; j < i + h; ++j)
                    {
                        const double a = y[j], b = y[j + h];
                        y[j] = a + b; y[j + h] = a - b;
                    }
            injGain += injGainI;
            for (int i = 0; i < kLines; ++i)
            {
                double v = y[i] * 0.25 + ((i & 1) == 0 ? injL : injR) * injSign[i] * injGain;
                if (qBits > 0 && freezeAmt < 0.5) v = mantissaTrunc (v, qBits);   // en FREEZE : pas de troncature (elle viderait la boucle)
                line[i].push (v);
            }
        }

        //------------------------------------------------ coefficients (toutes les 16 échantillons)
        void update()
        {
            const auto& S = spec (mode);
            const auto& c = ctl;
            const double sizeF = S.sizeLo + (1.0 - S.sizeLo) * juce::jlimit (0.0, 1.0, c.size);

            for (int i = 0; i < kLines; ++i)
            {
                tgtLen[i] = baseLen[i] * sizeF * fs;
                if (! ctlInit) curLen[i] = tgtLen[i];
            }
            microSmp = 0.00018 * fs;
            lenGlide = 1.0 - std::exp (-1.0 / (0.09 * fs));

            // diffusion (avant le RT60 : les passe-tout de la boucle allongent le tour de boucle)
            apG = S.loopAp * juce::jlimit (0.0, 1.0, c.lateDiff);
            const double apScale = std::sqrt (sizeF);
            const double w1k = 2.0 * kPi * 1000.0 / fs;
            const double dispD = nDisp * ap1Delay (-S.dispG, w1k);
            for (int i = 0; i < kLines; ++i)
            {
                loopAp[i].g = apG;
                loopAp[i].setLength (loopApMs[i] * 0.001 * fs * apScale, ! ctlInit);
                nestAp[i].g = 0.42 + 0.18 * juce::jlimit (0.0, 1.0, c.lateDiff);
                nestAp[i].setLength (nestApMs[i] * 0.001 * fs * apScale, ! ctlInit);
                for (int k = 0; k < nDisp; ++k) disp[i][(size_t) k].a = -S.dispG;
            }
            const double gIn = S.inDiffMax * juce::jlimit (0.0, 1.0, c.lateDiff);
            const double gEr = 0.72 * juce::jlimit (0.0, 1.0, c.earlyDiff);
            for (int ch = 0; ch < 2; ++ch)
            {
                for (int k = 0; k < 6; ++k) { inAp[ch][k].g = gIn * (k < 2 ? 1.0 : 0.85); inAp[ch][k].setLength (inApMs[ch][k] * 0.001 * fs * apScale, ! ctlInit); }
                for (int k = 0; k < 4; ++k) { erAp[ch][k].g = gEr; erAp[ch][k].setLength (erApMs[ch][k] * 0.001 * fs * apScale, ! ctlInit); }
            }

            // RT60 exact par bande pour chaque ligne : longueur effective du tour = ligne + passe-tout de boucle (+ imbriqué) + dispersion
            const double T = std::max (0.05, c.decay);
            const double Tlow = T * juce::jlimit (0.1, 6.0, c.bassMult * S.bassTilt);
            double effSum = 0.0, eff[kLines];
            for (int i = 0; i < kLines; ++i)
            {
                eff[i] = std::max (1.0, curLen[i]) + loopAp[i].target + (S.nested ? nestAp[i].target : 0.0) + dispD;
                effSum += eff[i];
            }
            const double meanSmp = effSum / kLines;
            // FREEZE : la boucle devient presque sans perte (≈ 10 min de déclin) et l'entrée se ferme, en fondu de 25 ms
            freezeAmt += juce::jlimit (-16.0 / (0.025 * fs), 16.0 / (0.025 * fs), freezeT - freezeAmt);
            const double fz = S.nonlin ? 0.0 : freezeAmt;
            for (int i = 0; i < kLines; ++i)
            {
                const double L = eff[i];
                const double sec = L / fs;
                gMidT[i] = std::pow (10.0, -3.0 * sec / T);
                gLowT[i] = std::pow (10.0, -3.0 * sec / Tlow);
                // HIGH SHELF : atténuation par passage (ramenée à la longueur du tour) + absorption propre du mode
                const double perPass = c.highShelf * (L / meanSmp);
                const double air = -S.hfAir * sec * (c.highFreq < 8000.0 ? 1.0 : 8000.0 / c.highFreq);
                gHighT[i] = std::pow (10.0, (perPass + air) / 20.0);
                if (fz > 0.0)
                {
                    const double hold = std::pow (10.0, -3.0 * sec / 600.0);
                    gMidT[i] += (hold - gMidT[i]) * fz; gLowT[i] += (hold - gLowT[i]) * fz; gHighT[i] += (1.0 - gHighT[i]) * fz;
                }
            }
            cLow  = 1.0 - std::exp (-2.0 * kPi * juce::jlimit (20.0, 0.45 * fs, c.bassXover) / fs);
            cHigh = 1.0 - std::exp (-2.0 * kPi * juce::jlimit (200.0, 0.45 * fs, c.highFreq) / fs);

            // modulation
            modRateHz = juce::jlimit (0.01, 12.0, c.modRate) * S.modRate;
            modDepthSmp = juce::jlimit (0.0, 1.0, c.modDepth) * S.modDepth * 0.0016 * fs * (0.5 + 0.5 * sizeF);
            wowRate = 0.6 + 0.6 * modRateHz; flutRate = 5.5 + 2.0 * modRateHz;

            // ATTACK : niveau des réflexions et montée de la queue
            const double a = juce::jlimit (0.0, 1.0, c.attack);
            erSpan = S.erMs * 0.001 * fs * (0.35 + 0.65 * sizeF);
            if (! ctlInit) erSpanCur = erSpan;
            erRate = 0.27 / fs;
            erLevelT = S.erGain * (1.0 - 0.8 * a);
            lateLevelT = S.er == erAmbience ? (0.15 + 0.85 * a) : 1.0;
            // montée étalée limitée à 40 % du DECAY : un déclin court reste court, même avec beaucoup d'ATTACK
            smearSpan = juce::jlimit (0.0, (double) hist[0].m() - 8.0, std::min (a * S.build * (0.4 + 0.6 * sizeF), 0.4 * T) * fs);
            if (! ctlInit) smearSpanCur = smearSpan;

            // non linéaire : longueur = DECAY (0,03 à 1,6 s), densité = SIZE, enveloppe = ATTACK
            if (S.nonlin)
            {
                nlLen = juce::jlimit (0.03, 1.6, c.decay * 0.35) * fs;            // longueur du gate : glisse échantillon par échantillon
                if (! ctlInit) nlLenCur = nlLen;
                const double countF = 12.0 + (kNl - 12) * (1.0 - 0.8 * juce::jlimit (0.0, 1.0, c.size));
                double e2 = 0;
                for (int ch = 0; ch < 2; ++ch)
                    for (int k = 0; k < kNl; ++k)
                    {
                        auto& t = nl[ch][k];
                        const double u = t.u;
                        const double act = juce::jlimit (0.0, 1.0, countF - t.rank);
                        double env;
                        if (a < 0.5) { const double b = a * 2.0; env = (1.0 - b) * 1.0 + b * (1.0 - u * 0.85); }    // gate plat -> déclin tronqué
                        else          { const double b = (a - 0.5) * 2.0; env = (1.0 - b) * (1.0 - u * 0.85) + b * (0.08 + 0.92 * u * u); }  // -> reverse
                        if (u > 0.94) env *= (1.0 - u) / 0.06;             // fin du gate sans clic
                        t.gT = env * t.sign * act;
                        e2 += t.gT * t.gT;
                    }
                const double nrm = 1.0 / std::sqrt (std::max (1e-9, e2 * 0.5));
                for (int ch = 0; ch < 2; ++ch)
                    for (int k = 0; k < kNl; ++k)
                    {
                        auto& t = nl[ch][k];
                        t.gT *= nrm;
                        if (! ctlInit) { t.g = t.gT; t.gI = 0.0; }
                        else t.gI = (t.gT - t.g) / 16.0;           // rampe sur les 16 échantillons suivants
                    }
            }

            // niveaux : énergie d'injection compensée (le niveau du wet suit à peu près le DECAY, sans exploser)
            double gm = 0; for (int i = 0; i < kLines; ++i) gm += gMidT[i] * gMidT[i]; gm /= kLines;
            injGainT = 0.5 * std::sqrt (std::max (0.02, 1.0 - gm)) * std::pow (std::max (0.1, T), 0.25);
            if (fz > 0.0)
            {
                // l'énergie d'injection a été calculée sur les gains de FREEZE : on reprend celle du déclin réglé, puis on ferme l'entrée
                double gm0 = 0; for (int i = 0; i < kLines; ++i) { const double g0 = std::pow (10.0, -3.0 * (eff[i] / fs) / T); gm0 += g0 * g0; } gm0 /= kLines;
                injGainT = 0.5 * std::sqrt (std::max (0.02, 1.0 - gm0)) * std::pow (std::max (0.1, T), 0.25) * (1.0 - fz);
                erLevelT *= 1.0 - fz;
            }
            // tous les gains glissent en rampe sur les 16 échantillons suivants : DECAY, ATTACK et SIZE s'automatisent sans paliers
            const double inv = 1.0 / 16.0;
            for (int i = 0; i < kLines; ++i)
            {
                if (! ctlInit) { gLow[i] = gLowT[i]; gMid[i] = gMidT[i]; gHigh[i] = gHighT[i]; }
                gLowI[i] = (gLowT[i] - gLow[i]) * inv; gMidI[i] = (gMidT[i] - gMid[i]) * inv; gHighI[i] = (gHighT[i] - gHigh[i]) * inv;
            }
            if (! ctlInit) { injGain = injGainT; erLevel = erLevelT; lateLevel = lateLevelT; }
            injGainI = (injGainT - injGain) * inv; erLevelI = (erLevelT - erLevel) * inv; lateLevelI = (lateLevelT - lateLevel) * inv;
            outNorm = 0.5 / std::sqrt (1.0 + 0.55 * 0.55 + 0.45 * 0.45);
            trimG = std::pow (10.0, (S.trim - 3.0) / 20.0);
            ctlInit = true;
        }

        //------------------------------------------------ état
        int mode = 0, color = 2;
        double fs = 48000.0;
        Controls ctl;
        bool ctlInit = false;

        Delay line[kLines];
        Allpass loopAp[kLines], nestAp[kLines];
        double nestApMs[kLines] {};
        double freezeT = 0.0, freezeAmt = 0.0;
        std::array<Ap1, 16> disp[kLines];
        double loopApMs[kLines] {}, baseLen[kLines] {}, tgtLen[kLines] {}, curLen[kLines] {};
        double gLow[kLines] {}, gMid[kLines] {}, gHigh[kLines] {}, lpLow[kLines] {}, lpHigh[kLines] {};
        double lfoPh[kLines] {}, lfoRate[kLines] {}, lfoAmp[kLines] {}, rndA[kLines] {}, rndB[kLines] {}, rndPh[kLines] {};
        double outSignL[kLines] {}, outSignR[kLines] {}, injSign[kLines] {}, fb[kLines] {}, modHold[kLines] {}, apY[kLines] {};
        double microPh[kLines] {}, microRate[kLines] {}, microA[kLines] {}, microB[kLines] {}, tapSgn1[kLines] {}, tapSgn2[kLines] {};
        double tapK1[kLines] {}, tapK2[kLines] {};
        double microSmp = 5.0;
        double meanLen = 0.05, lenGlide = 0.001, cLow = 0.05, cHigh = 0.5, apG = 0.5;
        double modRateHz = 0.5, modDepthSmp = 10, wowRate = 1, flutRate = 6, wowPh = 0, flutPh = 0, wowRph = 0, wowA = 0, wowB = 0;
        double injGain = 0.3, injGainT = 0.3, injGainI = 0, outNorm = 0.5, trimG = 1.0;
        double gLowT[kLines] {}, gMidT[kLines] {}, gHighT[kLines] {}, gLowI[kLines] {}, gMidI[kLines] {}, gHighI[kLines] {};
        double erLevelT = 0.5, lateLevelT = 1.0, erLevelI = 0, lateLevelI = 0;
        int qBits = 0;
        int modStep = 1, modCount = 0, subCount = 0, nInDiff = 4, nDisp = 0;
        bool cubic = true;
        Rng jitter;

        Delay hist[2];
        Allpass inAp[2][6], erAp[2][4];
        double inApMs[2][6] {}, erApMs[2][4] {};

        struct Tap { int ch = 0; double pos = 0, g = 0, jit = 0, cross = 0; };
        Tap taps[64];
        int nTaps = 0;
        double tapNorm = 1.0, erSpan = 1000, erSpanCur = 1000, erRate = 0, erPh = 0, erLevel = 0.5, lateLevel = 1.0;

        static constexpr int kSmear = 12;
        double smearW[kSmear] {}, smearK[kSmear] {}, smearSpan = 0, smearSpanCur = 0, smearBlend = 0;
        bool smearMoving = false;

        static constexpr int kNl = 96;
        struct NlTap { double u = 0, g = 0, gT = 0, gI = 0, sign = 1; int rank = 0; };
        NlTap nl[2][kNl];
        double nlLen = 10000, nlLenCur = 10000;
        bool nlMoving = false;
    };

    //==========================================================================
    //  Moteur : cœur + rééchantillonnage d'époque (1970s : ~22-24 kHz, 10 kHz de bande)
    //==========================================================================
    class Engine
    {
    public:
        void prepare (double hostRate)
        {
            fsHost = hostRate;
            D = juce::jmax (1, (int) std::lround (hostRate / 23000.0));
            core.allocate (hostRate);
            const double coreRate = hostRate / D;
            const double fStop = 0.495 * coreRate, fPass = std::min (10000.0, fStop * 0.86);
            auto co = juce::dsp::FilterDesign<double>::designIIRLowpassHighOrderEllipticMethod (
                          0.5 * (fPass + fStop), hostRate, (fStop - fPass) / hostRate, -0.05, -82.0);
            nb = juce::jmin ((int) co.size(), kMaxBq);
            for (int k = 0; k < nb; ++k)
            {
                const auto* c = co[k]->getRawCoefficients();      // b0 b1 b2 a1 a2 (normalisés) ou b0 b1 a1 (1er ordre)
                if (co[k]->coefficients.size() >= 5) for (int j = 0; j < 5; ++j) bq[k][j] = c[j];
                else { bq[k][0] = c[0]; bq[k][1] = c[1]; bq[k][2] = 0.0; bq[k][3] = c[2]; bq[k][4] = 0.0; }
            }
        }

        void configure (int mode, int color)
        {
            curMode = mode; curColor = color;
            decim = color == c1970s && D > 1;
            core.configure (mode, color, decim ? fsHost / D : fsHost);
            std::memset (zDown, 0, sizeof (zDown)); std::memset (zUp, 0, sizeof (zUp));
            phase = 0; hold[0] = hold[1] = 0;
            aperture = spec (mode).aperture && color != cNow;
            levelG = std::pow (10.0, levelTrimDb (mode, color) / 20.0);
            // fréquence du plateau toujours sous Nyquist (l'écran calcule la réponse impulsionnelle à 12 kHz)
            for (auto& b : apert) b.highShelf (std::min (color == c1970s ? 7000.0 : 11000.0, 0.42 * fsHost), fsHost, color == c1970s ? 3.0 : 2.2);
        }

        void setControls (const Controls& c) { core.setControls (c); }
        void setFreeze (bool on) { core.setFreeze (on); }

        void process (double inL, double inR, double& outL, double& outR)
        {
            processRaw (inL, inR, outL, outR);
            if (aperture) { outL = apert[0].process (outL); outR = apert[1].process (outR); }
            outL *= levelG; outR *= levelG;
        }

        int mode() const { return curMode; }
        int color() const { return curColor; }

    private:
        // filtre d'ouverture (aperture) : plateau d'aigus fixe qui compense la perte du bloqueur d'ordre zéro des convertisseurs
        // d'époque (sinus cardinal) ; 1970s : +3 dB vers 7 kHz (cœur à ~24 kHz), 1980s : +2,2 dB vers 11 kHz
        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void highShelf (double fc, double fs, double dB)
            {
                const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * fc / fs, cw = std::cos (w), al = std::sin (w) / std::sqrt (2.0);
                const double sa = 2.0 * std::sqrt (A) * al, a0 = (A + 1) - (A - 1) * cw + sa;
                b0 = A * ((A + 1) + (A - 1) * cw + sa) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0; b2 = A * ((A + 1) + (A - 1) * cw - sa) / a0;
                a1 = 2 * ((A - 1) - (A + 1) * cw) / a0; a2 = ((A + 1) - (A - 1) * cw - sa) / a0; z1 = z2 = 0;
            }
            double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        };
        Biquad apert[2];
        bool aperture = false;
        double levelG = 1.0;

        void processRaw (double inL, double inR, double& outL, double& outR)
        {
            if (! decim) { core.process (inL, inR, outL, outR); return; }
            const double dl = biquads (zDown[0], inL), dr = biquads (zDown[1], inR);
            double yl = 0, yr = 0;
            if (phase == 0)
            {
                core.process (dl, dr, yl, yr);
                yl *= D; yr *= D;
            }
            phase = (phase + 1) % D;
            outL = biquads (zUp[0], yl);
            outR = biquads (zUp[1], yr);
        }

        static constexpr int kMaxBq = 12;
        double biquads (double (*z)[2], double x)
        {
            for (int k = 0; k < nb; ++k)          // forme directe transposée II
            {
                const double* c = bq[k];
                const double y = c[0] * x + z[k][0];
                z[k][0] = c[1] * x - c[3] * y + z[k][1];
                z[k][1] = c[2] * x - c[4] * y;
                x = y;
            }
            return x;
        }
        Core core;
        double fsHost = 48000.0;
        int D = 2, phase = 0, nb = 0, curMode = 0, curColor = 2;
        bool decim = false;
        double bq[kMaxBq][5] {};
        double zDown[2][kMaxBq][2] {}, zUp[2][kMaxBq][2] {};
        double hold[2] {};
    };

    //------------------------------------------------------------------ courbe de déclin affichée (RT60 selon la fréquence)
    // calcul exact pour la ligne moyenne : réponse des deux filtres de la boucle (1er ordre) à la fréquence f
    inline double meanLineSeconds (int mode, double size)
    {
        const auto& S = spec (mode);
        const double sizeF = S.sizeLo + (1.0 - S.sizeLo) * juce::jlimit (0.0, 1.0, size);
        double s = 0; Rng r (1234u + (uint32_t) mode * 97u);
        for (int i = 0; i < kLines; ++i) { const double t = (double) i / (kLines - 1); s += S.minMs * std::pow (S.maxMs / S.minMs, t) * (1.0 + 0.035 * r.bi()) * 0.001; }
        // longueur EFFECTIVE du tour de boucle (comme le moteur) : + passe-tout de boucle (+ imbriqué) + dispersion
        double oMs[kLines], iMs[kLines]; loopApLengths (mode, oMs, iMs);
        double ap = 0; for (int i = 0; i < kLines; ++i) ap += oMs[i] + (S.nested ? iMs[i] : 0.0);
        const double disp = juce::jlimit (0, 16, S.disp) * ap1Delay (-S.dispG, 2.0 * kPi * 1000.0 / 48000.0) / 48000.0;
        return s / kLines * sizeF + ap / kLines * 0.001 * std::sqrt (sizeF) + disp;
    }

    inline double rt60At (double f, int mode, const Controls& c, double meanSec, double fs = 48000.0)
    {
        const auto& S = spec (mode);
        const double T = std::max (0.05, c.decay), Tl = T * juce::jlimit (0.1, 6.0, c.bassMult * S.bassTilt);
        const double gM = std::pow (10.0, -3.0 * meanSec / T), gL = std::pow (10.0, -3.0 * meanSec / Tl);
        const double air = -S.hfAir * meanSec * (c.highFreq < 8000.0 ? 1.0 : 8000.0 / c.highFreq);
        const double gH = std::pow (10.0, (c.highShelf + air) / 20.0);
        using C = std::complex<double>;
        const C z1 = std::exp (C (0.0, -2.0 * kPi * juce::jlimit (1.0, 0.49 * fs, f) / fs));
        auto onePole = [&] (double fc) { const double cc = 1.0 - std::exp (-2.0 * kPi * fc / fs); return cc / (1.0 - (1.0 - cc) * z1); };
        const C lpL = onePole (juce::jlimit (20.0, 0.45 * fs, c.bassXover)), lpH = onePole (juce::jlimit (200.0, 0.45 * fs, c.highFreq));
        const C h = (gL * lpL + gM * (1.0 - lpL)) * (lpH + gH * (1.0 - lpH));
        const double perPassDb = -20.0 * std::log10 (std::max (1e-12, std::abs (h)));
        return 60.0 * meanSec / std::max (1e-6, perPassDb);
    }
}
