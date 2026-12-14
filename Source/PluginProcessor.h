#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "TitMbCore.h"
#include "LinearBands.h"

// Identificadores de parametros de cada banda: b1_thr, b2_ratio ...
inline juce::String bandId (int slot, const char* name) { return "b" + juce::String (slot + 1) + "_" + name; }

class TitMbProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    TitMbProcessor();
    ~TitMbProcessor() override { cancelPendingUpdate(); linWorker.stopThread (2000); }
    void prepareToPlay (double sr, int bs) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() != juce::AudioChannelSet::stereo()) return false;
        auto sc = l.getChannelSet (true, 1); return sc.isDisabled() || sc == juce::AudioChannelSet::stereo() || sc == juce::AudioChannelSet::mono();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TIT MB"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- ajustes globales (fichero TITMB.settings) ----
    static juce::File settingsFile();
    static juce::String settingStr (const juce::String& key, const juce::String& def);
    static void setSettingStr (const juce::String& key, const juce::String& v);
    static int  settingInt (const juce::String& key, int def) { return settingStr (key, juce::String (def)).getIntValue(); }
    static void setSettingInt (const juce::String& key, int v) { setSettingStr (key, juce::String (v)); }

    // ---- presets, A/B, copiar/pegar, deshacer/rehacer ----
    static juce::File presetDir();
    juce::StringArray listPresets() const;
    bool savePreset (const juce::String& name);
    bool loadPreset (const juce::String& name);
    void pushUndo();                       // llamar ANTES de un cambio hecho por el usuario
    void undo(); void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void toggleAB();                       // cambia entre A y B
    int  currentAB() const { return abIndex; }
    void copyToOther();                    // copia la ranura actual a la otra
    void copyToClipboard(); bool pasteFromClipboard();
    void setParam (const juce::String& id, float realValue);   // cambia un parametro con gesto completo
    float getParam (const juce::String& id) const;

    // ---- lecturas (audio -> interfaz) ----
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> grDb[titmb::kMaxUserBands];   // ganancia aplicada por banda (dB, - = reduce)
    std::atomic<float> inPeakDb { -120.f }, outPeakDb { -120.f };
    std::atomic<double> sampleRate { 48000.0 };
    juce::AbstractFifo preFifo { 65536 }, postFifo { 65536 }, scFifo { 65536 };   // scFifo: entrada de sidechain externo para el analizador (solo si se pide verla)
    std::vector<float> scBuf = std::vector<float> (65536), scBufR = std::vector<float> (65536);
    std::atomic<bool> scViewOn { false }, extScActive { false };
    std::vector<float> preBuf = std::vector<float> (65536), postBuf = std::vector<float> (65536), preBufR = std::vector<float> (65536), postBufR = std::vector<float> (65536);
    int editorWidth = 1100, editorHeight = 680;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    // ordena las bandas activas por frecuencia y rellena los parametros del motor; devuelve nº de segmentos
    int buildEngineParams (titmb::Params& p, int* segToSlot) const;

private:
    void loadStateTree (const juce::ValueTree& t);
    titmb::Engine engine; int lastLatency = -1; std::atomic<int> pendingLatency { 0 };
    void handleAsyncUpdate() override;   // la latencia se avisa al host desde el hilo de mensajes, nunca desde el de audio
    std::atomic<float>* rp (const juce::String& id) const { return apvts.getRawParameterValue (id); }
    std::vector<juce::ValueTree> undoStack, redoStack; juce::ValueTree abState[2]; int abIndex = 0;
    float peakIn = 0.f, peakOut = 0.f;
    juce::AudioBuffer<float> scTmp;
    // fase lineal: una convolucion por segmento y canal (IR simetrica de kLinN muestras, retardo kLinN/2)
    static constexpr int kLinN = 4096;
    std::unique_ptr<juce::dsp::Convolution> linConv[titmb::kMaxBands][2];
    juce::AudioBuffer<float> linBuf; const float* linPtr[titmb::kMaxBands * 2] = {};
    struct Req { int nSeg = 0; double xo[titmb::kMaxBands - 1] = {}; double xs[titmb::kMaxBands - 1] = {}; int serial = 0; };
    struct Done { std::vector<std::vector<float>> irs; int serial = 0; };
    juce::SpinLock linLock; Req linReq; Done linDone; int linApplied = 0; int linBuiltSerial = 0;
    struct LinWorker : juce::Thread { LinWorker (TitMbProcessor& p) : juce::Thread ("TIT MB linear design"), o (p) {} void run() override; TitMbProcessor& o; };
    LinWorker linWorker { *this };
    int linNSeg = -1; double linXs[titmb::kMaxBands - 1] = {}; double linXo[titmb::kMaxBands - 1] = {}; int curBlock = 512;
    void ensureLinear (const titmb::Params& p);
    // las 26 convoluciones (cada una crea su propio hilo) solo se crean cuando se usa la fase lineal, desde el hilo de mensajes: abrir el plugin en analizadores externos que llaman muchas veces a prepareToPlay ya no las crea cada vez
    std::atomic<bool> linReady { false }, linWanted { false }; juce::dsp::ProcessSpec linSpec { 48000.0, 512, 1 };
    void buildLinConv();
    // sobremuestreo x2/x4/x8 (FIR de fase lineal, latencia informada)
    std::unique_ptr<juce::dsp::Oversampling<float>> osMain[3], osExt[3], osBand[3]; int lastOs = -1;   // osBand: sube cada banda ya filtrada en fase lineal (el FIR va a la frecuencia base) al mismo sobremuestreo que la senal principal
    juce::AudioBuffer<float> osExtBuf;
};
