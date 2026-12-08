#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "CustomLookAndFeel.h"
#include "Parameters.h"

//==============================================================================
// Visualizador v4.0:
// - Reposo: fondo negro (#0A0A0A) con rejilla cuadriculada limpia y vacía
// - Grabación (REC): pulso rojo y barra de progreso (máx. 30 s)
// - Muestra cargada: onda original suavizada + forma de onda procesada vectorial
//   en vivo según SWELL, DECAY, MODE, STUTTER REPEATS, TREMOLO, effectOn y marcadores Start/End
// - Disparo rápido (Click-to-Preview) con clic central o Alt+Clic sobre cualquier punto
// - Auto-Zoom automático al soltar el recorte (trimStart..trimEnd + 8% margen),
//   zoom horizontal centrado en el cursor, pan/scrollbar y lectura exacta de tiempo
// - Hereda de FileDragAndDropTarget (.wav, .aif, .aiff, .mp3, .flac)
class ReverseEnvelopeDisplay : public juce::Component,
                               public juce::FileDragAndDropTarget
{
public:
    void setSyncIndex (int newIndex);           // 0 = 1/2, 1 = 1 BAR, 2 = 2 BARS, 3 = 4 BARS
    void setSwell (float newSwellPercent);
    void setDecay (float newDecaySeconds);
    void setMode (int newModeIndex);            // 0 = REVERSE, 1 = STUTTER
    void setStutterRate (int newRateIndex);     // 0 = 1/8, 1 = 1/16, 2 = 1/32
    void setStutterRepeats (int newRepIndex);   // 0 = 2, 1 = 4, 2 = 8, 3 = LOOP
    void setTremolo (int newTremoloIndex);      // 0 = OFF, 1 = 1/8, 2 = 1/16, 3 = 1/32
    void setEffectOn (bool isOn);
    void setBpm (double newBpm);

    // ---- modo muestra
    void setPeaks (std::vector<float> mins, std::vector<float> maxs);
    void clearPeaks();
    bool hasPeaks() const noexcept { return ! peakMax.empty(); }
    void setTrim (float start, float end);                              // normalizado 0..1
    void setSampleSeconds (double seconds);
    void setRecording (bool isRecording, double seconds);
    void setPlayhead (float progress);                                  // < 0 = oculto

    void resetZoom();                                                   // restaura viewStartNorm=0, viewEndNorm=1
    void autoFitSelection();                                            // encuadra trimStart..trimEnd + 8% margen
    bool isZoomed() const noexcept { return viewStartNorm > 0.001f || viewEndNorm < 0.999f; }

    std::function<void (float, float)> onTrimChanged;                   // (start, end)
    std::function<void()> onTrimReleased;                               // al soltar marcador Start/End
    std::function<void()> onViewChanged;                                // notifica cambio de zoom/vista
    std::function<void (float)> onClickToPreview;                       // clic central o Alt+Clic -> PLAY desde punto
    std::function<void (const juce::File&)> onFileDropped;              // drag & drop desde DAW/Windows

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // ---- FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    enum class Drag { none, start, end, pan, scrollbar };

    void paintEmptyGrid (juce::Graphics& g);
    static bool isSupportedAudioFile (const juce::String& path);

    float viewSpan() const noexcept { return juce::jmax (0.001f, viewEndNorm - viewStartNorm); }
    float normToX (float norm) const noexcept;
    float xToNorm (float x) const noexcept;
    void setZoomAround (float newZoom, float anchorNorm);

    juce::Rectangle<float> getPlusButtonRect() const noexcept;
    juce::Rectangle<float> getMinusButtonRect() const noexcept;
    juce::Rectangle<float> getScrollbarTrackRect() const noexcept;
    juce::Rectangle<float> getScrollbarThumbRect() const noexcept;

    Drag pickMarker (float x) const;

    int syncIndex = 1;
    float swell = 60.0f;
    float decay = 2.0f;
    int modeIndex = 0;
    int stutterRateIndex = 1;
    int stutterRepeatsIndex = 1;
    int tremoloIndex = 0;
    bool effectOn = true;
    double bpm = 120.0;

    std::vector<float> peakMin, peakMax;
    float trimStart = 0.0f, trimEnd = 1.0f;
    double sampleSeconds = 0.0;
    bool recording = false;
    double recordSeconds = 0.0;
    float playhead = -1.0f;

    // ---- Ventana visible (Auto-Zoom, zoom por cursor y pan/scrollbar)
    float viewStartNorm = 0.0f;
    float viewEndNorm   = 1.0f;
    float panStartX = 0.0f;
    float panStartView = 0.0f;
    float scrollbarGrabOffset = 0.0f;
    int hoveredZoomBtn = 0;   // 0 = ninguno, 1 = '+', -1 = '-'

    Drag activeDrag = Drag::none;
    bool fileDragOver = false;
};

//==============================================================================
// Control numérico arrastrable / editable para BPM (40.0 - 240.0 BPM)
class BpmControl : public juce::Component
{
public:
    BpmControl();

    void setDisplayBpm (double bpm, bool isSyncedToHost);
    std::function<void (double)> onManualBpmCommitted;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    void beginTextEdit();
    void commitTextEdit();

    double currentBpm = 120.0;
    bool synced = true;
    double dragStartBpm = 120.0;
    bool didDrag = false;
    std::unique_ptr<juce::TextEditor> editor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BpmControl)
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
// Botón con ícono vectorial de paleta de pintura (selector de tema y skin)
class PaletteButton : public juce::Button
{
public:
    PaletteButton() : juce::Button ("Theme")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Theme & Skin");
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PaletteButton)
};

//==============================================================================
// "DRAG WAV": formato compacto tipo barra de estudio; al arrastrar exporta .wav 24-bit al DAW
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

    // ---- temas de color y fondo personalizado (persisten en apvts.state; solo hilo de mensajes)
    BackVerbUI::Theme computeTheme() const;
    void applyTheme (const BackVerbUI::Theme& newTheme);
    void showThemeMenu();
    void showAccentPicker();
    void selectThemePreset (int index);
    void setCustomAccent (juce::Colour newAccent);

    void launchBackgroundImageChooser();
    void loadBackgroundImage (const juce::File& file, bool saveToState);
    void clearBackgroundImage();
    void applyAutoColorFromImage();
    void setPanelBlur (float newBlurPercent, bool saveToState);
    void rebuildBlurredBackground();
    static juce::Image createBlurredImage (const juce::Image& source, float blurPercent);
    static juce::Colour extractVibrantColour (const juce::Image& image);

    // ---- sample v2.0 / v4.0
    void refreshSampleDisplay();
    void toggleRecording();
    void togglePreview();
    void launchFileChooser();
    void loadSampleFile (const juce::File& file);

    void updateModeControlVisuals();
    void updateTempoDisplay();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;

    BackVerbAudioProcessor& processorRef;
    juce::AudioProcessorValueTreeState& apvts;

    BackVerbUI::CustomLookAndFeel laf;

    // imagen de fondo personalizada (Custom Skin) + caché desenfocada exclusiva para paneles
    juce::Image backgroundImage;
    juce::Image blurredBackgroundImage;
    float panelBlur = 0.0f;

    // paneles (se recalculan en resized)
    juce::Rectangle<float> headerPanel, displayPanel, syncPanel, knobPanel;
    float uiScale = 1.0f;

    // cabecera
    juce::TextButton modeReverseBtn { "REVERSE" };
    juce::TextButton modeStutterBtn { "STUTTER" };
    std::array<juce::TextButton, 3> stutterButtons;
    std::array<juce::TextButton, 4> repeatButtons;
    juce::ComboBox presetBox;
    PaletteButton paletteButton;
    juce::TextButton effectOnButton { "ON" };
    juce::ToggleButton bypassButton { "BYPASS" };

    // visualizador, barra de herramientas compacta, sync, tremolo, vocal fx y tempo
    ReverseEnvelopeDisplay display;
    juce::TextButton fullButton { "FULL" };
    juce::TextButton recButton  { "REC" };
    juce::TextButton loadButton { "LOAD" };
    juce::TextButton playButton { "PLAY" };
    DragWavButton dragButton;
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool wasRecording = false;

    std::array<juce::TextButton, 4> syncButtons;
    std::array<juce::TextButton, 4> tremoloButtons;
    juce::TextButton fxPhoneButton  { "PHONE" };
    juce::TextButton fxChorusButton { "CHORUS" };
    juce::TextButton fxReverbButton { "REVERB" };
    juce::TextButton tempoSyncButton { "SYNC" };
    BpmControl bpmControl;
    bool isTempoSynced = true;
    double currentManualBpm = 120.0;

    // 5 perillas proporcionales: DECAY, SWELL, FILTER, PAN, MIX
    KnobComponent decayKnob;
    KnobComponent swellKnob;
    KnobComponent filterKnob;
    KnobComponent panKnob;
    KnobComponent mixKnob;

    // attachments (declarados al final: se destruyen primero)
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fxPhoneAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fxChorusAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fxReverbAttachment;
    std::unique_ptr<juce::ParameterAttachment> syncAttachment;
    std::unique_ptr<juce::ParameterAttachment> swellAttachment;
    std::unique_ptr<juce::ParameterAttachment> decayAttachment;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;
    std::unique_ptr<juce::ParameterAttachment> stutterAttachment;
    std::unique_ptr<juce::ParameterAttachment> stutterRepeatsAttachment;
    std::unique_ptr<juce::ParameterAttachment> tremoloAttachment;
    std::unique_ptr<juce::ParameterAttachment> effectOnAttachment;
    std::unique_ptr<juce::ParameterAttachment> tempoSyncAttachment;
    std::unique_ptr<juce::ParameterAttachment> manualBpmAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackVerbAudioProcessorEditor)
};
