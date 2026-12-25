#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "NhMenu.h"
#include "WindowMinSize.h"
#include "NineHandsDefaultSize.h"
#include "NhRackKnob.h"

class LascauxEditor;

namespace LxUi
{
    using namespace juce;
    constexpr int kW = 960, kH = 540;            // taille par défaut, annoncée « 60 % » (même gabarit que Timeless)
    constexpr int kMaxW = 2400, kMaxH = 1350;    // 150 % (100 % = 1600 x 900)

    // thème Graphite (famille Timeless / QMix / LMix), accent violet ; les graphes prennent la teinte de l'époque
    namespace col
    {
        const Colour bg (0xff0c0f13), panelTop (0xff12161c), panelBottom (0xff0d1014), panelBorder (0xff1f2630), screen (0xff06080b),
                     screenBorder (0xff1f2630), grid (0xff141a21), label (0xff5d6675), text (0xffe9eef4), dim (0xff8d96a4),
                     accent (0xffa78bfa), accentHi (0xffcdbfff), chipOn (0xff1c1530), face (0xff050608), pillBorder (0xff2a313b), segBg (0xff0a0d10),
                     segBorder (0xff2a313b), green (0xff3fbf9f), amber (0xffe8c45a), cool (0xff7fb2ff),
                     ink70s (0xffffb257), ink80s (0xff5fe6c4), inkNow (0xffb9a3ff);
    }

    //------------------------------------------------------------------ potard (même construction que Timeless)
    class Knob : public Component
    {
    public:
        Knob (LascauxEditor& e, String labelText);
        ~Knob() override;
        void attach (RangedAudioParameter* p, bool bipolar);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void mouseDrag (const MouseEvent&) override;
        void mouseUp (const MouseEvent&) override;
        void mouseDoubleClick (const MouseEvent&) override;
        void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
        void tick();
        Point<float> centre() const;
        float ringRadius() const;
        String valueText() const;
        Rectangle<float> labelBox() const;
        float pillFont() const;
        float pillAlpha() const;
        void touchPill();
        nhrack::PillOverlay::Pill pill() const;
        float ringScale = 1.0f;
        Colour colour { col::accent };
        RangedAudioParameter* param = nullptr;
        String label;
        bool bipolar = false;
        float valueFont = 7.8f;
        std::function<String (float)> format;
    private:
        LascauxEditor& ed;
        std::unique_ptr<ParameterAttachment> att;
        float norm = 0.0f, dragStart = 0.0f, shownAngle = 0.0f, prevAngle = 0.0f;
        Image face;
        int facePx = 0;
        double lastActive = -100.0;
        float lastNorm = -1.0f;
        bool dragging = false;
        float angleOf (float v) const;
    };

    //------------------------------------------------------------------ liste des modes (deux familles en onglets)
    class ModeList : public Component
    {
    public:
        explicit ModeList (LascauxEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void mouseMove (const MouseEvent&) override;
        void mouseExit (const MouseEvent&) override;
        Rectangle<float> rowRect (int idxInFamily) const;
        Rectangle<float> tabRect (int f) const;
        void followCurrent();
        int tab = 0;
    private:
        LascauxEditor& ed;
        int hover = -1, shownMode = -1;
        std::vector<int> modesOf (int f) const;
    };

    //------------------------------------------------------------------ réponse impulsionnelle calculée en arrière-plan (moteur réel à 12 kHz)
    class IrWorker : public Thread
    {
    public:
        IrWorker();
        ~IrWorker() override;
        void request (int mode, int color, const vm::Controls& c, double preMs);
        void run() override;
        struct Result { std::vector<float> peakDb, rmsDb; double spanS = 1.0, preS = 0.0, rt60 = 0.0; int mode = 0; };
        bool fetch (Result& out);
    private:
        CriticalSection lock;
        bool pending = false, ready = false;
        int rqMode = 0, rqColor = 2; vm::Controls rqC; double rqPre = 0.0;
        Result res;
        vm::Engine eng;
    };

    //------------------------------------------------------------------ écran : fiche du mode, carte du déclin, déclin selon la fréquence, spectre
    class Screen : public Component
    {
    public:
        explicit Screen (LascauxEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void mouseDrag (const MouseEvent&) override;
        void mouseUp (const MouseEvent&) override;
        void mouseMove (const MouseEvent&) override;
        void mouseExit (const MouseEvent&) override;
        void mouseDoubleClick (const MouseEvent&) override;
        void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
        void tick();
        void invalidate() { dirty = true; }
        Rectangle<float> mapArea() const;
        Rectangle<float> toneArea() const;
        Rectangle<float> specArea() const;
        double measuredRt60 = 0.0;
        IrWorker::Result ir;
    private:
        LascauxEditor& ed;
        IrWorker worker;
        bool dirty = true;
        int hoverHandle = -1, dragHandle = -1;
        float toneTop = 10.0f, toneBot = 0.15f;
        // analyseur
        dsp::FFT fft { 12 };
        std::vector<float> fftBuf, specDb;
        int lastScopeWrite = -1;
        Rectangle<float> tonePlot() const;
        float xOfHz (float hz) const;
        float hzOfX (float x) const;
        float yOfSec (float sec) const;
        float secOfY (float y) const;
        Point<float> handlePos (int h) const;
        int hitHandle (Point<float> p) const;
        void paintMap (Graphics&);
        void paintTone (Graphics&);
        void paintSpectrum (Graphics&);
    };

    //------------------------------------------------------------------ vumètres, déclin mesuré, CLEAR
    class Meters : public Component
    {
    public:
        explicit Meters (LascauxEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick();
        Rectangle<float> clearRect() const;
        Rectangle<float> freezeRect() const;
    private:
        LascauxEditor& ed;
        float lvIn[2] { -90, -90 }, lvOut[2] { -90, -90 }, lvWet = -90, hold[5] { -90, -90, -90, -90, -90 }; double holdT[5] {};
        float clearFlash = 0.0f, freezeGlow = 0.0f;
    };
}

//==============================================================================
class LascauxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LascauxEditor (LascauxProcessor&);
    ~LascauxEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    LascauxProcessor& proc;
    NhMenu::Fonts fonts;
    NhMenu::MenuLnf menuLnf;
    juce::Typeface::Ptr mono;
    juce::Font font (int weight, float h) const;   // 0 regular, 1 medium, 2 bold, 3 chiffres
    float sc() const { return (float) getWidth() / (float) LxUi::kW; }
    float glow() const { return 0.25f * (float) (juce::jlimit (0, 3, proc.glowIdx.load()) + 1); }
    juce::Colour ink() const;                      // teinte de l'époque (graphes de l'écran)

    void showStatus (const juce::String& s);
    void showMainMenu();
    void showParamMidiMenu (juce::RangedAudioParameter* p, const juce::String& title);
    void showModeMenu();
    void showColorMenu();
    juce::PopupMenu::Options menuAt() const;
    void askRepaint (juce::Rectangle<int> r);
    bool toggleParam (const char* id);
    void selectMode (int m);
    void requestClear();

    LxUi::ModeList modes;
    LxUi::Screen screen;
    LxUi::Meters meters;
    nhrack::PillOverlay pills;
    LxUi::Knob decayKnob, mixKnob, widthKnob, preKnob, sizeKnob, attackKnob, earlyKnob, lateKnob, rateKnob, depthKnob, loKnob, hiKnob, duckKnob;

private:
    friend int main();                       // outil de captures (tools/render)
    void timerCallback() override;
    void setScaleIndex (int idx);
    static int scaleWidth (int idx);               // largeur de la fenetre a chaque taille du menu
    void useSoftwareRenderer();
    void trackHostWindow();
    void prevNextPreset (int dir);
    void savePreset();
    void loadPreset();

    std::unique_ptr<juce::Drawable> logo;
    wiga::WindowMinSize hostLock;
    nhsize::SizeKeeper sizeKeeper;
    int lastPresetSerial = 0;
    void* lastPeer = nullptr;
    double lastRendererCheck = 0, lastPaint = 0, pendingSince = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::String status;

    juce::String lastStatusDrawn;      // texte affiché au dernier dessin (redessin quand il change)
    double statusTime = -10.0;
    float statusAlpha = 0.0f;
    juce::Rectangle<float> pill() const, pillPrev() const, pillNext() const, powerRect() const;
    juce::Rectangle<float> colorChip (int i) const, outChip (int i) const;
    int hoverZone = 0;
    std::vector<float> lastVals;
    float powerGlow = 1.0f;
    float wetRestore = 35.0f, widthRestore = 100.0f;
    int lastGlow = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LascauxEditor)
};
