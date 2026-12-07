#pragma once

#include <array>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"   // debe exponer: juce::AudioProcessorValueTreeState apvts;
#include "CustomLookAndFeel.h"
#include "Parameters.h"

//==============================================================================
// Visualizador: rejilla sincronizada al compás + onda creciente (reverb invertida)
class ReverseEnvelopeDisplay : public juce::Component
{
public:
    void setSyncIndex (int newIndex);   // 0 = 1/2, 1 = 1 BAR, 2 = 2 BARS, 3 = 4 BARS
    void setSwell (float newSwellPercent);

    void paint (juce::Graphics& g) override;

private:
    int syncIndex = 1;
    float swell = 60.0f;
};

//==============================================================================
// Perilla con título superior, arco neón y lectura numérica inferior
class KnobComponent : public juce::Component
{
public:
    enum class Format { Seconds, Percent, Hertz };

    KnobComponent (juce::AudioProcessorValueTreeState& apvts,
                   const juce::String& paramID,
                   const juce::String& title,
                   Format format);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String title;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobComponent)
};

//==============================================================================
// Botón con ícono vectorial de paleta de pintura (selector de tema)
class PaletteButton : public juce::Button
{
public:
    PaletteButton() : juce::Button ("Theme")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Theme");
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PaletteButton)
};

//==============================================================================
class BackVerbAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::ValueTree::Listener,
                                     private juce::AsyncUpdater
{
public:
    explicit BackVerbAudioProcessorEditor (BackVerbAudioProcessor&);
    ~BackVerbAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void applyPreset (int index);

    // ---- temas de color (persisten en apvts.state; no tocan el hilo de audio)
    BackVerbUI::Theme computeTheme() const;
    void applyTheme (const BackVerbUI::Theme& newTheme);
    void showThemeMenu();
    void showAccentPicker();
    void selectThemePreset (int index);
    void setCustomAccent (juce::Colour newAccent);

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void handleAsyncUpdate() override;

    BackVerbAudioProcessor& processorRef;
    juce::AudioProcessorValueTreeState& apvts;

    BackVerbUI::CustomLookAndFeel laf;

    // paneles (se recalculan en resized)
    juce::Rectangle<float> headerPanel, displayPanel, syncPanel, knobPanel;
    float uiScale = 1.0f;

    // cabecera
    juce::ComboBox presetBox;
    juce::ToggleButton bypassButton { "BYPASS" };
    PaletteButton paletteButton;

    // visualizador y sync
    ReverseEnvelopeDisplay display;
    std::array<juce::TextButton, 4> syncButtons;

    // perillas
    KnobComponent decayKnob;
    KnobComponent swellKnob;
    KnobComponent filterKnob;
    KnobComponent mixKnob;

    // attachments (declarados al final: se destruyen primero)
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    std::unique_ptr<juce::ParameterAttachment> syncAttachment;
    std::unique_ptr<juce::ParameterAttachment> swellAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackVerbAudioProcessorEditor)
};
