#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kFallbackBpm        = 120.0;   // standalone / host sin tempo
    constexpr double kMinBpm             = 40.0;    // dimensiona los buffers
    constexpr double kMaxBpm             = 300.0;
    constexpr double kMaxWindowQuarters  = 16.0;    // 4 compases de 4/4
    constexpr double kEdgeFadeSeconds    = 0.005;
    constexpr double kSmoothSeconds      = 0.02;
    constexpr double kBarMultipliers[4]  = { 0.5, 1.0, 2.0, 4.0 };   // 1/2, 1 BAR, 2 BARS, 4 BARS
    constexpr float  kHalfPi             = juce::MathConstants<float>::halfPi;
    constexpr float  kPi                 = juce::MathConstants<float>::pi;
}

//==============================================================================
BackVerbAudioProcessor::BackVerbAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", BackVerb::createParameterLayout())
{
    decayParam  = apvts.getRawParameterValue (BackVerb::ParamID::decay);
    swellParam  = apvts.getRawParameterValue (BackVerb::ParamID::swell);
    filterParam = apvts.getRawParameterValue (BackVerb::ParamID::filter);
    mixParam    = apvts.getRawParameterValue (BackVerb::ParamID::mix);
    syncParam   = apvts.getRawParameterValue (BackVerb::ParamID::sync);
    bypassParam = apvts.getRawParameterValue (BackVerb::ParamID::bypass);
}

//==============================================================================
bool BackVerbAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void BackVerbAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    // Preasignación total: 4 compases a 40 BPM (24 s) a la frecuencia de muestreo actual
    maxWindowSamples = (int) std::ceil (kMaxWindowQuarters * 60.0 / kMinBpm * currentSampleRate) + 1;
    for (auto& rb : ringBuffers)
    {
        rb.setSize (2, maxWindowSamples, false, true, false);
        rb.clear();
    }

    scratchCapacity = juce::jmax (1, samplesPerBlock);
    reverbBuffer.setSize (2, scratchCapacity, false, true, false);
    reverbBuffer.clear();

    juce::dsp::ProcessSpec spec { currentSampleRate, (juce::uint32) scratchCapacity, 2 };

    reverb.prepare (spec);
    reverb.reset();

    filter.prepare (spec);
    filter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    filter.setResonance (1.2f);
    filter.reset();

    // Suavizados
    const float maxCutoff = (float) (currentSampleRate * 0.45);
    mixSmoothed.reset (currentSampleRate, kSmoothSeconds);
    mixSmoothed.setCurrentAndTargetValue (mixParam->load() * 0.01f);

    bypassSmoothed.reset (currentSampleRate, kSmoothSeconds);
    bypassSmoothed.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);

    swellSmoothed.reset (currentSampleRate, 0.05);
    swellSmoothed.setCurrentAndTargetValue (swellParam->load());

    cutoffSmoothed.reset (currentSampleRate, 0.03);
    cutoffSmoothed.setCurrentAndTargetValue (juce::jlimit (20.0f, maxCutoff, filterParam->load()));
    filter.setCutoffFrequency (cutoffSmoothed.getTargetValue());

    // Estado de ventana
    capIdx = 0;
    playIdx = 1;
    capPos = 0;
    capValidFrom = 0;
    playLen = 0;
    playPos = 0;
    playValidFrom = 0;
    fadeSamples = 0;
    hostWasPlaying = false;
    filterCounter = 0;
    lastDecay = -1.0f;

    tailSeconds.store (0.0);
}

void BackVerbAudioProcessor::releaseResources()
{
}

//==============================================================================
BackVerbAudioProcessor::HostInfo BackVerbAudioProcessor::readHostInfo() const
{
    HostInfo info { kFallbackBpm, 4.0, 0.0, false, false };

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                if (*bpm > 0.0)
                    info.bpm = *bpm;

            if (auto ts = pos->getTimeSignature())
                if (ts->numerator > 0 && ts->denominator > 0)
                    info.quartersPerBar = 4.0 * (double) ts->numerator / (double) ts->denominator;

            if (auto ppq = pos->getPpqPosition())
            {
                info.ppq = *ppq;
                info.hasPpq = true;
            }

            info.playing = pos->getIsPlaying();
        }
    }

    return info;
}

void BackVerbAudioProcessor::swapWindow() noexcept
{
    playIdx = capIdx;
    capIdx ^= 1;

    playLen = juce::jmin (capPos, maxWindowSamples);
    playValidFrom = juce::jlimit (0, playLen, capValidFrom);
    playPos = 0;

    capPos = 0;
    capValidFrom = 0;

    fadeSamples = juce::jmin (juce::roundToInt (kEdgeFadeSeconds * currentSampleRate), playLen / 4);
}

//==============================================================================
void BackVerbAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (buffer.getNumChannels() < 2 || maxWindowSamples <= 0 || numSamples <= 0)
        return;

    // ---- Tempo / posición del host (fallback seguro: 120 BPM, 4/4, marcha libre)
    const auto host = readHostInfo();

    const int syncIdx = juce::jlimit (0, 3, (int) std::lround (syncParam->load()));
    const double windowQuarters = juce::jmin (kMaxWindowQuarters, host.quartersPerBar * kBarMultipliers[syncIdx]);
    const double bpm = juce::jlimit (kMinBpm, kMaxBpm, host.bpm);
    const double samplesPerQuarter = 60.0 / bpm * currentSampleRate;

    const int windowLen = juce::jlimit (juce::jmin (1024, maxWindowSamples), maxWindowSamples,
                                        (int) std::lround (windowQuarters * samplesPerQuarter));
    tailSeconds.store ((double) windowLen / currentSampleRate);

    // ---- Alineación de la ventana a la rejilla musical del DAW
    const bool hostRunning = host.playing && host.hasPpq;
    if (hostRunning)
    {
        double phase = std::fmod (host.ppq, windowQuarters);
        if (phase < 0.0)
            phase += windowQuarters;

        const int hostPos = juce::jlimit (0, windowLen - 1, (int) std::lround (phase * samplesPerQuarter));

        int diff = hostPos - capPos;
        if (diff > windowLen / 2)       diff -= windowLen;
        else if (diff < -windowLen / 2) diff += windowLen;

        if (! hostWasPlaying || std::abs (diff) > numSamples + 512)
        {
            capPos = hostPos;        // salto de transporte / arranque / loop
            capValidFrom = hostPos;  // lo anterior a hostPos no se capturó de forma continua
        }
    }
    hostWasPlaying = hostRunning;

    // ---- Parámetros -> motor
    const float decay = decayParam->load();
    if (! juce::approximatelyEqual (decay, lastDecay))
    {
        lastDecay = decay;

        // RT60 aproximado de la reverb Freeverb: g = 10^(-3 * retardoMedio / RT60), retardo medio ~ 32 ms
        const float g = std::pow (10.0f, -3.0f * 0.032f / juce::jmax (0.05f, decay));
        reverbParams.roomSize   = juce::jlimit (0.0f, 1.0f, (g - 0.7f) / 0.28f);
        reverbParams.damping    = 0.40f;
        reverbParams.wetLevel   = 0.33f;   // ganancia ~unidad (la reverb de JUCE aplica x3 internamente)
        reverbParams.dryLevel   = 0.0f;    // la mezcla seca/húmeda la hace este procesador
        reverbParams.width      = 1.0f;
        reverbParams.freezeMode = 0.0f;
        reverb.setParameters (reverbParams);
    }

    mixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, mixParam->load() * 0.01f));
    bypassSmoothed.setTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);
    swellSmoothed.setTargetValue (juce::jlimit (0.0f, 100.0f, swellParam->load()));
    cutoffSmoothed.setTargetValue (juce::jlimit (20.0f, (float) (currentSampleRate * 0.45), filterParam->load()));

    // ---- Procesado en trozos del tamaño del scratch preasignado
    int offset = 0;
    while (offset < numSamples)
    {
        const int n = juce::jmin (scratchCapacity, numSamples - offset);
        processChunk (buffer, offset, n, windowLen);
        offset += n;
    }
}

void BackVerbAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, int offset, int numSamples, int windowLen) noexcept
{
    // 1) Entrada -> reverb 100% húmeda (en tiempo real, repartiendo el coste entre bloques)
    for (int ch = 0; ch < 2; ++ch)
        reverbBuffer.copyFrom (ch, 0, buffer, ch, offset, numSamples);

    {
        juce::dsp::AudioBlock<float> block (reverbBuffer);
        auto sub = block.getSubBlock (0, (size_t) numSamples);
        juce::dsp::ProcessContextReplacing<float> context (sub);
        reverb.process (context);
    }

    const float* revL = reverbBuffer.getReadPointer (0);
    const float* revR = reverbBuffer.getReadPointer (1);

    float* dryL = buffer.getWritePointer (0, offset);
    float* dryR = buffer.getWritePointer (1, offset);

    float* capL = ringBuffers[(size_t) capIdx].getWritePointer (0);
    float* capR = ringBuffers[(size_t) capIdx].getWritePointer (1);
    const float* playL = ringBuffers[(size_t) playIdx].getReadPointer (0);
    const float* playR = ringBuffers[(size_t) playIdx].getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        // Ventana completa (o acortada por cambio de tempo/sync): intercambio de buffers
        if (capPos >= windowLen)
        {
            swapWindow();
            capL = ringBuffers[(size_t) capIdx].getWritePointer (0);
            capR = ringBuffers[(size_t) capIdx].getWritePointer (1);
            playL = ringBuffers[(size_t) playIdx].getReadPointer (0);
            playR = ringBuffers[(size_t) playIdx].getReadPointer (1);
        }

        // 2) Captura circular de la señal con reverb
        capL[capPos] = revL[i];
        capR[capPos] = revR[i];
        ++capPos;

        // 3) Reproducción invertida con envolvente exponencial (SWELL) y fades en los bordes
        const float swell = swellSmoothed.getNextValue();
        float wetL = 0.0f, wetR = 0.0f;

        if (playPos < playLen)
        {
            const int idx = playLen - 1 - playPos;

            if (idx >= playValidFrom)
            {
                const float t = ((float) playPos + 0.5f) / (float) playLen;
                const float k = 1.0f + 0.06f * swell;
                float gain = (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);

                if (playPos < fadeSamples)
                    gain *= 0.5f * (1.0f - std::cos (kPi * (float) playPos / (float) fadeSamples));

                const int remaining = playLen - 1 - playPos;
                if (remaining < fadeSamples)
                    gain *= 0.5f * (1.0f - std::cos (kPi * (float) remaining / (float) fadeSamples));

                wetL = playL[idx] * gain;
                wetR = playR[idx] * gain;
            }

            ++playPos;
        }

        // 4) Filtro resonante (paso bajo) sobre la señal húmeda
        const float cutoff = cutoffSmoothed.getNextValue();
        if ((filterCounter++ & 15) == 0)
            filter.setCutoffFrequency (cutoff);

        wetL = filter.processSample (0, wetL);
        wetR = filter.processSample (1, wetR);

        // 5) Mezcla equal-power + bypass con crossfade
        const float m = mixSmoothed.getNextValue();
        const float b = bypassSmoothed.getNextValue();
        const float wetGain = std::sin (m * kHalfPi);
        const float dryGain = std::cos (m * kHalfPi);

        const float dl = dryL[i];
        const float dr = dryR[i];
        const float pl = dl * dryGain + wetL * wetGain;
        const float pr = dr * dryGain + wetR * wetGain;

        dryL[i] = pl + (dl - pl) * b;
        dryR[i] = pr + (dr - pr) * b;
    }
}

//==============================================================================
juce::AudioProcessorEditor* BackVerbAudioProcessor::createEditor()
{
    return new BackVerbAudioProcessorEditor (*this);
}

void BackVerbAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BackVerbAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BackVerbAudioProcessor();
}
