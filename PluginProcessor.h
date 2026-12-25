#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "VerbDsp.h"
#include "NineHandsSize.h"

//==============================================================================
//  Lascaux (Nine Hands DSP) : reverb algorithmique de studio (modes, couleurs 1970s / 1980s / NOW),
//  avec en plus les reverbs de légende des grands studios (plaque, premières reverbs numériques, halls,
//  ambiances, non linéaire, chambre d'écho, ressort)
//==============================================================================
class LascauxProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LascauxProcessor();
    ~LascauxProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //------------------------------------------------------------------ paramètres
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::atomic<float> *pMix = nullptr, *pPre = nullptr, *pDecay = nullptr, *pSize = nullptr, *pAttack = nullptr,
                       *pEarly = nullptr, *pLate = nullptr, *pRate = nullptr, *pDepth = nullptr,
                       *pHiCut = nullptr, *pLoCut = nullptr, *pBassMult = nullptr, *pBassX = nullptr,
                       *pHiShelf = nullptr, *pHiFreq = nullptr, *pWidth = nullptr, *pMode = nullptr, *pColor = nullptr, *pPower = nullptr,
                       *pDuck = nullptr, *pFreeze = nullptr, *pSync = nullptr;
    static const juce::StringArray& syncNames();
    static double syncBeats (int idx);

    vm::Controls currentControls() const;

    //------------------------------------------------------------------ mesures (thread audio -> interface)
    std::atomic<float> wetRms { 0.0f };
    std::atomic<float> duckGr { 0.0f };          // réduction du DUCK (dB) pour l'interface
    std::atomic<float> syncedPreMs { 10.0f };    // pré-délai réellement appliqué (ms), calé sur le tempo ou non
    std::atomic<bool>  freezeActive { false };
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } }, outPeak[2] { { 0.0f }, { 0.0f } }, wetPeak { 0.0f };   // crêtes depuis la dernière lecture
    std::atomic<bool> clearRequest { false };      // bouton CLEAR : coupe la queue en 15 ms puis repart à vide
    static constexpr int kScopeSize = 4096;
    float scope[kScopeSize] {};                 // réverbération (mono) pour l'analyseur de l'écran
    std::atomic<int> scopeWrite { 0 };

    //------------------------------------------------------------------ réglages d'interface (enregistrés avec le projet)
    NineHandsSize::OwnSize ownSize;          // taille choisie pour cette fenêtre, enregistrée avec le projet
    std::atomic<int> glowIdx { 3 };       // 25 / 50 / 75 / 100 %
    std::atomic<bool> mixLock { false };  // les presets ne touchent plus au MIX
    std::atomic<int> currentPreset { 0 };
    std::atomic<bool> presetDirty { false };
    std::atomic<int> presetSerial { 0 };     // +1 à chaque preset chargé : son nom tout de suite, ni ligne d'état ni étoile
    juce::String presetName { "Default" };

    //------------------------------------------------------------------ presets
    struct FactoryPreset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    juce::ValueTree savePresetTree() const;
    void loadPresetTree (const juce::ValueTree& t, const juce::String& name);
    void setParam (const juce::String& id, float realValue);   // thread de messages uniquement

    //------------------------------------------------------------------ MIDI Learn (aucun CC par défaut)
    static constexpr int kMaxParams = 32;
    std::atomic<int> learnParam { -1 };
    std::atomic<int> ccMap[128];
    std::atomic<int> lastLearnedCc { -1 };
    int  paramIndexOf (const juce::String& id) const;
    int  ccForParam (int paramIndex) const;
    void clearMidiFor (int paramIndex);

private:
    void timerCallback() override;
    std::atomic<float> pendingValue[kMaxParams];
    std::atomic<bool>  pendingSet[kMaxParams];
    std::atomic<int>   ccMin[128], ccMax[128];

    double sr = 48000.0;
    int maxBlock = 512;

    // deux moteurs : au changement de mode ou de couleur, l'ancien garde sa queue et s'efface en fondu
    vm::Engine eng[2];
    int active = 0;
    double oldGain = 0.0, oldStep = 0.0;
    int pendingMode = -1, pendingColor = -1;

    // pré-délai (stéréo, lissé), filtres de sortie, largeur
    juce::AudioBuffer<float> preBuf;
    int prePos = 0;
    double sPre = 0.0, sMix = 0.3, sWidth = 1.0, sLo = 20.0, sHi = 20000.0, sPow = 1.0, clearGain = 1.0;
    int clearState = 0;
    double duckEnv = 0.0, duckG = 1.0, bpm = 120.0;
    vm::Svf loF[2], hiF[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LascauxProcessor)
};
