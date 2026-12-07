#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace BackVerb
{
    namespace ParamID
    {
        inline constexpr const char* decay  = "decay";
        inline constexpr const char* swell  = "swell";
        inline constexpr const char* filter = "filter";
        inline constexpr const char* mix    = "mix";
        inline constexpr const char* sync   = "sync";
        inline constexpr const char* bypass = "bypass";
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

        return layout;
    }
}
