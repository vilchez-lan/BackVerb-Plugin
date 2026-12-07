#pragma once

#include <array>
#include <atomic>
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
    void processChunk (juce::AudioBuffer<float>& buffer, int offset, int numSamples, int windowLen) noexcept;

    // Punteros atómicos a los parámetros (lectura lock-free en el hilo de audio)
    std::atomic<float>* decayParam  = nullptr;
    std::atomic<float>* swellParam  = nullptr;
    std::atomic<float>* filterParam = nullptr;
    std::atomic<float>* mixParam    = nullptr;
    std::atomic<float>* syncParam   = nullptr;
    std::atomic<float>* bypassParam = nullptr;

    // DSP
    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::dsp::StateVariableTPTFilter<float> filter;

    // Doble buffer estéreo: uno captura (reverb en directo) mientras el otro se reproduce invertido
    std::array<juce::AudioBuffer<float>, 2> ringBuffers;
    juce::AudioBuffer<float> reverbBuffer;   // scratch para el bloque que pasa por la reverb

    // Suavizados
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         mixSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         bypassSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         swellSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmoothed;

    // Estado de ventana
    double currentSampleRate = 44100.0;
    int maxWindowSamples = 0;
    int scratchCapacity  = 0;

    int capIdx = 0;          // buffer en captura
    int playIdx = 1;         // buffer en reproducción inversa
    int capPos = 0;          // muestras capturadas en la ventana actual
    int capValidFrom = 0;    // primera muestra válida (tras un salto de transporte)
    int playLen = 0;         // longitud de la ventana en reproducción
    int playPos = 0;         // muestras ya reproducidas
    int playValidFrom = 0;
    int fadeSamples = 0;     // crossfade de bordes (~5 ms)

    bool hostWasPlaying = false;
    int filterCounter = 0;
    float lastDecay = -1.0f;

    std::atomic<double> tailSeconds { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackVerbAudioProcessor)
};
