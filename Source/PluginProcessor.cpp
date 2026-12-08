#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kFallbackBpm          = 120.0;   // standalone / host sin tempo
    constexpr double kMinBpm               = 40.0;    // dimensiona los buffers
    constexpr double kMaxBpm               = 300.0;
    constexpr double kMaxWindowQuarters    = 16.0;    // 4 compases de 4/4
    constexpr double kEdgeFadeSeconds      = 0.005;
    constexpr double kMicroFadeSeconds     = 0.003;   // micro-crossfade de 3 ms para Stutter
    constexpr double kSmoothSeconds        = 0.02;
    constexpr double kBarMultipliers[4]    = { 0.5, 1.0, 2.0, 4.0 };    // 1/2, 1 BAR, 2 BARS, 4 BARS
    constexpr double kStutterQuarters[3]   = { 0.5, 0.25, 0.125 };      // 1/8, 1/16, 1/32
    constexpr int    kStutterRepeats[4]    = { 2, 4, 8, 0 };            // 2, 4, 8, LOOP (0 = continuo)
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

    // Saturación cálida normalizada para el modo PHONE
    inline float applyWarmPhoneSaturation (float x) noexcept
    {
        constexpr float drive = 1.85f;
        static const float norm = 1.0f / std::tanh (drive);
        return std::tanh (x * drive) * norm * 1.12f;
    }

    // Lectura interpolada linealmente desde una línea de retardo circular
    inline float readDelayLinear (const float* buf, int bufSize, int writePos, float delaySamples) noexcept
    {
        float readPos = (float) writePos - delaySamples;
        while (readPos < 0.0f)
            readPos += (float) bufSize;

        const int i0 = ((int) readPos) % bufSize;
        const int i1 = (i0 + 1) % bufSize;
        const float frac = readPos - std::floor (readPos);
        return buf[i0] * (1.0f - frac) + buf[i1] * frac;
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
    decayParam          = apvts.getRawParameterValue (BackVerb::ParamID::decay);
    swellParam          = apvts.getRawParameterValue (BackVerb::ParamID::swell);
    filterParam         = apvts.getRawParameterValue (BackVerb::ParamID::filter);
    panDepthParam       = apvts.getRawParameterValue (BackVerb::ParamID::panDepth);
    mixParam            = apvts.getRawParameterValue (BackVerb::ParamID::mix);
    syncParam           = apvts.getRawParameterValue (BackVerb::ParamID::sync);
    bypassParam         = apvts.getRawParameterValue (BackVerb::ParamID::bypass);
    modeParam           = apvts.getRawParameterValue (BackVerb::ParamID::mode);
    stutterRateParam    = apvts.getRawParameterValue (BackVerb::ParamID::stutterRate);
    stutterRepeatsParam = apvts.getRawParameterValue (BackVerb::ParamID::stutterRepeats);
    tremoloParam        = apvts.getRawParameterValue (BackVerb::ParamID::tremolo);
    effectOnParam       = apvts.getRawParameterValue (BackVerb::ParamID::effectOn);
    tempoSyncParam      = apvts.getRawParameterValue (BackVerb::ParamID::tempoSync);
    manualBpmParam      = apvts.getRawParameterValue (BackVerb::ParamID::manualBpm);
    fxPhoneParam        = apvts.getRawParameterValue (BackVerb::ParamID::fxPhone);
    fxChorusParam       = apvts.getRawParameterValue (BackVerb::ParamID::fxChorus);
    fxReverbParam       = apvts.getRawParameterValue (BackVerb::ParamID::fxReverb);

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

    // Preasignación de la línea de retardo del Chorus estéreo (hasta 50 ms)
    chorusBufferSize = (int) std::ceil (0.050 * currentSampleRate) + 8;
    chorusDelayBuffer.setSize (2, chorusBufferSize, false, true, false);
    chorusDelayBuffer.clear();
    chorusWritePos = 0;
    chorusPhase1 = 0.0;
    chorusPhase2 = 0.0;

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

    phoneHpFilter.prepare (spec);
    phoneHpFilter.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    phoneHpFilter.setCutoffFrequency (300.0f);
    phoneHpFilter.setResonance (0.95f);
    phoneHpFilter.reset();

    phoneLpFilter.prepare (spec);
    phoneLpFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    phoneLpFilter.setCutoffFrequency (3200.0f);
    phoneLpFilter.setResonance (1.35f);
    phoneLpFilter.reset();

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

    panDepthSmoothed.reset (currentSampleRate, kSmoothSeconds);
    panDepthSmoothed.setCurrentAndTargetValue (panDepthParam->load() * 0.01f);

    fxPhoneSmoothed.reset (currentSampleRate, kSmoothSeconds);
    fxPhoneSmoothed.setCurrentAndTargetValue (fxPhoneParam->load() > 0.5f ? 1.0f : 0.0f);

    fxChorusSmoothed.reset (currentSampleRate, kSmoothSeconds);
    fxChorusSmoothed.setCurrentAndTargetValue (fxChorusParam->load() > 0.5f ? 1.0f : 0.0f);

    fxReverbSmoothed.reset (currentSampleRate, kSmoothSeconds);
    fxReverbSmoothed.setCurrentAndTargetValue (fxReverbParam->load() > 0.5f ? 1.0f : 0.0f);

    cutoffSmoothed.reset (currentSampleRate, 0.03);
    cutoffSmoothed.setCurrentAndTargetValue (juce::jlimit (20.0f, maxCutoff, filterParam->load()));
    filter.setCutoffFrequency (cutoffSmoothed.getTargetValue());

    // Estado de ventana y smoothing de Auto-Pan (3 ms anti-clic)
    capIdx = 0;
    playIdx = 1;
    capPos = 0;
    capValidFrom = 0;
    playLen = 0;
    playPos = 0;
    playValidFrom = 0;
    fadeSamples = 0;
    microFadeSamples = juce::jmax (1, juce::roundToInt (kMicroFadeSeconds * currentSampleRate));
    currentPanL = 1.0f;
    currentPanR = 1.0f;
    panSmoothCoeff = 1.0f - std::exp (-1.0f / (0.003f * (float) currentSampleRate));
    hostWasPlaying = false;
    filterCounter = 0;
    lastDecay = -1.0f;
    freeTremSampleCounter = 0.0;
    freePanSampleCounter = 0.0;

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

    // ---- Parámetros v4.0: modo dual (REVERSE / STUTTER), Rate, Repeats, Tremolo, Auto-Pan
    const int modeIdx           = juce::jlimit (0, 1, (int) std::lround (modeParam->load()));
    const int stutterRateIdx    = juce::jlimit (0, 2, (int) std::lround (stutterRateParam->load()));
    const int stutterRepeatsIdx = juce::jlimit (0, 3, (int) std::lround (stutterRepeatsParam->load()));
    const int tremoloIdx        = juce::jlimit (0, 3, (int) std::lround (tremoloParam->load()));

    const int stutterSliceLen = juce::jlimit (64, maxWindowSamples,
                                              (int) std::lround (kStutterQuarters[stutterRateIdx] * samplesPerQuarter));
    const double tremCycleSamples = tremoloIdx > 0
        ? juce::jmax (16.0, kTremoloQuarters[tremoloIdx] * samplesPerQuarter)
        : 0.0;
    const double panCycleSamples = juce::jmax (32.0, 2.0 * samplesPerQuarter);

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
    panDepthSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, panDepthParam->load() * 0.01f));
    fxPhoneSmoothed.setTargetValue (fxPhoneParam->load() > 0.5f ? 1.0f : 0.0f);
    fxChorusSmoothed.setTargetValue (fxChorusParam->load() > 0.5f ? 1.0f : 0.0f);
    fxReverbSmoothed.setTargetValue (fxReverbParam->load() > 0.5f ? 1.0f : 0.0f);
    cutoffSmoothed.setTargetValue (juce::jlimit (20.0f, (float) (currentSampleRate * 0.45), filterParam->load()));

    // ---- Procesado en trozos del tamaño del scratch preasignado
    int offset = 0;
    while (offset < numSamples)
    {
        const int n = juce::jmin (scratchCapacity, numSamples - offset);
        const double chunkPpq = host.ppq + ((double) offset / samplesPerQuarter);
        processChunk (buffer, offset, n, windowLen, modeIdx, stutterSliceLen, stutterRepeatsIdx,
                      tremCycleSamples, panCycleSamples, chunkPpq, samplesPerQuarter, hostRunning);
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
                                           int stutterRepeatsIdx,
                                           double tremCycleSamples,
                                           double panCycleSamples,
                                           double ppqAtChunkStart,
                                           double samplesPerQuarter,
                                           bool hostRunning) noexcept
{
    // 1) Entrada -> reverb 100% húmeda (opcional según fxReverb)
    for (int ch = 0; ch < 2; ++ch)
        reverbBuffer.copyFrom (ch, 0, buffer, ch, offset, numSamples);

    const bool runReverb = fxReverbSmoothed.isSmoothing() || fxReverbSmoothed.getTargetValue() > 0.001f;
    if (runReverb)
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

    float* chBufL = chorusDelayBuffer.getWritePointer (0);
    float* chBufR = chorusDelayBuffer.getWritePointer (1);

    const double chorusStep1 = 0.65 / currentSampleRate;
    const double chorusStep2 = 1.15 / currentSampleRate;

    const int repeatCount = kStutterRepeats[stutterRepeatsIdx];   // 2, 4, 8 o 0 (LOOP)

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

        // 2) Captura circular: REVERSE usa mezcla directa dry->reverb; STUTTER conserva claridad de transiente + espacio
        const float revBlend = fxReverbSmoothed.getNextValue();
        if (modeIdx == 1)
        {
            const float dryMix = 1.0f - 0.28f * revBlend;
            const float wetMix = 0.65f * revBlend;
            capL[capPos] = dryL[i] * dryMix + revL[i] * wetMix;
            capR[capPos] = dryR[i] * dryMix + revR[i] * wetMix;
        }
        else
        {
            capL[capPos] = dryL[i] + (revL[i] - dryL[i]) * revBlend;
            capR[capPos] = dryR[i] + (revR[i] - dryR[i]) * revBlend;
        }
        ++capPos;

        // 3) Reproducción Dual: REVERSE (mode 0) o STUTTER RISER con REPEATS (mode 1) + envolvente exponencial SWELL (0% -> 100%)
        const float swell = swellSmoothed.getNextValue();
        float wetL = 0.0f, wetR = 0.0f;
        bool inStutterRepeat = false;
        int stutterRepIdx = 0;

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
                // ---- MODO STUTTER RISER (repeticiones 2/4/8 de la sílaba inicial con SWELL 0->1 + frase completa al 100%, o LOOP) ----
                const int avail = playLen - playValidFrom;
                if (avail > 0)
                {
                    const int effSlice = juce::jlimit (1, avail, stutterSliceLen);
                    const int microFade = juce::jmin (microFadeSamples, effSlice / 4);
                    const int stutterTotal = repeatCount > 0 ? juce::jmin (playLen, repeatCount * effSlice) : playLen;

                    const float k = 1.5f + 0.06f * swell;
                    const float denom = std::exp (k) - 1.0f;

                    if (repeatCount == 0 || playPos < stutterTotal)
                    {
                        inStutterRepeat = true;
                        stutterRepIdx = playPos / effSlice;
                        const int posInSlice = playPos % effSlice;
                        const int idx = playValidFrom + posInSlice;

                        // Subida exponencial obligatoria de 0.0 (silencio) a 1.0 (impacto final) sobre las repeticiones Stutter
                        const float t = ((float) playPos + 0.5f) / (float) juce::jmax (1, stutterTotal);
                        float gain = (std::exp (k * t) - 1.0f) / denom;

                        if (microFade > 0 && posInSlice < microFade)
                            gain *= 0.5f * (1.0f - std::cos (kPi * (float) posInSlice / (float) microFade));

                        const int remSlice = effSlice - 1 - posInSlice;
                        if (microFade > 0 && remSlice < microFade)
                            gain *= 0.5f * (1.0f - std::cos (kPi * (float) remSlice / (float) microFade));

                        wetL = playL[idx] * gain;
                        wetR = playR[idx] * gain;
                    }
                    else
                    {
                        // Tras completar 2, 4 u 8 repeticiones, dispara la frase completa al 100% de impacto sin caída de volumen
                        const int afterPos = playPos - stutterTotal;
                        const int idx = playValidFrom + afterPos;
                        if (idx < playLen)
                        {
                            float gain = 1.0f;
                            if (microFade > 0 && afterPos < microFade)
                                gain *= 0.5f * (1.0f - std::cos (kPi * (float) afterPos / (float) microFade));

                            const int remaining = playLen - 1 - idx;
                            if (fadeSamples > 0 && remaining < fadeSamples)
                                gain *= 0.5f * (1.0f - std::cos (kPi * (float) remaining / (float) fadeSamples));

                            wetL = playL[idx] * gain;
                            wetR = playR[idx] * gain;
                        }
                    }
                }
            }

            ++playPos;
        }

        // 4) Tremolo sincronizado al tempo (OFF, 1/8, 1/16, 1/32)
        double tremPhaseForPan = 0.0;
        if (tremCycleSamples > 0.0)
        {
            double phase = 0.0;
            double twoCyclePhase = 0.0;
            if (hostRunning)
            {
                const double absSample = ppqAtChunkStart * samplesPerQuarter + (double) i;
                phase = std::fmod (absSample, tremCycleSamples) / tremCycleSamples;
                twoCyclePhase = std::fmod (absSample, tremCycleSamples * 2.0) / (tremCycleSamples * 2.0);
            }
            else
            {
                phase = std::fmod (freeTremSampleCounter, tremCycleSamples) / tremCycleSamples;
                twoCyclePhase = std::fmod (freeTremSampleCounter, tremCycleSamples * 2.0) / (tremCycleSamples * 2.0);
            }

            if (phase < 0.0) phase += 1.0;
            if (twoCyclePhase < 0.0) twoCyclePhase += 1.0;
            tremPhaseForPan = twoCyclePhase;

            const float tremGain = 0.15f + 0.85f * 0.5f * (1.0f - std::cos (kTwoPi * (float) phase));
            wetL *= tremGain;
            wetR *= tremGain;
        }
        freeTremSampleCounter += 1.0;

        // 5) Auto-Paneo Estéreo Rítmico (v4.0): alterna L/R por repetición STUTTER, pulso TREMOLO o LFO BPM
        const float panDepth = panDepthSmoothed.getNextValue();
        float targetPanL = 1.0f;
        float targetPanR = 1.0f;

        if (panDepth > 0.0005f)
        {
            float bipolarPan = 0.0f;
            if (inStutterRepeat)
            {
                bipolarPan = (stutterRepIdx & 1) == 0 ? -1.0f : 1.0f;
            }
            else if (tremCycleSamples > 0.0)
            {
                bipolarPan = std::sin (kTwoPi * (float) tremPhaseForPan);
            }
            else
            {
                double panPhase = 0.0;
                if (hostRunning)
                {
                    const double absSample = ppqAtChunkStart * samplesPerQuarter + (double) i;
                    panPhase = std::fmod (absSample, panCycleSamples) / panCycleSamples;
                }
                else
                {
                    panPhase = std::fmod (freePanSampleCounter, panCycleSamples) / panCycleSamples;
                }
                if (panPhase < 0.0)
                    panPhase += 1.0;

                bipolarPan = std::sin (kTwoPi * (float) panPhase);
            }

            const float panPos = juce::jlimit (-1.0f, 1.0f, bipolarPan * panDepth);
            targetPanL = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f - panPos));
            targetPanR = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f + panPos));
        }

        currentPanL += (targetPanL - currentPanL) * panSmoothCoeff;
        currentPanR += (targetPanR - currentPanR) * panSmoothCoeff;
        wetL *= currentPanL;
        wetR *= currentPanR;
        freePanSampleCounter += 1.0;

        // 6) Filtro resonante (paso bajo) sobre la señal húmeda
        const float cutoff = cutoffSmoothed.getNextValue();
        if ((filterCounter++ & 15) == 0)
            filter.setCutoffFrequency (cutoff);

        wetL = filter.processSample (0, wetL);
        wetR = filter.processSample (1, wetR);

        // 7) Módulo PHONE (v4.0): Paso-banda resonante 300 Hz - 3.2 kHz + saturación cálida
        const float phoneMix = fxPhoneSmoothed.getNextValue();
        if (phoneMix > 0.0005f || fxPhoneSmoothed.isSmoothing())
        {
            float pL = phoneLpFilter.processSample (0, phoneHpFilter.processSample (0, wetL));
            float pR = phoneLpFilter.processSample (1, phoneHpFilter.processSample (1, wetR));
            pL = applyWarmPhoneSaturation (pL);
            pR = applyWarmPhoneSaturation (pR);

            wetL += (pL - wetL) * phoneMix;
            wetR += (pR - wetR) * phoneMix;
        }

        // 8) Módulo CHORUS estéreo (v4.0): 2 líneas de retardo moduladas (12 - 22 ms)
        chBufL[chorusWritePos] = wetL;
        chBufR[chorusWritePos] = wetR;

        const float chorusMix = fxChorusSmoothed.getNextValue();
        if (chorusMix > 0.0005f || fxChorusSmoothed.isSmoothing())
        {
            const float d1L = (17.0f + 5.0f * std::sin (kTwoPi * (float) chorusPhase1)) * 0.001f * (float) currentSampleRate;
            const float d1R = (17.0f + 5.0f * std::cos (kTwoPi * (float) chorusPhase1)) * 0.001f * (float) currentSampleRate;
            const float d2L = (16.5f + 4.2f * std::sin (kTwoPi * (float) chorusPhase2 + 1.0f)) * 0.001f * (float) currentSampleRate;
            const float d2R = (16.5f + 4.2f * std::cos (kTwoPi * (float) chorusPhase2 + 1.0f)) * 0.001f * (float) currentSampleRate;

            const float cL = wetL * 0.58f
                           + 0.32f * readDelayLinear (chBufL, chorusBufferSize, chorusWritePos, d1L)
                           + 0.28f * readDelayLinear (chBufL, chorusBufferSize, chorusWritePos, d2L);
            const float cR = wetR * 0.58f
                           + 0.32f * readDelayLinear (chBufR, chorusBufferSize, chorusWritePos, d1R)
                           + 0.28f * readDelayLinear (chBufR, chorusBufferSize, chorusWritePos, d2R);

            wetL += (cL - wetL) * chorusMix;
            wetR += (cR - wetR) * chorusMix;
        }

        chorusWritePos = (chorusWritePos + 1) % chorusBufferSize;
        chorusPhase1 += chorusStep1;
        if (chorusPhase1 >= 1.0) chorusPhase1 -= 1.0;
        chorusPhase2 += chorusStep2;
        if (chorusPhase2 >= 1.0) chorusPhase2 -= 1.0;

        // 9) Mezcla equal-power + bypass + effectOn (ON/OFF escucha limpia)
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
// Render offline v4.0:
// Si applyEffects == false (effectOn OFF): devuelve el fragmento original 100% limpio para audición de corte.
// Si applyEffects == true:
//   - REVERSE: (Reverb opcional) -> REVERSE -> SWELL exponencial (0->1) -> TREMOLO -> AUTO-PAN -> FILTER -> PHONE -> CHORUS -> MIX
//   - STUTTER: Sílaba exacta al BPM x REPEATS con SWELL exponencial (0->1) -> Frase completa (100%) -> (Reverb con cola natural) -> TREMOLO -> AUTO-PAN -> FILTER -> PHONE -> CHORUS -> MIX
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

    const float decay             = decayParam->load();
    const float swell             = swellParam->load();
    const float cutoff            = filterParam->load();
    const float panDepth          = juce::jlimit (0.0f, 1.0f, panDepthParam->load() * 0.01f);
    const float mix               = mixParam->load();
    const int modeIdx             = juce::jlimit (0, 1, (int) std::lround (modeParam->load()));
    const int stutterRateIdx      = juce::jlimit (0, 2, (int) std::lround (stutterRateParam->load()));
    const int stutterRepeatsIdx   = juce::jlimit (0, 3, (int) std::lround (stutterRepeatsParam->load()));
    const int tremoloIdx          = juce::jlimit (0, 3, (int) std::lround (tremoloParam->load()));
    const bool isTempoSync        = tempoSyncParam->load() > 0.5f;
    const bool usePhone           = fxPhoneParam->load() > 0.5f;
    const bool useChorus          = fxChorusParam->load() > 0.5f;
    const bool useReverb          = fxReverbParam->load() > 0.5f;
    const double sr               = currentSampleRate;
    const double bpm              = isTempoSync
        ? juce::jlimit (kMinBpm, kMaxBpm, lastHostBpm.load (std::memory_order_relaxed))
        : juce::jlimit (40.0, 240.0, (double) manualBpmParam->load());
    const double samplesPerQtr    = 60.0 / bpm * sr;

    const int tail = useReverb
        ? (int) std::ceil ((double) juce::jlimit (0.2f, (float) kMaxTailSeconds, decay) * sr)
        : 0;
    const int maxOutCap = previewCapacity > 0
        ? previewCapacity
        : (int) std::ceil ((kMaxSampleSeconds + kMaxTailSeconds) * sr);

    int totalLen = 0;
    int stutterTotalSamples = 0;
    int stutterSliceLen = 0;

    if (modeIdx == 0)
    {
        // ---- MODO REVERSE ----
        const int baseLen = juce::jmin (maxOutCap, segLen + tail);
        totalLen = baseLen;
        out.setSize (2, baseLen, false, true, false);
        out.clear();

        const int copyLen = juce::jmin (segLen, baseLen);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, 0, sampleBuffer, ch, start, copyLen);

        if (useReverb)
        {
            constexpr int chunk = 512;
            juce::dsp::Reverb offlineReverb;
            offlineReverb.prepare ({ sr, (juce::uint32) chunk, 2 });
            offlineReverb.setParameters (makeReverbParams (decay));

            for (int pos = 0; pos < baseLen; pos += chunk)
            {
                const int n = juce::jmin (chunk, baseLen - pos);
                juce::dsp::AudioBlock<float> block (out.getArrayOfWritePointers(), 2, (size_t) pos, (size_t) n);
                offlineReverb.process (juce::dsp::ProcessContextReplacing<float> (block));
            }
        }

        out.reverse (0, totalLen);

        // Curva exponencial SWELL (0.0 -> 1.0) + fades de borde de 5 ms
        const int edgeFade = juce::jmin (juce::roundToInt (kEdgeFadeSeconds * sr), totalLen / 4);
        const float k = 1.0f + 0.06f * swell;
        const float denom = std::exp (k) - 1.0f;

        float* outL = out.getWritePointer (0);
        float* outR = out.getWritePointer (1);
        for (int i = 0; i < totalLen; ++i)
        {
            const float t = ((float) i + 0.5f) / (float) totalLen;
            float gain = (std::exp (k * t) - 1.0f) / denom;

            if (edgeFade > 0 && i < edgeFade)
                gain *= 0.5f * (1.0f - std::cos (kPi * (float) i / (float) edgeFade));

            const int remaining = totalLen - 1 - i;
            if (edgeFade > 0 && remaining < edgeFade)
                gain *= 0.5f * (1.0f - std::cos (kPi * (float) remaining / (float) edgeFade));

            outL[i] *= gain;
            outR[i] *= gain;
        }
    }
    else
    {
        // ---- MODO STUTTER RISER PROFESIONAL ----
        // 1) Toma la sílaba inicial exacta según BPM (1/8, 1/16, 1/32) sobre el audio limpio original
        const int sliceLen = juce::jlimit (64, segLen,
                                           (int) std::round (kStutterQuarters[stutterRateIdx] * samplesPerQtr));
        stutterSliceLen = sliceLen;
        const int microFade = juce::jmin (juce::roundToInt (kMicroFadeSeconds * sr), sliceLen / 4);
        const int repeatCount = kStutterRepeats[stutterRepeatsIdx];

        juce::AudioBuffer<float> segBuf (2, segLen);
        for (int ch = 0; ch < 2; ++ch)
            segBuf.copyFrom (ch, 0, sampleBuffer, ch, start, segLen);

        const float k = 1.5f + 0.06f * swell;
        const float denom = std::exp (k) - 1.0f;

        const float* segL = segBuf.getReadPointer (0);
        const float* segR = segBuf.getReadPointer (1);

        if (repeatCount == 0)
        {
            // LOOP continuo con subida exponencial SWELL (0.0 -> 1.0)
            const int loopAudioLen = juce::jmin (maxOutCap, juce::jmax (segLen, sliceLen * 8));
            const int postTail = useReverb ? juce::jmin (tail, juce::jmax (0, maxOutCap - loopAudioLen)) : 0;
            totalLen = loopAudioLen + postTail;
            stutterTotalSamples = loopAudioLen;

            out.setSize (2, totalLen, false, true, false);
            out.clear();

            float* outL = out.getWritePointer (0);
            float* outR = out.getWritePointer (1);
            const int endFade = juce::jmin (juce::roundToInt (kEdgeFadeSeconds * sr), loopAudioLen / 4);

            for (int i = 0; i < loopAudioLen; ++i)
            {
                const int posInSlice = i % sliceLen;
                const float t = ((float) i + 0.5f) / (float) loopAudioLen;
                float env = (std::exp (k * t) - 1.0f) / denom;

                if (microFade > 0 && posInSlice < microFade)
                    env *= 0.5f * (1.0f - std::cos (kPi * (float) posInSlice / (float) microFade));

                const int remSlice = sliceLen - 1 - posInSlice;
                if (microFade > 0 && remSlice < microFade)
                    env *= 0.5f * (1.0f - std::cos (kPi * (float) remSlice / (float) microFade));

                const int remAudio = loopAudioLen - 1 - i;
                if (endFade > 0 && remAudio < endFade)
                    env *= 0.5f * (1.0f - std::cos (kPi * (float) remAudio / (float) endFade));

                outL[i] = segL[posInSlice] * env;
                outR[i] = segR[posInSlice] * env;
            }
        }
        else
        {
            // 2, 4 u 8 repeticiones con subida exponencial SWELL (0.0 -> 1.0) seguidas de la frase completa al 100%
            const int stutterLen = repeatCount * sliceLen;
            const int audioLen = juce::jmin (maxOutCap, stutterLen + segLen);
            const int postTail = useReverb ? juce::jmin (tail, juce::jmax (0, maxOutCap - audioLen)) : 0;
            totalLen = audioLen + postTail;
            stutterTotalSamples = juce::jmin (audioLen, stutterLen);
            const int phraseLen = juce::jmax (0, audioLen - stutterTotalSamples);

            out.setSize (2, totalLen, false, true, false);
            out.clear();

            float* outL = out.getWritePointer (0);
            float* outR = out.getWritePointer (1);

            for (int i = 0; i < stutterTotalSamples; ++i)
            {
                const int posInSlice = i % sliceLen;
                const float t = ((float) i + 0.5f) / (float) juce::jmax (1, stutterTotalSamples);
                float env = (std::exp (k * t) - 1.0f) / denom;

                if (microFade > 0 && posInSlice < microFade)
                    env *= 0.5f * (1.0f - std::cos (kPi * (float) posInSlice / (float) microFade));

                const int remSlice = sliceLen - 1 - posInSlice;
                if (microFade > 0 && remSlice < microFade)
                    env *= 0.5f * (1.0f - std::cos (kPi * (float) remSlice / (float) microFade));

                outL[i] = segL[posInSlice] * env;
                outR[i] = segR[posInSlice] * env;
            }

            if (phraseLen > 0)
            {
                const int endFade = juce::jmin (juce::roundToInt (kEdgeFadeSeconds * sr), phraseLen / 4);
                for (int i = 0; i < phraseLen; ++i)
                {
                    float env = 1.0f;
                    if (microFade > 0 && i < microFade)
                        env *= 0.5f * (1.0f - std::cos (kPi * (float) i / (float) microFade));

                    const int remPhrase = phraseLen - 1 - i;
                    if (endFade > 0 && remPhrase < endFade)
                        env *= 0.5f * (1.0f - std::cos (kPi * (float) remPhrase / (float) endFade));

                    outL[stutterTotalSamples + i] = segL[i] * env;
                    outR[stutterTotalSamples + i] = segR[i] * env;
                }
            }
        }

        // Reverb en paralelo con cola natural tras la frase completa (conservando pegada y definición de la sílaba)
        if (useReverb && totalLen > 0)
        {
            juce::AudioBuffer<float> revBuf (2, totalLen);
            for (int ch = 0; ch < 2; ++ch)
                revBuf.copyFrom (ch, 0, out, ch, 0, totalLen);

            constexpr int chunk = 512;
            juce::dsp::Reverb offlineReverb;
            offlineReverb.prepare ({ sr, (juce::uint32) chunk, 2 });
            offlineReverb.setParameters (makeReverbParams (decay));

            for (int pos = 0; pos < totalLen; pos += chunk)
            {
                const int n = juce::jmin (chunk, totalLen - pos);
                juce::dsp::AudioBlock<float> block (revBuf.getArrayOfWritePointers(), 2, (size_t) pos, (size_t) n);
                offlineReverb.process (juce::dsp::ProcessContextReplacing<float> (block));
            }

            const float* revL = revBuf.getReadPointer (0);
            const float* revR = revBuf.getReadPointer (1);
            float* outL = out.getWritePointer (0);
            float* outR = out.getWritePointer (1);
            const int endFade = juce::jmin (juce::roundToInt (kEdgeFadeSeconds * sr), totalLen / 4);

            for (int i = 0; i < totalLen; ++i)
            {
                float l = outL[i] * 0.72f + revL[i] * 0.65f;
                float r = outR[i] * 0.72f + revR[i] * 0.65f;

                const int rem = totalLen - 1 - i;
                if (endFade > 0 && rem < endFade)
                {
                    const float f = 0.5f * (1.0f - std::cos (kPi * (float) rem / (float) endFade));
                    l *= f;
                    r *= f;
                }

                outL[i] = l;
                outR[i] = r;
            }
        }
    }

    // 4) Tremolo sincronizado al BPM (si está activo)
    const double tremCycle = tremoloIdx > 0
        ? juce::jmax (16.0, kTremoloQuarters[tremoloIdx] * samplesPerQtr)
        : 0.0;

    if (tremCycle > 0.0)
    {
        for (int i = 0; i < totalLen; ++i)
        {
            const double phase = std::fmod ((double) i, tremCycle) / tremCycle;
            const float tremGain = 0.15f + 0.85f * 0.5f * (1.0f - std::cos (kTwoPi * (float) phase));
            out.getWritePointer (0)[i] *= tremGain;
            out.getWritePointer (1)[i] *= tremGain;
        }
    }

    // 5) Auto-Paneo Estéreo Rítmico (v4.0)
    if (panDepth > 0.0005f)
    {
        const double panCycle = juce::jmax (32.0, 2.0 * samplesPerQtr);
        const float offPanSmooth = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));
        float pL = 1.0f, pR = 1.0f;

        for (int i = 0; i < totalLen; ++i)
        {
            float bipolarPan = 0.0f;
            if (modeIdx == 1 && stutterSliceLen > 0 && i < stutterTotalSamples)
            {
                const int rep = i / stutterSliceLen;
                bipolarPan = (rep & 1) == 0 ? -1.0f : 1.0f;
            }
            else if (tremCycle > 0.0)
            {
                const double twoPhase = std::fmod ((double) i, tremCycle * 2.0) / (tremCycle * 2.0);
                bipolarPan = std::sin (kTwoPi * (float) twoPhase);
            }
            else
            {
                const double panPhase = std::fmod ((double) i, panCycle) / panCycle;
                bipolarPan = std::sin (kTwoPi * (float) panPhase);
            }

            const float panPos = juce::jlimit (-1.0f, 1.0f, bipolarPan * panDepth);
            const float tL = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f - panPos));
            const float tR = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f + panPos));
            pL += (tL - pL) * offPanSmooth;
            pR += (tR - pR) * offPanSmooth;

            out.getWritePointer (0)[i] *= pL;
            out.getWritePointer (1)[i] *= pR;
        }
    }

    // 6) Filtro resonante (paso bajo)
    {
        juce::dsp::StateVariableTPTFilter<float> offlineFilter;
        offlineFilter.prepare ({ sr, (juce::uint32) totalLen, 2 });
        offlineFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        offlineFilter.setResonance (1.2f);
        offlineFilter.setCutoffFrequency (juce::jlimit (20.0f, (float) (sr * 0.45), cutoff));

        juce::dsp::AudioBlock<float> block (out);
        offlineFilter.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // 7) Módulo PHONE (v4.0)
    if (usePhone)
    {
        juce::dsp::StateVariableTPTFilter<float> offHp, offLp;
        offHp.prepare ({ sr, (juce::uint32) totalLen, 2 });
        offHp.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        offHp.setCutoffFrequency (300.0f);
        offHp.setResonance (0.95f);

        offLp.prepare ({ sr, (juce::uint32) totalLen, 2 });
        offLp.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        offLp.setCutoffFrequency (3200.0f);
        offLp.setResonance (1.35f);

        juce::dsp::AudioBlock<float> block (out);
        offHp.process (juce::dsp::ProcessContextReplacing<float> (block));
        offLp.process (juce::dsp::ProcessContextReplacing<float> (block));

        float* outL = out.getWritePointer (0);
        float* outR = out.getWritePointer (1);
        for (int i = 0; i < totalLen; ++i)
        {
            outL[i] = applyWarmPhoneSaturation (outL[i]);
            outR[i] = applyWarmPhoneSaturation (outR[i]);
        }
    }

    // 8) Módulo CHORUS estéreo (v4.0)
    if (useChorus)
    {
        const int offChSize = (int) std::ceil (0.050 * sr) + 8;
        juce::AudioBuffer<float> offChBuf (2, offChSize);
        offChBuf.clear();

        int wPos = 0;
        double ph1 = 0.0, ph2 = 0.0;
        const double st1 = 0.65 / sr;
        const double st2 = 1.15 / sr;

        float* chL = offChBuf.getWritePointer (0);
        float* chR = offChBuf.getWritePointer (1);
        float* outL = out.getWritePointer (0);
        float* outR = out.getWritePointer (1);

        for (int i = 0; i < totalLen; ++i)
        {
            const float inL = outL[i];
            const float inR = outR[i];
            chL[wPos] = inL;
            chR[wPos] = inR;

            const float d1L = (17.0f + 5.0f * std::sin (kTwoPi * (float) ph1)) * 0.001f * (float) sr;
            const float d1R = (17.0f + 5.0f * std::cos (kTwoPi * (float) ph1)) * 0.001f * (float) sr;
            const float d2L = (16.5f + 4.2f * std::sin (kTwoPi * (float) ph2 + 1.0f)) * 0.001f * (float) sr;
            const float d2R = (16.5f + 4.2f * std::cos (kTwoPi * (float) ph2 + 1.0f)) * 0.001f * (float) sr;

            outL[i] = inL * 0.58f
                    + 0.32f * readDelayLinear (chL, offChSize, wPos, d1L)
                    + 0.28f * readDelayLinear (chL, offChSize, wPos, d2L);
            outR[i] = inR * 0.58f
                    + 0.32f * readDelayLinear (chR, offChSize, wPos, d1R)
                    + 0.28f * readDelayLinear (chR, offChSize, wPos, d2R);

            wPos = (wPos + 1) % offChSize;
            ph1 += st1; if (ph1 >= 1.0) ph1 -= 1.0;
            ph2 += st2; if (ph2 >= 1.0) ph2 -= 1.0;
        }
    }

    // 9) Ganancia (MIX, misma ley equal-power que el motor en tiempo real) + protección anti-clip
    out.applyGain (std::sin (juce::jlimit (0.0f, 1.0f, mix * 0.01f) * kHalfPi));

    const float peak = out.getMagnitude (0, totalLen);
    if (peak > 0.999f)
        out.applyGain (0.999f / peak);

    return true;
}

//------------------------------------------------------------------------------
bool BackVerbAudioProcessor::startPreview()
{
    return startPreviewFromSampleNorm (trimStart.load());
}

bool BackVerbAudioProcessor::startPreviewFromSampleNorm (float normPosInSample)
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

    const float t0 = trimStart.load();
    const float t1 = trimEnd.load();
    const float frac = juce::jlimit (0.0f, 0.98f, (normPosInSample - t0) / juce::jmax (0.0001f, t1 - t0));
    const int startOffset = juce::jlimit (0, juce::jmax (0, len - 1), juce::roundToInt (frac * (float) len));

    previewLength.store (len);
    previewPos.store (startOffset);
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
