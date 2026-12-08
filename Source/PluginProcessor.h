#pragma once

#include <array>
#include <atomic>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Parameters.h"

//==============================================================================
class BackVerbAudioProcessor : public juce::AudioProcessor
{
public:
    BackVerbAudioProcessor();
    ~BackVerbAudioProcessor() override = default;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    const juce::String getName() const override { return "BackVerb"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds.load(); }

    juce::AudioProcessorParameter* getBypassParameter() const override
    {
        return apvts.getParameter (BackVerb::ParamID::bypass);
    }

    //==========================================================================
    int getNumPrograms() override                             { return 1; }
    int getCurrentProgram() override                          { return 0; }
    void setCurrentProgram (int) override                     {}
    const juce::String getProgramName (int) override          { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // v2.0 / v4.0 - Sample, recorte, preescucha (con disparo desde posición) y exportación.
    // Estas funciones se llaman SOLO desde el hilo de mensajes; el hilo de audio
    // únicamente toca atómicos y buffers preasignados.
    bool startRecording();
    void stopRecording();                                   // cierra la captura y deja el sample listo
    bool isRecording() const noexcept { return recordActive.load(); }
    double getRecordedSeconds() const noexcept;

    bool loadSampleFromFile (const juce::File& file, juce::String& errorMessage);
    bool hasSample() const noexcept { return sampleLength.load() > 0 && ! recordActive.load(); }
    double getSampleSeconds() const noexcept;
    double getLastHostBpm() const noexcept { return lastHostBpm.load (std::memory_order_relaxed); }
    bool computePeaks (std::vector<float>& mins, std::vector<float>& maxs, int numBins) const;

    void setTrim (float start, float end) noexcept;         // normalizado 0..1
    float getTrimStart() const noexcept { return trimStart.load(); }
    float getTrimEnd() const noexcept   { return trimEnd.load(); }

    bool startPreview();                                    // renderiza el recorte (limpio si effectOn=OFF)
    bool startPreviewFromSampleNorm (float normPosInSample); // v4.0 Click-to-Preview desde cualquier punto
    void stopPreview();
    bool isPreviewing() const noexcept { return previewing.load(); }
    float getPreviewProgress() const noexcept;

    // (Reverb opcional) -> (Reverse | Stutter con Repeats) -> Swell -> Tremolo -> Auto-Pan -> Filter -> Phone -> Chorus -> Mix
    juce::File renderTrimmedToTempFile();

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;

private:
    struct HostInfo
    {
        double bpm;
        double quartersPerBar;
        double ppq;
        bool   playing;
        bool   hasPpq;
    };

    HostInfo readHostInfo() const;
    void swapWindow() noexcept;
    void processChunk (juce::AudioBuffer<float>& buffer,
                       int offset,
                       int numSamples,
                       int windowLen,
                       int modeIdx,
                       int stutterSliceLen,
                       int stutterRepeatsIdx,
                       double tremCycleSamples,
                       double panCycleSamples,
                       double ppqAtChunkStart,
                       double samplesPerQuarter,
                       bool hostRunning) noexcept;
    bool renderTrimmedOffline (juce::AudioBuffer<float>& out, bool applyEffects) const;

    // Punteros atómicos a los parámetros (lectura lock-free en el hilo de audio)
    std::atomic<float>* decayParam          = nullptr;
    std::atomic<float>* swellParam          = nullptr;
    std::atomic<float>* filterParam         = nullptr;
    std::atomic<float>* panDepthParam       = nullptr;
    std::atomic<float>* mixParam            = nullptr;
    std::atomic<float>* syncParam           = nullptr;
    std::atomic<float>* bypassParam         = nullptr;
    std::atomic<float>* modeParam           = nullptr;
    std::atomic<float>* stutterRateParam    = nullptr;
    std::atomic<float>* stutterRepeatsParam = nullptr;
    std::atomic<float>* tremoloParam        = nullptr;
    std::atomic<float>* effectOnParam       = nullptr;
    std::atomic<float>* tempoSyncParam      = nullptr;
    std::atomic<float>* manualBpmParam      = nullptr;
    std::atomic<float>* fxPhoneParam        = nullptr;
    std::atomic<float>* fxChorusParam       = nullptr;
    std::atomic<float>* fxReverbParam       = nullptr;

    // DSP en tiempo real (todo preasignado en prepareToPlay; cero malloc/new en processBlock)
    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::dsp::StateVariableTPTFilter<float> phoneHpFilter;
    juce::dsp::StateVariableTPTFilter<float> phoneLpFilter;

    // Doble buffer estéreo: uno captura (entrada / reverb) mientras el otro reproduce (Reverse / Stutter)
    std::array<juce::AudioBuffer<float>, 2> ringBuffers;
    juce::AudioBuffer<float> reverbBuffer;       // scratch para el bloque que pasa por la reverb
    juce::AudioBuffer<float> chorusDelayBuffer;  // línea de retardo preasignada para Chorus estéreo

    // Suavizados
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         mixSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         bypassSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         effectOnSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         swellSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         panDepthSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         fxPhoneSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         fxChorusSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         fxReverbSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmoothed;

    // Estado de ventana y modulación
    double currentSampleRate = 44100.0;
    int maxWindowSamples = 0;
    int scratchCapacity  = 0;

    int capIdx = 0;          // buffer en captura
    int playIdx = 1;         // buffer en reproducción
    int capPos = 0;          // muestras capturadas en la ventana actual
    int capValidFrom = 0;    // primera muestra válida (tras un salto de transporte)
    int playLen = 0;         // longitud de la ventana en reproducción
    int playPos = 0;         // muestras ya reproducidas
    int playValidFrom = 0;
    int fadeSamples = 0;     // crossfade de bordes (~5 ms)
    int microFadeSamples = 0;// micro-crossfade de Stutter (3 ms)

    // Estado Chorus / Auto-Pan
    int chorusBufferSize = 0;
    int chorusWritePos = 0;
    double chorusPhase1 = 0.0;
    double chorusPhase2 = 0.0;
    float currentPanL = 1.0f;
    float currentPanR = 1.0f;
    float panSmoothCoeff = 0.01f;

    bool hostWasPlaying = false;
    int filterCounter = 0;
    float lastDecay = -1.0f;
    double freeTremSampleCounter = 0.0;
    double freePanSampleCounter = 0.0;

    std::atomic<double> tailSeconds { 0.0 };
    std::atomic<double> lastHostBpm { 120.0 };

    //==========================================================================
    // Buffers y estado compartido con el hilo de audio
    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> sampleBuffer;     // 2 canales, hasta 30 s (preasignado)
    juce::AudioBuffer<float> previewBuffer;    // render procesado o limpio para preescucha (preasignado)
    int maxSampleSamples = 0;
    int previewCapacity  = 0;

    // Captura: el hilo de audio solo escribe sampleBuffer mientras recordActive == true
    std::atomic<bool> recordActive        { false };
    std::atomic<bool> recordSession       { false };   // sesión abierta (pendiente de cerrar en el hilo de mensajes)
    std::atomic<bool> audioInRecordBlock  { false };
    std::atomic<int>  recordedLength      { 0 };
    std::atomic<int>  sampleLength        { 0 };       // 0 = no hay sample válido

    std::atomic<float> trimStart { 0.0f };
    std::atomic<float> trimEnd   { 1.0f };

    // Preescucha: el hilo de audio solo lee previewBuffer mientras previewing == true
    std::atomic<bool> previewing          { false };
    std::atomic<bool> audioInPreviewBlock { false };
    std::atomic<int>  previewLength       { 0 };
    std::atomic<int>  previewPos          { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackVerbAudioProcessor)
};
