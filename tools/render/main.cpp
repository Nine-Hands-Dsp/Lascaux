// Outil hors plugin (tools/render) : mesures du processeur Lascaux et captures de l'interface
#include "PluginEditor.h"
#include <iostream>
#include <chrono>
using namespace juce;

static void snap (Component& c, const String& name, float scale)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    File out = File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
    std::cout << "ecrit " << out.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")\n";
}

// bruit rose approché (Voss-McCartney simplifié) par rafales : pour remplir l'analyseur et mesurer le niveau
static void feed (LascauxProcessor& p, double secs, double fs, float level, bool bursts, double* wetDb = nullptr)
{
    Random rnd (3);
    MidiBuffer m;
    const int B = 256, N = (int) (secs * fs);
    double b0 = 0, b1 = 0, b2 = 0, inE = 0, outE = 0;
    AudioBuffer<float> buf (2, B);
    for (int s0 = 0; s0 < N; s0 += B)
    {
        for (int i = 0; i < B; ++i)
        {
            const double w = rnd.nextFloat() * 2 - 1;
            b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
            double x = (b0 + b1 + b2 + w * 0.1848) * 0.2 * level;
            if (bursts && ((s0 + i) % (int) (fs * 0.9)) > (int) (fs * 0.12)) x = 0;
            buf.setSample (0, i, (float) x); buf.setSample (1, i, (float) (x * 0.9));
            inE += x * x;
        }
        p.processBlock (buf, m);
        for (int i = 0; i < B; ++i) outE += buf.getSample (0, i) * buf.getSample (0, i);
    }
    if (wetDb != nullptr) *wetDb = 10 * std::log10 (outE / inE);
}

int main()
{
    ScopedJuceInitialiser_GUI gui;
    const double fs = 48000;
    LascauxProcessor p;
    p.prepareToPlay (fs, 256);

    // niveau du wet (MIX 100 %) en bruit rose continu : modes et couleurs
    std::cout << "== niveau wet / entree (bruit rose, MIX 100 %, DECAY 2.5 s)\n";
    for (int m = 0; m < vm::numModes(); ++m)
    {
        std::cout << "  " << vm::spec (m).name << " :";
        for (int c = 0; c < 3; ++c)
        {
            p.loadFactoryPreset (0); p.setParam ("mix", 100); p.setParam ("mode", (float) m); p.setParam ("color", (float) c);
            p.prepareToPlay (fs, 256);
            double db; feed (p, 4.0, fs, 0.5f, false, &db);
            std::cout << "  " << vm::colorName (c) << " " << String (db, 1);
        }
        std::cout << "\n";
    }
    // bande passante par couleur : énergie au-dessus de 11 kHz (bruit blanc, wet seul)
    {
        std::cout << "== energie > 11 kHz relative au total (Concert Hall, HIGH CUT off) :";
        for (int c = 0; c < 3; ++c)
        {
            p.loadFactoryPreset (0); p.setParam ("mix", 100); p.setParam ("color", (float) c); p.setParam ("highcut", 20000); p.setParam ("highshelf", 0);
            p.prepareToPlay (fs, 256);
            MidiBuffer mb; AudioBuffer<float> buf (2, 256); Random r (9);
            std::vector<float> y;
            for (int blk = 0; blk < 600; ++blk)
            {
                for (int i = 0; i < 256; ++i) { const float x = r.nextFloat() * 2 - 1; buf.setSample (0, i, x * 0.3f); buf.setSample (1, i, x * 0.3f); }
                p.processBlock (buf, mb);
                if (blk > 300) for (int i = 0; i < 256; ++i) y.push_back (buf.getSample (0, i));
            }
            dsp::FFT f (14); std::vector<float> d (1 << 15, 0.0f); double hi = 0, all = 0;
            for (int i = 0; i < (1 << 14); ++i) d[(size_t) i] = y[(size_t) i];
            f.performFrequencyOnlyForwardTransform (d.data());
            for (int b = 1; b < (1 << 13); ++b) { const double e = d[(size_t) b] * d[(size_t) b]; all += e; if (b * fs / (1 << 14) > 11000) hi += e; }
            std::cout << "  " << vm::colorName (c) << " " << String (10 * std::log10 (hi / all + 1e-30), 1) << " dB";
        }
        std::cout << "\n";
    }
    // changements de mode en rafale pendant le son : pas de NaN, pas de pic
    {
        p.loadFactoryPreset (0); p.setParam ("mix", 100); p.prepareToPlay (fs, 256);
        MidiBuffer mb; AudioBuffer<float> buf (2, 256); Random r (5); float mx = 0; bool bad = false;
        for (int blk = 0; blk < 2000; ++blk)
        {
            if (blk % 37 == 0) p.setParam ("mode", (float) r.nextInt (vm::numModes()));
            if (blk % 91 == 0) p.setParam ("color", (float) r.nextInt (3));
            if (blk % 13 == 0) p.setParam ("size", r.nextFloat() * 100);
            for (int i = 0; i < 256; ++i) { const float x = (r.nextFloat() * 2 - 1) * 0.3f; buf.setSample (0, i, x); buf.setSample (1, i, x); }
            p.processBlock (buf, mb);
            for (int i = 0; i < 256; ++i) { const float v = buf.getSample (0, i); if (! std::isfinite (v)) bad = true; mx = jmax (mx, std::abs (v)); }
        }
        std::cout << "== rafale de changements : max " << mx << (bad ? "  NaN !" : "  OK") << "\n";
    }
    // CPU du processeur complet
    {
        p.loadFactoryPreset (0); p.prepareToPlay (fs, 256);
        auto t0 = std::chrono::high_resolution_clock::now();
        feed (p, 20.0, fs, 0.3f, false);
        auto t1 = std::chrono::high_resolution_clock::now();
        std::cout << "== CPU : " << std::chrono::duration<double> (t1 - t0).count() / 20.0 * 100.0 << " % d'un coeur a 48 kHz\n";
    }

    // captures de l'interface
    p.loadFactoryPreset (1);                 // Big Vocal Hall
    p.prepareToPlay (fs, 256);
    feed (p, 3.0, fs, 0.4f, true);
    {
        std::unique_ptr<LascauxEditor> ed (dynamic_cast<LascauxEditor*> (p.createEditor()));
        ed->setSize (1600, 900);
        for (int k = 0; k < 40; ++k) { feed (p, 0.04, fs, 0.4f, true); ed->timerCallback(); Thread::sleep (12); }
        ed->statusAlpha = 0.0f;
        snap (*ed, "Lascaux_apercu.png", 1.0f);
        snap (*ed, "Lascaux_apercu_x2.png", 2.0f);
        ed->showStatus ("DECAY   3.20 s"); ed->statusAlpha = 1.0f;
        snap (*ed, "Lascaux_status_x2.png", 2.0f);
        ed->statusAlpha = 0.0f; ed->statusTime = -10;
        p.setParam ("color", 0); p.setParam ("mode", 20); p.setParam ("decay", 1.8f); p.setParam ("lowcut", 180);
        for (int k = 0; k < 40; ++k) { feed (p, 0.04, fs, 0.4f, true); ed->timerCallback(); Thread::sleep (12); }
        ed->statusAlpha = 0.0f; ed->statusTime = -10;
        snap (*ed, "Lascaux_apercu_1970s.png", 1.0f);
        p.setParam ("color", 2); p.setParam ("mode", 26); p.setParam ("decay", 2.9f);
        for (int k = 0; k < 40; ++k) { feed (p, 0.04, fs, 0.4f, true); ed->timerCallback(); Thread::sleep (12); }
        ed->statusAlpha = 0.0f; ed->statusTime = -10;
        snap (*ed, "Lascaux_apercu_now.png", 1.0f);
        // FREEZE, DUCK et pré-délai calé sur le tempo
        p.setParam ("mode", 30); p.setParam ("color", 1); p.setParam ("decay", 3.6f); p.setParam ("duck", 9.0f); p.setParam ("presync", 7);
        feed (p, 1.0, fs, 0.4f, false);
        p.setParam ("freeze", 1.0f);
        for (int k = 0; k < 120; ++k) { feed (p, 0.04, fs, 0.5f, false); ed->timerCallback(); Thread::sleep (15); }
        ed->statusAlpha = 0.0f; ed->statusTime = -10;
        snap (*ed, "Lascaux_apercu_freeze.png", 1.0f);
        snap (*ed, "Lascaux_apercu_freeze_x2.png", 2.0f);
        p.setParam ("freeze", 0.0f);
    }
    return 0;
}
