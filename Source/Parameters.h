#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace BackVerb
{
    namespace ParamID
    {
        inline constexpr const char* decay          = "decay";
        inline constexpr const char* swell          = "swell";
        inline constexpr const char* filter         = "filter";
        inline constexpr const char* panDepth       = "panDepth";
        inline constexpr const char* mix            = "mix";
        inline constexpr const char* sync           = "sync";
        inline constexpr const char* bypass         = "bypass";
        inline constexpr const char* mode           = "mode";
        inline constexpr const char* stutterRate    = "stutterRate";
        inline constexpr const char* stutterRepeats = "stutterRepeats";
        inline constexpr const char* tremolo        = "tremolo";
        inline constexpr const char* effectOn       = "effectOn";
        inline constexpr const char* tempoSync      = "tempoSync";
        inline constexpr const char* manualBpm      = "manualBpm";
        inline constexpr const char* fxPhone        = "fxPhone";
        inline constexpr const char* fxChorus       = "fxChorus";
        inline constexpr const char* fxReverb       = "fxReverb";
    }

    // Úsalo en el constructor del procesador:
    //   apvts (*this, nullptr, "PARAMETERS", BackVerb::createParameterLayout())
    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;

        // DECAY: 0.2 s - 8 s (skew para dar más resolución a tiempos cortos)
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::decay, 1 }, "Decay",
            NormalisableRange<float> (0.2f, 8.0f, 0.01f, 0.5f), 2.0f,
            AudioParameterFloatAttributes().withLabel ("s")));

        // SWELL: 0 - 100 %
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::swell, 1 }, "Swell",
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f,
            AudioParameterFloatAttributes().withLabel ("%")));

        // FILTER: 200 Hz - 20 kHz, escala logarítmica (centro del recorrido = 2 kHz)
        NormalisableRange<float> filterRange (200.0f, 20000.0f, 1.0f);
        filterRange.setSkewForCentre (2000.0f);
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::filter, 1 }, "Filter",
            filterRange, 8000.0f,
            AudioParameterFloatAttributes().withLabel ("Hz")));

        // PAN (v4.0): Auto-paneo estéreo rítmico (0.0% - 100.0%)
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::panDepth, 1 }, "Pan",
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            AudioParameterFloatAttributes().withLabel ("%")));

        // MIX: 0 - 100 %
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::mix, 1 }, "Mix",
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f,
            AudioParameterFloatAttributes().withLabel ("%")));

        // SYNC: duración de la transición
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ParamID::sync, 1 }, "Transition Length",
            StringArray { "1/2", "1 BAR", "2 BARS", "4 BARS" }, 1));

        // BYPASS
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::bypass, 1 }, "Bypass", false));

        // MODE (v3.0): Motor dual REVERSE / STUTTER
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ParamID::mode, 1 }, "Engine Mode",
            StringArray { "REVERSE", "STUTTER" }, 0));

        // STUTTER RATE (v3.0): Subdivisiones rítmicas sincronizadas al BPM
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ParamID::stutterRate, 1 }, "Stutter Rate",
            StringArray { "1/8", "1/16", "1/32" }, 1));

        // STUTTER REPEATS (v4.0): 2, 4, 8 repeticiones antes de continuar o LOOP continuo
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ParamID::stutterRepeats, 1 }, "Stutter Repeats",
            StringArray { "2", "4", "8", "LOOP" }, 1));

        // TREMOLO (v3.0): Modulación de amplitud sincronizada al tempo
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ParamID::tremolo, 1 }, "Tremolo",
            StringArray { "OFF", "1/8", "1/16", "1/32" }, 0));

        // EFFECT ON (v3.1): ON = procesado completo, OFF = escucha limpia del sample original
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::effectOn, 1 }, "Effect On", true));

        // TEMPO SYNC (v3.1): true = BPM del host/DAW, false = BPM manual
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::tempoSync, 1 }, "Tempo Sync", true));

        // MANUAL BPM (v3.1): 40.0 - 240.0 BPM (paso 0.1)
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ParamID::manualBpm, 1 }, "Manual BPM",
            NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f,
            AudioParameterFloatAttributes().withLabel ("BPM")));

        // VOCAL FX MODULES (v4.0): PHONE, CHORUS, REVERB
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::fxPhone, 1 }, "FX Phone", false));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::fxChorus, 1 }, "FX Chorus", false));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { ParamID::fxReverb, 1 }, "FX Reverb", true));

        return layout;
    }
}
