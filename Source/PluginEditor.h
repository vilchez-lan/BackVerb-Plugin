#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"   // debe exponer: juce::AudioProcessorValueTreeState apvts;
#include "CustomLookAndFeel.h"
#include "Parameters.h"

//==============================================================================
// Visualizador: rejilla sincronizada al compás + onda creciente (modo sintético),
// o forma de onda real con marcadores de recorte (modo muestra, v2.0)
class ReverseEnvelopeDisplay : public juce::Component
{
public:
    void setSyncIndex (int newIndex);   // 0 = 1/2, 1 = 1 BAR, 2 = 2 BARS, 3 = 4 BARS
    void setSwell (float newSwellPercent);

    // ---- modo muestra
    void setPeaks (std::vector<float> mins, std::vector<float> maxs);   // vacío = vuelve al modo sintético
    void clearPeaks();
    bool hasPeaks() const noexcept { return ! peakMax.empty(); }
    void setTrim (float start, float end);                              // normalizado 0..1
    void setSampleSeconds (double seconds);
    void setRecording (bool isRecording, double seconds);
    void setPlayhead (float progress);                                  // < 0 = oculto

    std::function<void (float, float)> onTrimChanged;                   // (start, end)

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    enum class Drag { none, start, end };

    void paintSynthetic (juce::Graphics& g);
    Drag pickMarker (float x) const;
    float xToNorm (float x) const;

    int syncIndex = 1;
    float swell = 60.0f;

    std::vector<float> peakMin, peakMax;
    float trimStart = 0.0f, trimEnd = 1.0f;
    double sampleSeconds = 0.0;
    bool recording = false;
    double recordSeconds = 0.0;
    float playhead = -1.0f;
    Drag activeDrag = Drag::none;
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
// "DRAG WAV": al arrastrar, renderiza el recorte y lo entrega al DAW como archivo externo
class DragWavButton : public juce::Component
{
public:
    DragWavButton()
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setRepaintsOnMouseActivity (true);
    }

    std::function<juce::File()> renderFile;   // render offline -> .wav temporal

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;

private:
    bool dragStarted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DragWavButton)
};

//==============================================================================
class BackVerbAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::ValueTree::Listener,
                                     private juce::AsyncUpdater,
                                     private juce::Timer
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

    // ---- sample v2.0
    void refreshSampleDisplay();
    void toggleRecording();
    void togglePreview();
    void launchFileChooser();
    void loadSampleFile (const juce::File& file);

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;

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

    // visualizador, barra de sample y sync
    ReverseEnvelopeDisplay display;
    juce::TextButton recButton  { "REC" };
    juce::TextButton loadButton { "LOAD" };
    juce::TextButton playButton { "PLAY" };
    DragWavButton dragButton;
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool wasRecording = false;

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
