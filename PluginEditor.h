#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "VmMenu.h"
#include "WindowMinSize.h"
#include "NhRackKnob.h"

class LascauxEditor;

namespace VmUi
{
    using namespace juce;
    // repère de dessin : rack de 1600 x 500 unités (même format que PreMix / CompMix / LMix)
    constexpr float kRefW = 1600.0f, kRackH = 500.0f;
    constexpr float kDefaultScale = 0.6f, kMaxScale = 1.5f;   // fenêtre par défaut annoncée « 60 % », jusqu'à 150 %

    //------------------------------------------------------------------ potard de la série rack (alu anodisé, anneau lumineux)
    class Knob : public Component
    {
    public:
        Knob (LascauxEditor& e, bool bigKnob);
        ~Knob() override;
        void attach (RangedAudioParameter* p);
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
        float pillFont() const;
        float pillAlpha() const;
        void touchPill();
        nhrack::PillOverlay::Pill pill() const;
        RangedAudioParameter* param = nullptr;
        bool big = false, bipolar = false;
        Colour colour { 0xffa78bfa };
    private:
        LascauxEditor& ed;
        std::unique_ptr<ParameterAttachment> att;
        float norm = 0.0f, dragStart = 0.0f, shownAngle = 0.0f, prevAngle = 0.0f, blur = 0.0f, blurDir = 1.0f;
        Image face;
        int facePx = 0;
        double lastActive = -100.0;
        float lastNorm = -1.0f;
        bool dragging = false;
        static float angleOf (float v) { return MathConstants<float>::pi * (-0.75f + 1.5f * v); }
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
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    LascauxProcessor& proc;
    VmMenu::Fonts fonts;
    VmMenu::MenuLnf menuLnf;
    juce::Font font (int weight, float h) const;   // 0 regular, 1 medium, 2 bold
    float sc() const { return (float) getWidth() / VmUi::kRefW; }
    float glow() const { return 0.25f * (float) (juce::jlimit (0, 3, proc.glowIdx.load()) + 1); }

    void showStatus (const juce::String& s);
    void showMainMenu();
    void showParamMidiMenu (juce::RangedAudioParameter* p);
    juce::PopupMenu buildContextMenu();
    void handleMainMenu (int r);
    void askRepaint (juce::Rectangle<int> r);
    juce::Rectangle<float> R (float x, float y, float w, float h) const { const float s = sc(); return { x * s, y * s, w * s, h * s }; }

    nhrack::PillOverlay pills;
    VmUi::Knob decayKnob, mixKnob, preKnob, sizeKnob, attackKnob, earlyKnob, lateKnob, rateKnob, depthKnob, widthKnob, loKnob, hiKnob;

private:
    friend int main();                         // outil de captures (tools/render)
    void timerCallback() override;
    void applySize (float scale);
    void setScaleIndex (int idx);
    void useSoftwareRenderer();
    void trackHostWindow();
    void prevNextPreset (int dir);
    void prevNextMode (int dir);
    void savePreset();
    void loadPreset();
    void setChoice (const char* id, int index);
    void showModeMenu();
    juce::Colour ink() const;                  // teinte de l'écran selon la couleur d'époque

    // façade
    void paintRack (juce::Graphics&);
    void paintScale (juce::Graphics&, juce::Point<float> c, float r, int ticks, const juce::StringArray& labels, int labelEvery);
    void paintSeg (juce::Graphics&, float cx, float y, const juce::StringArray& opts, int sel, const juce::String& label, float w);
    void paintScreen (juce::Graphics&);
    void paintModePill (juce::Graphics&);

    // écran : courbe de déclin (RT60 selon la fréquence), poignées, analyseur
    juce::Rectangle<float> screenRect() const { return R (600, 116, 400, 222); }
    juce::Rectangle<float> graphRect() const  { return R (618, 156, 364, 140); }
    float xOfHz (float hz) const;
    float hzOfX (float x) const;
    float yOfSec (float sec) const;
    float secOfY (float y) const;
    void  updateGraphRange();
    juce::Point<float> handlePos (int h) const;
    int   hitHandle (juce::Point<float> p) const;
    float graphTop = 10.0f, graphBot = 0.25f;

    juce::Rectangle<float> pill() const       { return R (600, 31, 400, 38); }
    juce::Rectangle<float> pillPrev() const   { return R (600, 31, 34, 38); }
    juce::Rectangle<float> pillNext() const   { return R (966, 31, 34, 38); }
    juce::Rectangle<float> modeRect() const   { return R (600, 356, 400, 36); }
    juce::Rectangle<float> modePrev() const   { return R (600, 356, 40, 36); }
    juce::Rectangle<float> modeNext() const   { return R (960, 356, 40, 36); }
    juce::Rectangle<float> segRect (float cx, float y, int n, float w, int i) const { return R (cx - w * n * 0.5f + w * i, y, w, 30); }
    static constexpr float kColorCx = 800.0f, kColorY = 432.0f, kColorW = 92.0f;

    juce::Image brushed;
    std::unique_ptr<juce::Drawable> logo;
    wiga::WindowMinSize hostLock;
    void* lastPeer = nullptr;
    double lastRendererCheck = 0, lastPaint = 0, pendingSince = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::String status;
    double statusTime = -10.0;
    float statusAlpha = 0.0f;
    int hoverZone = 0, hoverHandle = -1, dragHandle = -1;
    float scaleNow = VmUi::kDefaultScale;

    // analyseur de la réverbération (FFT 4096, lissée)
    juce::dsp::FFT fft { 12 };
    std::vector<float> fftBuf, specDb;
    int lastScopeWrite = -1;

    std::vector<float> lastParamValues;
    int lastGlow = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LascauxEditor)
};
