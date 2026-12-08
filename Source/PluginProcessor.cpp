#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kFallbackBpm          = 120.0;   // standalone / host sin tempo
    constexpr double kMinBpm               = 40.0;    // dimensiona los buffers
    constexpr double kMaxBpm               = 300.0;
    constexpr double kMaxWindowQuarters    = 16.0;    // 4 compases de 4/4
    constexpr double kEdgeFadeSeconds      = 0.005;
    constexpr double kSmoothSeconds        = 0.02;
    constexpr double kBarMultipliers[4]    = { 0.5, 1.0, 2.0, 4.0 };    // 1/2, 1 BAR, 2 BARS, 4 BARS
    constexpr double kStutterQuarters[3]   = { 0.5, 0.25, 0.125 };      // 1/8, 1/16, 1/32
    constexpr double kTremoloQuarters[4]   = { 0.0, 0.5, 0.25, 0.125 }; // OFF, 1/8, 1/16, 1/32
    constexpr float  kHalfPi               = juce::MathConstants<float>::halfPi;
    constexpr float  kPi                   = juce::MathConstants<float>::pi;
    constexpr float  kTwoPi                = juce::MathConstants<float>::twoPi;

    constexpr double kMaxSampleSeconds     = 30.0;    // captura / carga de sample
    constexpr double kMaxTailSeconds       = 8.0;     // cola máxima de la reverb en el render
    constexpr int    kMinSampleSamples     = 64;

    // DECAY (s) -> parámetros de juce::dsp::Reverb (100% húmeda; la mezcla se hace aparte)
    juce::dsp::Reverb::Parameters makeReverbParams (float decay)
    {
        // RT60 aproximado de la reverb Freeverb: g = 10^(-3 * retardoMedio / RT60), retardo medio ~ 32 ms
        const float g = std::pow (10.0f, -3.0f * 0.032f / juce::jmax (0.05f, decay));

        juce::dsp::Reverb::Parameters p;
        p.roomSize   = juce::jlimit (0.0f, 1.0f, (g - 0.7f) / 0.28f);
        p.damping    = 0.40f;
        p.wetLevel   = 0.33f;   // ganancia ~unidad (la reverb de JUCE aplica x3 internamente)
        p.dryLevel   = 0.0f;
        p.width      = 1.0f;
        p.freezeMode = 0.0f;
        return p;
    }

    // Espera (máx. ~200 ms) a que el hilo de audio salga de un bloque que usa un buffer compartido
    void waitWhileSet (const std::atomic<bool>& flag)
    {
        for (int i = 0; i < 200 && flag.load(); ++i)
            juce::Thread::sleep (1);
    }
}

//==============================================================================
BackVerbAudioProcessor::BackVerbAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", BackVerb::createParameterLayout())
{
    decayParam       = apvts.getRawParameterValue (BackVerb::ParamID::decay);
    swellParam       = apvts.getRawParameterValue (BackVerb::ParamID::swell);
    filterParam      = apvts.getRawParameterValue (BackVerb::ParamID::filter);
    mixParam         = apvts.getRawParameterValue (BackVerb::ParamID::mix);
    syncParam        = apvts.getRawParameterValue (BackVerb::ParamID::sync);
    bypassParam      = apvts.getRawParameterValue (BackVerb::ParamID::bypass);
    modeParam        = apvts.getRawParameterValue (BackVerb::ParamID::mode);
    stutterRateParam = apvts.getRawParameterValue (BackVerb::ParamID::stutterRate);
    tremoloParam     = apvts.getRawParameterValue (BackVerb::ParamID::tremolo);
    effectOnParam    = apvts.getRawParameterValue (BackVerb::ParamID::effectOn);
    tempoSyncParam   = apvts.getRawParameterValue (BackVerb::ParamID::tempoSync);
    manualBpmParam   = apvts.getRawParameterValue (BackVerb::ParamID::manualBpm);

    formatManager.registerBasicFormats();   // WAV, AIFF, FLAC (+ MP3 con JUCE_USE_MP3AUDIOFORMAT=1)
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

    // Sample (hasta 30 s a la frecuencia actual) + render de preescucha (sample + cola de reverb)
    previewing.store (false);
    waitWhileSet (audioInPreviewBlock);
    previewPos.store (0);
    previewLength.store (0);

    const int newMaxSample = (int) std::ceil (kMaxSampleSeconds * currentSampleRate);
    if (newMaxSample != maxSampleSamples)
    {
        recordActive.store (false);
        recordSession.store (false);
        waitWhileSet (audioInRecordBlock);
        sampleLength.store (0);   // el sample anterior ya no es válido con otra frecuencia
    }

    maxSampleSamples = newMaxSample;
    previewCapacity  = newMaxSample + (int) std::ceil (kMaxTailSeconds * currentSampleRate) + 1;
    sampleBuffer.setSize (2, maxSampleSamples, false, true, false);
    previewBuffer.setSize (2, previewCapacity, false, true, false);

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

    effectOnSmoothed.reset (currentSampleRate, kSmoothSeconds);
    effectOnSmoothed.setCurrentAndTargetValue (effectOnParam->load() > 0.5f ? 1.0f : 0.0f);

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
    freeTremSampleCounter = 0.0;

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

    // ---- REC: graba la entrada del track (antes de cualquier procesado). Sin bloqueos ni asignaciones.
    audioInRecordBlock.store (true);
    if (recordActive.load() && maxSampleSamples > 0)
    {
        const int pos = recordedLength.load (std::memory_order_relaxed);
        const int n = juce::jmin (numSamples, maxSampleSamples - pos);

        if (n > 0)
        {
            sampleBuffer.copyFrom (0, pos, buffer, 0, 0, n);
            sampleBuffer.copyFrom (1, pos, buffer, 1, 0, n);
            recordedLength.store (pos + n);
        }

        if (pos + n >= maxSampleSamples)
            recordActive.store (false);   // buffer lleno: la UI cierra la sesión
    }
    audioInRecordBlock.store (false);

    // ---- Tempo / posición del host vs BPM manual (v3.1)
    const auto host = readHostInfo();
    const double hostBpmClamped = juce::jlimit (kMinBpm, kMaxBpm, host.bpm);
    lastHostBpm.store (hostBpmClamped, std::memory_order_relaxed);

    const bool isTempoSync = tempoSyncParam->load() > 0.5f;
    const double manualBpm = juce::jlimit (40.0, 240.0, (double) manualBpmParam->load());
    const double bpm       = isTempoSync ? hostBpmClamped : manualBpm;

    const int syncIdx = juce::jlimit (0, 3, (int) std::lround (syncParam->load()));
    const double windowQuarters = juce::jmin (kMaxWindowQuarters, host.quartersPerBar * kBarMultipliers[syncIdx]);
    const double samplesPerQuarter = 60.0 / bpm * currentSampleRate;

    const int windowLen = juce::jlimit (juce::jmin (1024, maxWindowSamples), maxWindowSamples,
                                        (int) std::lround (windowQuarters * samplesPerQuarter));
    tailSeconds.store ((double) windowLen / currentSampleRate);

    // ---- Parámetros v3.0 / v3.1: modo dual (REVERSE / STUTTER) + TREMOLO
    const int modeIdx        = juce::jlimit (0, 1, (int) std::lround (modeParam->load()));
    const int stutterRateIdx = juce::jlimit (0, 2, (int) std::lround (stutterRateParam->load()));
    const int tremoloIdx     = juce::jlimit (0, 3, (int) std::lround (tremoloParam->load()));

    const int stutterSliceLen = juce::jlimit (64, maxWindowSamples,
                                              (int) std::lround (kStutterQuarters[stutterRateIdx] * samplesPerQuarter));
    const double tremCycleSamples = tremoloIdx > 0
        ? juce::jmax (16.0, kTremoloQuarters[tremoloIdx] * samplesPerQuarter)
        : 0.0;

    // ---- Alineación de la ventana a la rejilla musical del DAW (solo si tempoSync está activo)
    const bool hostRunning = isTempoSync && host.playing && host.hasPpq;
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
        reverbParams = makeReverbParams (decay);
        reverb.setParameters (reverbParams);
    }

    mixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, mixParam->load() * 0.01f));
    bypassSmoothed.setTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);
    effectOnSmoothed.setTargetValue (effectOnParam->load() > 0.5f ? 1.0f : 0.0f);
    swellSmoothed.setTargetValue (juce::jlimit (0.0f, 100.0f, swellParam->load()));
    cutoffSmoothed.setTargetValue (juce::jlimit (20.0f, (float) (currentSampleRate * 0.45), filterParam->load()));

    // ---- Procesado en trozos del tamaño del scratch preasignado
    int offset = 0;
    while (offset < numSamples)
    {
        const int n = juce::jmin (scratchCapacity, numSamples - offset);
        const double chunkPpq = host.ppq + ((double) offset / samplesPerQuarter);
        processChunk (buffer, offset, n, windowLen, modeIdx, stutterSliceLen,
                      tremCycleSamples, chunkPpq, samplesPerQuarter, hostRunning);
        offset += n;
    }

    // ---- Preescucha: suma el render (procesado o limpio si effectOn=OFF) a la salida
    audioInPreviewBlock.store (true);
    if (previewing.load())
    {
        const int len = previewLength.load();
        const int pos = previewPos.load (std::memory_order_relaxed);
        const int n = juce::jmin (numSamples, len - pos);

        if (n > 0)
        {
            buffer.addFrom (0, 0, previewBuffer, 0, pos, n);
            buffer.addFrom (1, 0, previewBuffer, 1, pos, n);
        }

        previewPos.store (pos + juce::jmax (0, n));
        if (pos + n >= len)
            previewing.store (false);
    }
    audioInPreviewBlock.store (false);
}

void BackVerbAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer,
                                           int offset,
                                           int numSamples,
                                           int windowLen,
                                           int modeIdx,
                                           int stutterSliceLen,
                                           double tremCycleSamples,
                                           double ppqAtChunkStart,
                                           double samplesPerQuarter,
                                           bool hostRunning) noexcept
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

        // 3) Reproducción Dual: REVERSE (mode 0) o STUTTER (mode 1) + envolvente SWELL
        const float swell = swellSmoothed.getNextValue();
        float wetL = 0.0f, wetR = 0.0f;

        if (playPos < playLen)
        {
            if (modeIdx == 0)
            {
                // ---- MODO REVERSE ----
                const int idx = playLen - 1 - playPos;
                if (idx >= playValidFrom)
                {
                    const float t = ((float) playPos + 0.5f) / (float) playLen;
                    const float k = 1.0f + 0.06f * swell;
                    float gain = (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);

                    if (fadeSamples > 0 && playPos < fadeSamples)
                        gain *= 0.5f * (1.0f - std::cos (kPi * (float) playPos / (float) fadeSamples));

                    const int remaining = playLen - 1 - playPos;
                    if (fadeSamples > 0 && remaining < fadeSamples)
                        gain *= 0.5f * (1.0f - std::cos (kPi * (float) remaining / (float) fadeSamples));

                    wetL = playL[idx] * gain;
                    wetR = playR[idx] * gain;
                }
            }
            else
            {
                // ---- MODO STUTTER (repeticiones rítmicas sincronizadas al BPM) ----
                const int avail = playLen - playValidFrom;
                if (avail > 0)
                {
                    const int effSlice   = juce::jlimit (1, avail, stutterSliceLen);
                    const int posInSlice = playPos % effSlice;
                    const int idx        = playValidFrom + posInSlice;
                    const int sliceFade  = juce::jmin (fadeSamples, effSlice / 6);

                    const float t = ((float) playPos + 0.5f) / (float) playLen;
                    const float k = 1.0f + 0.06f * swell;
                    const float expGain = (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
                    const float swellNorm = swell * 0.01f;
                    float gain = (1.0f - swellNorm) + swellNorm * expGain;

                    if (sliceFade > 0 && posInSlice < sliceFade)
                        gain *= 0.5f * (1.0f - std::cos (kPi * (float) posInSlice / (float) sliceFade));

                    const int remSlice = effSlice - 1 - posInSlice;
                    if (sliceFade > 0 && remSlice < sliceFade)
                        gain *= 0.5f * (1.0f - std::cos (kPi * (float) remSlice / (float) sliceFade));

                    wetL = playL[idx] * gain;
                    wetR = playR[idx] * gain;
                }
            }

            ++playPos;
        }

        // 4) Tremolo sincronizado al tempo (OFF, 1/8, 1/16, 1/32)
        if (tremCycleSamples > 0.0)
        {
            double phase = 0.0;
            if (hostRunning)
            {
                const double sampleOffset = (double) i;
                const double absSample = ppqAtChunkStart * samplesPerQuarter + sampleOffset;
                phase = std::fmod (absSample, tremCycleSamples) / tremCycleSamples;
            }
            else
            {
                phase = std::fmod (freeTremSampleCounter, tremCycleSamples) / tremCycleSamples;
            }

            if (phase < 0.0)
                phase += 1.0;

            const float tremGain = 0.15f + 0.85f * 0.5f * (1.0f - std::cos (kTwoPi * (float) phase));
            wetL *= tremGain;
            wetR *= tremGain;
        }
        freeTremSampleCounter += 1.0;

        // 5) Filtro resonante (paso bajo) sobre la señal húmeda
        const float cutoff = cutoffSmoothed.getNextValue();
        if ((filterCounter++ & 15) == 0)
            filter.setCutoffFrequency (cutoff);

        wetL = filter.processSample (0, wetL);
        wetR = filter.processSample (1, wetR);

        // 6) Mezcla equal-power + bypass + effectOn (ON/OFF escucha limpia)
        const float m   = mixSmoothed.getNextValue();
        const float b   = bypassSmoothed.getNextValue();
        const float eff = effectOnSmoothed.getNextValue();
        const float active = eff * (1.0f - b);

        const float wetGain = std::sin (m * kHalfPi);
        const float dryGain = std::cos (m * kHalfPi);

        const float dl = dryL[i];
        const float dr = dryR[i];
        const float pl = dl * dryGain + wetL * wetGain;
        const float pr = dr * dryGain + wetR * wetGain;

        dryL[i] = dl + (pl - dl) * active;
        dryR[i] = dr + (pr - dr) * active;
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

//==============================================================================
// Captura, carga, preescucha y render offline (hilo de mensajes)
//==============================================================================
bool BackVerbAudioProcessor::startRecording()
{
    if (maxSampleSamples <= 0)
        return false;

    if (recordActive.load())
        return true;

    stopPreview();

    sampleLength.store (0);
    recordedLength.store (0);
    trimStart.store (0.0f);
    trimEnd.store (1.0f);
    recordSession.store (true);
    recordActive.store (true);
    return true;
}

void BackVerbAudioProcessor::stopRecording()
{
    if (! recordSession.exchange (false))
        return;

    recordActive.store (false);
    waitWhileSet (audioInRecordBlock);   // el audio ya no escribe en sampleBuffer

    const int n = recordedLength.load();
    sampleLength.store (n >= kMinSampleSamples ? n : 0);
    trimStart.store (0.0f);
    trimEnd.store (1.0f);
}

double BackVerbAudioProcessor::getRecordedSeconds() const noexcept
{
    return (double) recordedLength.load() / currentSampleRate;
}

double BackVerbAudioProcessor::getSampleSeconds() const noexcept
{
    return (double) sampleLength.load() / currentSampleRate;
}

bool BackVerbAudioProcessor::loadSampleFromFile (const juce::File& file, juce::String& errorMessage)
{
    if (maxSampleSamples <= 0)
    {
        errorMessage = "The plugin is not ready yet. Start audio playback and try again.";
        return false;
    }

    stopPreview();
    stopRecording();

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
    {
        errorMessage = "Unsupported or unreadable audio file (WAV, AIFF, MP3 or FLAC).";
        return false;
    }

    const double srcRate = reader->sampleRate;
    const int numSrc = (int) juce::jmin (reader->lengthInSamples,
                                         (juce::int64) std::ceil (kMaxSampleSeconds * srcRate));

    juce::AudioBuffer<float> temp (2, juce::jmax (1, numSrc));
    temp.clear();

    if (! reader->read (&temp, 0, numSrc, 0, true, true))
    {
        errorMessage = "The audio file could not be decoded.";
        return false;
    }

    if (reader->numChannels < 2)
        temp.copyFrom (1, 0, temp, 0, 0, numSrc);   // mono -> estéreo

    sampleLength.store (0);   // invalida el sample actual mientras se reemplaza
    int outLen = 0;

    if (std::abs (srcRate - currentSampleRate) < 0.5)
    {
        outLen = juce::jmin (numSrc, maxSampleSamples);
        for (int ch = 0; ch < 2; ++ch)
            sampleBuffer.copyFrom (ch, 0, temp, ch, 0, outLen);
    }
    else
    {
        // Remuestreo a la frecuencia del plugin (hilo de mensajes: puede asignar memoria)
        const double ratio = srcRate / currentSampleRate;
        outLen = juce::jmin (maxSampleSamples, (int) std::floor ((double) numSrc / ratio));

        for (int ch = 0; ch < 2; ++ch)
        {
            juce::LagrangeInterpolator interpolator;
            interpolator.process (ratio, temp.getReadPointer (ch), sampleBuffer.getWritePointer (ch), outLen);
        }
    }

    if (outLen < kMinSampleSamples)
    {
        errorMessage = "The audio file is too short.";
        return false;
    }

    trimStart.store (0.0f);
    trimEnd.store (1.0f);
    sampleLength.store (outLen);
    return true;
}

bool BackVerbAudioProcessor::computePeaks (std::vector<float>& mins, std::vector<float>& maxs, int numBins) const
{
    const int total = sampleLength.load();
    if (total <= 0 || numBins <= 0 || recordActive.load())
        return false;

    mins.assign ((size_t) numBins, 0.0f);
    maxs.assign ((size_t) numBins, 0.0f);

    const float* l = sampleBuffer.getReadPointer (0);
    const float* r = sampleBuffer.getReadPointer (1);

    for (int b = 0; b < numBins; ++b)
    {
        const int s0 = (int) ((juce::int64) b * total / numBins);
        const int s1 = juce::jmax (s0 + 1, (int) ((juce::int64) (b + 1) * total / numBins));

        float mn = 0.0f, mx = 0.0f;
        for (int i = s0; i < s1 && i < total; ++i)
        {
            mn = juce::jmin (mn, l[i], r[i]);
            mx = juce::jmax (mx, l[i], r[i]);
        }

        mins[(size_t) b] = mn;
        maxs[(size_t) b] = mx;
    }

    return true;
}

void BackVerbAudioProcessor::setTrim (float start, float end) noexcept
{
    constexpr float minGap = 0.005f;
    start = juce::jlimit (0.0f, 1.0f - minGap, start);
    end   = juce::jlimit (start + minGap, 1.0f, end);

    trimStart.store (start);
    trimEnd.store (end);
}

//------------------------------------------------------------------------------
// Render offline v3.1:
// Si applyEffects == false (effectOn OFF): devuelve el fragmento original 100% limpio para audición de corte.
// Si applyEffects == true: Reverb (DECAY) -> [REVERSE | STUTTER] -> SWELL -> TREMOLO -> FILTER -> MIX
bool BackVerbAudioProcessor::renderTrimmedOffline (juce::AudioBuffer<float>& out, bool applyEffects) const
{
    if (! hasSample())
        return false;

    const int total = sampleLength.load();
    const int start = juce::jlimit (0, total - 1, (int) std::floor (trimStart.load() * (float) total));
    const int end   = juce::jlimit (start + 1, total, (int) std::ceil (trimEnd.load() * (float) total));
    const int segLen = end - start;

    if (segLen < kMinSampleSamples)
        return false;

    if (! applyEffects)
    {
        out.setSize (2, segLen, false, true, false);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, 0, sampleBuffer, ch, start, segLen);
        return true;
    }

    const float decay          = decayParam->load();
    const float swell          = swellParam->load();
    const float cutoff         = filterParam->load();
    const float mix            = mixParam->load();
    const int modeIdx          = juce::jlimit (0, 1, (int) std::lround (modeParam->load()));
    const int stutterRateIdx   = juce::jlimit (0, 2, (int) std::lround (stutterRateParam->load()));
    const int tremoloIdx       = juce::jlimit (0, 3, (int) std::lround (tremoloParam->load()));
    const bool isTempoSync     = tempoSyncParam->load() > 0.5f;
    const double sr            = currentSampleRate;
    const double bpm           = isTempoSync
        ? juce::jlimit (kMinBpm, kMaxBpm, lastHostBpm.load (std::memory_order_relaxed))
        : juce::jlimit (40.0, 240.0, (double) manualBpmParam->load());
    const double samplesPerQtr = 60.0 / bpm * sr;

    // El fragmento + la cola de la reverb (que al invertir pasa a ser la subida previa al impacto)
    const int tail = (int) std::ceil ((double) juce::jlimit (0.2f, (float) kMaxTailSeconds, decay) * sr);
    const int totalLen = segLen + tail;

    out.setSize (2, totalLen, false, true, false);
    out.clear();
    for (int ch = 0; ch < 2; ++ch)
        out.copyFrom (ch, 0, sampleBuffer, ch, start, segLen);

    // 1) Reverb 100% húmeda
    {
        constexpr int chunk = 512;
        juce::dsp::Reverb offlineReverb;
        offlineReverb.prepare ({ sr, (juce::uint32) chunk, 2 });
        offlineReverb.setParameters (makeReverbParams (decay));

        for (int pos = 0; pos < totalLen; pos += chunk)
        {
            const int n = juce::jmin (chunk, totalLen - pos);
            juce::dsp::AudioBlock<float> block (out.getArrayOfWritePointers(), 2, (size_t) pos, (size_t) n);
            offlineReverb.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
    }

    // 2) Motor Dual: REVERSE vs STUTTER
    const int edgeFade = juce::jmin (juce::roundToInt (0.005 * sr), totalLen / 4);

    if (modeIdx == 0)
    {
        // ---- REVERSE ----
        out.reverse (0, totalLen);
    }
    else
    {
        // ---- STUTTER (repeticiones rítmicas sincronizadas al BPM) ----
        const int sliceLen = juce::jlimit (64, totalLen,
                                           (int) std::round (kStutterQuarters[stutterRateIdx] * samplesPerQtr));
        const int sliceFade = juce::jmin (edgeFade, sliceLen / 6);

        juce::AudioBuffer<float> sliceBuf (2, sliceLen);
        for (int ch = 0; ch < 2; ++ch)
            sliceBuf.copyFrom (ch, 0, out, ch, 0, sliceLen);

        for (int i = 0; i < totalLen; ++i)
        {
            const int posInSlice = i % sliceLen;
            float env = 1.0f;

            if (sliceFade > 0 && posInSlice < sliceFade)
                env *= 0.5f * (1.0f - std::cos (kPi * (float) posInSlice / (float) sliceFade));

            const int remSlice = sliceLen - 1 - posInSlice;
            if (sliceFade > 0 && remSlice < sliceFade)
                env *= 0.5f * (1.0f - std::cos (kPi * (float) remSlice / (float) sliceFade));

            out.getWritePointer (0)[i] = sliceBuf.getSample (0, posInSlice) * env;
            out.getWritePointer (1)[i] = sliceBuf.getSample (1, posInSlice) * env;
        }
    }

    // 3) Curva exponencial de subida (SWELL) + fades de borde de 5 ms
    {
        const float k = 1.0f + 0.06f * swell;
        const float denom = std::exp (k) - 1.0f;
        const float swellNorm = swell * 0.01f;

        for (int i = 0; i < totalLen; ++i)
        {
            const float t = ((float) i + 0.5f) / (float) totalLen;
            const float expGain = (std::exp (k * t) - 1.0f) / denom;
            float gain = (modeIdx == 0) ? expGain : ((1.0f - swellNorm) + swellNorm * expGain);

            if (edgeFade > 0 && i < edgeFade)
                gain *= 0.5f * (1.0f - std::cos (kPi * (float) i / (float) edgeFade));

            const int remaining = totalLen - 1 - i;
            if (edgeFade > 0 && remaining < edgeFade)
                gain *= 0.5f * (1.0f - std::cos (kPi * (float) remaining / (float) edgeFade));

            out.getWritePointer (0)[i] *= gain;
            out.getWritePointer (1)[i] *= gain;
        }
    }

    // 4) Tremolo sincronizado al BPM (si está activo)
    if (tremoloIdx > 0)
    {
        const double tremCycle = juce::jmax (16.0, kTremoloQuarters[tremoloIdx] * samplesPerQtr);
        for (int i = 0; i < totalLen; ++i)
        {
            const double phase = std::fmod ((double) i, tremCycle) / tremCycle;
            const float tremGain = 0.15f + 0.85f * 0.5f * (1.0f - std::cos (kTwoPi * (float) phase));
            out.getWritePointer (0)[i] *= tremGain;
            out.getWritePointer (1)[i] *= tremGain;
        }
    }

    // 5) Filtro resonante (paso bajo)
    {
        juce::dsp::StateVariableTPTFilter<float> offlineFilter;
        offlineFilter.prepare ({ sr, (juce::uint32) totalLen, 2 });
        offlineFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        offlineFilter.setResonance (1.2f);
        offlineFilter.setCutoffFrequency (juce::jlimit (20.0f, (float) (sr * 0.45), cutoff));

        juce::dsp::AudioBlock<float> block (out);
        offlineFilter.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // 6) Ganancia (MIX, misma ley equal-power que el motor en tiempo real) + protección anti-clip
    out.applyGain (std::sin (juce::jlimit (0.0f, 1.0f, mix * 0.01f) * kHalfPi));

    const float peak = out.getMagnitude (0, totalLen);
    if (peak > 0.999f)
        out.applyGain (0.999f / peak);

    return true;
}

//------------------------------------------------------------------------------
bool BackVerbAudioProcessor::startPreview()
{
    if (! hasSample())
        return false;

    stopPreview();   // el audio deja de leer previewBuffer antes de reescribirlo

    const bool applyEffects = effectOnParam->load() > 0.5f;
    juce::AudioBuffer<float> rendered;
    if (! renderTrimmedOffline (rendered, applyEffects))
        return false;

    const int len = juce::jmin (rendered.getNumSamples(), previewCapacity);
    for (int ch = 0; ch < 2; ++ch)
        previewBuffer.copyFrom (ch, 0, rendered, ch, 0, len);

    previewLength.store (len);
    previewPos.store (0);
    previewing.store (true);
    return true;
}

void BackVerbAudioProcessor::stopPreview()
{
    previewing.store (false);
    waitWhileSet (audioInPreviewBlock);
}

float BackVerbAudioProcessor::getPreviewProgress() const noexcept
{
    const int len = previewLength.load();
    return len > 0 ? juce::jlimit (0.0f, 1.0f, (float) previewPos.load() / (float) len) : 0.0f;
}

//------------------------------------------------------------------------------
juce::File BackVerbAudioProcessor::renderTrimmedToTempFile()
{
    const bool applyEffects = effectOnParam->load() > 0.5f;
    juce::AudioBuffer<float> rendered;
    if (! renderTrimmedOffline (rendered, applyEffects))
        return {};

    const auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory);

    // Limpieza de renders antiguos (> 24 h)
    for (auto& f : tempDir.findChildFiles (juce::File::findFiles, false, "BackVerb_*.wav"))
        if (f.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::days (1.0))
            f.deleteFile();

    // Nombre único: BackVerb_Transition_<fecha_hora>.wav
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
    const auto file = tempDir.getNonexistentChildFile ("BackVerb_Transition_" + stamp, ".wav", false);

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr)
        return {};

    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), currentSampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        return {};

    stream.release();   // el writer es ahora el dueño del stream

    if (! writer->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples()))
        return {};

    writer.reset();     // cierra y vuelca el archivo
    return file;
}
