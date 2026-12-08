#include "PluginEditor.h"

using namespace BackVerbUI;

//==============================================================================
// ReverseEnvelopeDisplay (v4.0: Stutter Repeats, Click-to-Preview, Auto-Zoom, Pan, CLEAN)
//==============================================================================
void ReverseEnvelopeDisplay::setSyncIndex (int newIndex)
{
    newIndex = juce::jlimit (0, 3, newIndex);
    if (syncIndex != newIndex)
    {
        syncIndex = newIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setSwell (float newSwellPercent)
{
    newSwellPercent = juce::jlimit (0.0f, 100.0f, newSwellPercent);
    if (! juce::approximatelyEqual (swell, newSwellPercent))
    {
        swell = newSwellPercent;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setDecay (float newDecaySeconds)
{
    newDecaySeconds = juce::jlimit (0.2f, 8.0f, newDecaySeconds);
    if (! juce::approximatelyEqual (decay, newDecaySeconds))
    {
        decay = newDecaySeconds;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setMode (int newModeIndex)
{
    newModeIndex = juce::jlimit (0, 1, newModeIndex);
    if (modeIndex != newModeIndex)
    {
        modeIndex = newModeIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setStutterRate (int newRateIndex)
{
    newRateIndex = juce::jlimit (0, 2, newRateIndex);
    if (stutterRateIndex != newRateIndex)
    {
        stutterRateIndex = newRateIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setStutterRepeats (int newRepIndex)
{
    newRepIndex = juce::jlimit (0, 3, newRepIndex);
    if (stutterRepeatsIndex != newRepIndex)
    {
        stutterRepeatsIndex = newRepIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setTremolo (int newTremoloIndex)
{
    newTremoloIndex = juce::jlimit (0, 3, newTremoloIndex);
    if (tremoloIndex != newTremoloIndex)
    {
        tremoloIndex = newTremoloIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setEffectOn (bool isOn)
{
    if (effectOn != isOn)
    {
        effectOn = isOn;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setBpm (double newBpm)
{
    const double clamped = juce::jlimit (40.0, 240.0, newBpm);
    if (! juce::approximatelyEqual (bpm, clamped))
    {
        bpm = clamped;
        if (modeIndex == 1 && effectOn && hasPeaks())
            repaint();
    }
}

bool ReverseEnvelopeDisplay::isSupportedAudioFile (const juce::String& path)
{
    const auto ext = juce::File (path).getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".mp3" || ext == ".flac";
}

bool ReverseEnvelopeDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isSupportedAudioFile (f))
            return true;

    return false;
}

void ReverseEnvelopeDisplay::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragOver = true;
    repaint();
}

void ReverseEnvelopeDisplay::fileDragExit (const juce::StringArray&)
{
    fileDragOver = false;
    repaint();
}

void ReverseEnvelopeDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragOver = false;
    repaint();

    for (const auto& path : files)
    {
        if (isSupportedAudioFile (path))
        {
            if (onFileDropped)
                onFileDropped (juce::File (path));
            break;
        }
    }
}

// Estado en reposo: fondo negro (#0A0A0A) con rejilla cuadriculada limpia y vacía (sin onda sintética)
void ReverseEnvelopeDisplay::paintEmptyGrid (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    if (b.getWidth() < 8.0f || b.getHeight() < 8.0f)
        return;

    const float sc = b.getHeight() / 128.0f;
    const float corner = 8.0f * sc;
    const auto& th = themeOf (*this);
    const bool hasBg = hasBgImageOf (*this);

    juce::Path clip;
    clip.addRoundedRectangle (b, corner);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (clip, juce::AffineTransform());

    // Fondo negro sólido profundo (#0A0A0A, alpha 0.96f) sin dejar pasar el fondo detrás de la onda
    g.fillAll (juce::Colour (0xff0A0A0A).withAlpha (hasBg ? 0.96f : 1.0f));

    // Rejilla cuadriculada limpia y vacía
    const float step = juce::jmax (12.0f, 16.0f * sc);
    g.setColour (juce::Colours::white.withAlpha (0.055f));

    for (float x = b.getX() + step; x < b.getRight(); x += step)
        g.drawVerticalLine (juce::roundToInt (x), b.getY(), b.getBottom());

    for (float y = b.getY() + step; y < b.getBottom(); y += step)
        g.drawHorizontalLine (juce::roundToInt (y), b.getX(), b.getRight());

    // Eje central tenue
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine (juce::roundToInt (b.getCentreY()), b.getX(), b.getRight());

    if (fileDragOver)
    {
        g.setColour (th.accent.withAlpha (0.16f));
        g.fillAll();
        g.setColour (th.accent);
        g.setFont (Fonts::mono (13.0f * sc, true));
        g.drawText ("DROP AUDIO FILE (.WAV, .AIF, .MP3, .FLAC)", b.toNearestInt(), juce::Justification::centred, false);
    }

    // Borde nítido
    g.setColour (fileDragOver ? th.accent : juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (0.5f), corner, fileDragOver ? 2.0f : 1.5f);
}

//==============================================================================
// ReverseEnvelopeDisplay - modo muestra, auto-zoom, zoom por cursor, pan y marcadores
//==============================================================================
void ReverseEnvelopeDisplay::setPeaks (std::vector<float> mins, std::vector<float> maxs)
{
    peakMin = std::move (mins);
    peakMax = std::move (maxs);

    if (peakMin.size() != peakMax.size())
    {
        peakMin.clear();
        peakMax.clear();
    }

    viewStartNorm = 0.0f;
    viewEndNorm   = 1.0f;
    hoveredZoomBtn = 0;
    repaint();

    if (onViewChanged)
        onViewChanged();
}

void ReverseEnvelopeDisplay::clearPeaks()
{
    peakMin.clear();
    peakMax.clear();
    activeDrag = Drag::none;
    playhead = -1.0f;
    viewStartNorm = 0.0f;
    viewEndNorm   = 1.0f;
    hoveredZoomBtn = 0;
    repaint();

    if (onViewChanged)
        onViewChanged();
}

void ReverseEnvelopeDisplay::resetZoom()
{
    viewStartNorm = 0.0f;
    viewEndNorm   = 1.0f;
    repaint();

    if (onViewChanged)
        onViewChanged();
}

void ReverseEnvelopeDisplay::autoFitSelection()
{
    const float selSpan = juce::jmax (0.005f, trimEnd - trimStart);
    const float margin  = selSpan * 0.08f;   // 8% de margen visual a izquierda y derecha

    float newStart = juce::jlimit (0.0f, 1.0f - 0.01f, trimStart - margin);
    float newEnd   = juce::jlimit (newStart + 0.01f, 1.0f, trimEnd + margin);

    // Límite máximo de zoom (32x) para evitar recortes microscópicos ilegibles
    constexpr float minSpan = 1.0f / 32.0f;
    if (newEnd - newStart < minSpan)
    {
        const float mid = 0.5f * (newStart + newEnd);
        newStart = juce::jlimit (0.0f, 1.0f - minSpan, mid - minSpan * 0.5f);
        newEnd   = newStart + minSpan;
    }

    viewStartNorm = newStart;
    viewEndNorm   = newEnd;
    repaint();

    if (onViewChanged)
        onViewChanged();
}

void ReverseEnvelopeDisplay::setTrim (float start, float end)
{
    start = juce::jlimit (0.0f, 1.0f, start);
    end   = juce::jlimit (0.0f, 1.0f, end);

    if (juce::approximatelyEqual (start, trimStart) && juce::approximatelyEqual (end, trimEnd))
        return;

    trimStart = start;
    trimEnd = end;
    repaint();
}

void ReverseEnvelopeDisplay::setSampleSeconds (double seconds)
{
    if (! juce::approximatelyEqual (seconds, sampleSeconds))
    {
        sampleSeconds = seconds;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setRecording (bool isRecording, double seconds)
{
    const bool changed = (isRecording != recording);
    recording = isRecording;
    recordSeconds = seconds;

    if (isRecording || changed)
        repaint();
}

void ReverseEnvelopeDisplay::setPlayhead (float progress)
{
    if (juce::approximatelyEqual (progress, playhead))
        return;

    playhead = progress;
    repaint();
}

float ReverseEnvelopeDisplay::normToX (float norm) const noexcept
{
    const float w = (float) juce::jmax (1, getWidth());
    return ((norm - viewStartNorm) / viewSpan()) * w;
}

float ReverseEnvelopeDisplay::xToNorm (float x) const noexcept
{
    const float w = (float) juce::jmax (1, getWidth());
    return juce::jlimit (0.0f, 1.0f, viewStartNorm + (x / w) * viewSpan());
}

void ReverseEnvelopeDisplay::setZoomAround (float newZoom, float anchorNorm)
{
    newZoom = juce::jlimit (1.0f, 32.0f, newZoom);
    const float oldSpan = viewSpan();
    const float anchorFrac = juce::jlimit (0.0f, 1.0f, (anchorNorm - viewStartNorm) / oldSpan);

    const float newSpan = 1.0f / newZoom;
    viewStartNorm = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - newSpan), anchorNorm - anchorFrac * newSpan);
    viewEndNorm   = juce::jmin (1.0f, viewStartNorm + newSpan);
    repaint();

    if (onViewChanged)
        onViewChanged();
}

juce::Rectangle<float> ReverseEnvelopeDisplay::getPlusButtonRect() const noexcept
{
    const float sc = (float) getHeight() / 128.0f;
    const float btnSize = 18.0f * sc;
    const float bottomOffset = (isZoomed() ? 10.0f : 5.0f) * sc;
    return { (float) getWidth() - 6.0f * sc - btnSize,
             (float) getHeight() - bottomOffset - btnSize,
             btnSize,
             btnSize };
}

juce::Rectangle<float> ReverseEnvelopeDisplay::getMinusButtonRect() const noexcept
{
    const float sc = (float) getHeight() / 128.0f;
    const float btnSize = 18.0f * sc;
    const auto plusR = getPlusButtonRect();
    return { plusR.getX() - 4.0f * sc - btnSize,
             plusR.getY(),
             btnSize,
             btnSize };
}

juce::Rectangle<float> ReverseEnvelopeDisplay::getScrollbarTrackRect() const noexcept
{
    const float sc = (float) getHeight() / 128.0f;
    const float h = 5.5f * sc;
    const float pad = 4.0f * sc;
    return { pad, (float) getHeight() - h - 1.5f * sc, juce::jmax (10.0f, (float) getWidth() - pad * 2.0f), h };
}

juce::Rectangle<float> ReverseEnvelopeDisplay::getScrollbarThumbRect() const noexcept
{
    const auto track = getScrollbarTrackRect();
    const float span = viewSpan();
    const float thumbW = juce::jmax (16.0f, track.getWidth() * span);
    const float maxTravel = juce::jmax (0.0f, track.getWidth() - thumbW);
    const float maxStart  = juce::jmax (0.0001f, 1.0f - span);
    const float tx = track.getX() + (isZoomed() ? (viewStartNorm / maxStart) * maxTravel : 0.0f);
    return { tx, track.getY(), thumbW, track.getHeight() };
}

ReverseEnvelopeDisplay::Drag ReverseEnvelopeDisplay::pickMarker (float x) const
{
    const float xs = normToX (trimStart);
    const float xe = normToX (trimEnd);
    const float sc = (float) getHeight() / 128.0f;
    const float hit = juce::jmax (10.0f, 10.0f * sc);   // zona de agarre mínima de 10 px

    const float ds = std::abs (x - xs);
    const float de = std::abs (x - xe);

    if (juce::jmin (ds, de) > hit)
        return Drag::none;

    if (std::abs (ds - de) < 1.0f)                      // marcadores solapados: decide por el lado
        return x < xs ? Drag::start : Drag::end;

    return ds < de ? Drag::start : Drag::end;
}

void ReverseEnvelopeDisplay::mouseMove (const juce::MouseEvent& e)
{
    if (! hasPeaks() || recording)
    {
        if (hoveredZoomBtn != 0)
        {
            hoveredZoomBtn = 0;
            repaint();
        }
        setMouseCursor (juce::MouseCursor::NormalCursor);
        return;
    }

    int newHover = 0;
    if (getPlusButtonRect().contains (e.position))
        newHover = 1;
    else if (getMinusButtonRect().contains (e.position))
        newHover = -1;

    if (newHover != hoveredZoomBtn)
    {
        hoveredZoomBtn = newHover;
        repaint();
    }

    if (newHover != 0 || (isZoomed() && getScrollbarTrackRect().contains (e.position)))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        return;
    }

    const bool overMarker = pickMarker (e.position.x) != Drag::none;
    setMouseCursor (overMarker ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void ReverseEnvelopeDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (! hasPeaks() || recording)
    {
        activeDrag = Drag::none;
        return;
    }

    // 1) Botones '+' y '-' de zoom en esquina inferior derecha
    if (getPlusButtonRect().contains (e.position))
    {
        setZoomAround ((1.0f / viewSpan()) * 1.5f, viewStartNorm + viewSpan() * 0.5f);
        activeDrag = Drag::none;
        return;
    }

    if (getMinusButtonRect().contains (e.position))
    {
        setZoomAround ((1.0f / viewSpan()) / 1.5f, viewStartNorm + viewSpan() * 0.5f);
        activeDrag = Drag::none;
        return;
    }

    // 2) Disparo rápido (Click-to-Preview v4.0): clic central o Alt+Clic en cualquier punto de la onda
    if (e.mods.isMiddleButtonDown() || (e.mods.isAltDown() && e.mods.isLeftButtonDown()))
    {
        activeDrag = Drag::none;
        if (onClickToPreview)
            onClickToPreview (xToNorm (e.position.x));
        return;
    }

    // 3) Barra de desplazamiento horizontal inferior cuando hay zoom activo
    if (isZoomed() && getScrollbarTrackRect().contains (e.position))
    {
        activeDrag = Drag::scrollbar;
        const auto track = getScrollbarTrackRect();
        const auto thumb = getScrollbarThumbRect();

        if (thumb.contains (e.position))
        {
            scrollbarGrabOffset = e.position.x - thumb.getX();
        }
        else
        {
            scrollbarGrabOffset = thumb.getWidth() * 0.5f;
            const float span = viewSpan();
            const float maxTravel = juce::jmax (1.0f, track.getWidth() - thumb.getWidth());
            const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - scrollbarGrabOffset - track.getX()) / maxTravel);
            viewStartNorm = frac * juce::jmax (0.0f, 1.0f - span);
            viewEndNorm   = juce::jmin (1.0f, viewStartNorm + span);
            repaint();
        }
        return;
    }

    // 4) Pan con botón derecho cuando hay zoom activo
    if (isZoomed() && e.mods.isRightButtonDown())
    {
        activeDrag = Drag::pan;
        panStartX = e.position.x;
        panStartView = viewStartNorm;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    // 5) Marcadores de recorte Start / End (la vista permanece estable durante el arrastre)
    activeDrag = pickMarker (e.position.x);
    if (activeDrag == Drag::start || activeDrag == Drag::end)
        repaint();
}

void ReverseEnvelopeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (activeDrag == Drag::none)
        return;

    if (activeDrag == Drag::pan)
    {
        const float w = (float) juce::jmax (1, getWidth());
        const float span = viewSpan();
        const float dxNorm = ((e.position.x - panStartX) / w) * span;
        viewStartNorm = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - span), panStartView - dxNorm);
        viewEndNorm   = juce::jmin (1.0f, viewStartNorm + span);
        repaint();
        return;
    }

    if (activeDrag == Drag::scrollbar)
    {
        const auto track = getScrollbarTrackRect();
        const auto thumb = getScrollbarThumbRect();
        const float span = viewSpan();
        const float maxTravel = juce::jmax (1.0f, track.getWidth() - thumb.getWidth());
        const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - scrollbarGrabOffset - track.getX()) / maxTravel);
        viewStartNorm = frac * juce::jmax (0.0f, 1.0f - span);
        viewEndNorm   = juce::jmin (1.0f, viewStartNorm + span);
        repaint();
        return;
    }

    constexpr float minGap = 0.005f;
    const float v = xToNorm (e.position.x);

    if (activeDrag == Drag::start)
        trimStart = juce::jlimit (0.0f, trimEnd - minGap, v);
    else if (activeDrag == Drag::end)
        trimEnd = juce::jlimit (trimStart + minGap, 1.0f, v);

    repaint();

    if (onTrimChanged)
        onTrimChanged (trimStart, trimEnd);
}

void ReverseEnvelopeDisplay::mouseUp (const juce::MouseEvent&)
{
    const bool wasTrimDrag = (activeDrag == Drag::start || activeDrag == Drag::end);
    const bool wasPanDrag  = (activeDrag == Drag::pan);
    activeDrag = Drag::none;

    if (wasPanDrag)
        setMouseCursor (juce::MouseCursor::NormalCursor);

    if (wasTrimDrag)
    {
        if (onTrimChanged)
            onTrimChanged (trimStart, trimEnd);

        // Auto-Zoom automático tras soltar Start o End: encuadra la selección + 8% margen
        autoFitSelection();

        if (onTrimReleased)
            onTrimReleased();
    }

    repaint();
}

void ReverseEnvelopeDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! hasPeaks() || recording)
        return;

    if (! getPlusButtonRect().contains (e.position) && ! getMinusButtonRect().contains (e.position))
        resetZoom();
}

void ReverseEnvelopeDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! hasPeaks() || recording)
        return;

    if (std::abs (wheel.deltaY) > 0.0001f)
    {
        const float anchor = xToNorm (e.position.x);
        const float factor = std::pow (2.0f, wheel.deltaY * 2.5f);
        setZoomAround ((1.0f / viewSpan()) * factor, anchor);
    }

    if (std::abs (wheel.deltaX) > 0.0001f && isZoomed())
    {
        const float span = viewSpan();
        viewStartNorm = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - span), viewStartNorm - wheel.deltaX * span * 0.6f);
        viewEndNorm   = juce::jmin (1.0f, viewStartNorm + span);
        repaint();
    }
}

void ReverseEnvelopeDisplay::paint (juce::Graphics& g)
{
    if (! hasPeaks() && ! recording)
    {
        paintEmptyGrid (g);
        return;
    }

    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    const auto& th = themeOf (*this);
    const bool hasBg = hasBgImageOf (*this);
    const auto b = getLocalBounds().toFloat();
    if (b.getWidth() < 8.0f || b.getHeight() < 8.0f)
        return;

    const float sc = b.getHeight() / 128.0f;
    const float corner = 8.0f * sc;

    juce::Path clip;
    clip.addRoundedRectangle (b, corner);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (clip, juce::AffineTransform());

    // Interior negro sólido profundo (#0A0A0A, alpha 0.96f) manteniendo el blur solo en el marco exterior
    g.fillAll (juce::Colour (0xff0A0A0A).withAlpha (hasBg ? 0.96f : 1.0f));

    // Rejilla cuadriculada sutil de fondo
    const float gridStep = juce::jmax (12.0f, 16.0f * sc);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    for (float gx = b.getX() + gridStep; gx < b.getRight(); gx += gridStep)
        g.drawVerticalLine (juce::roundToInt (gx), b.getY(), b.getBottom());
    for (float gy = b.getY() + gridStep; gy < b.getBottom(); gy += gridStep)
        g.drawHorizontalLine (juce::roundToInt (gy), b.getX(), b.getRight());

    // área de onda (franja superior libre para barra compacta, inferior para scrollbar)
    const float topPad = 30.0f * sc;
    const float bottomPad = (isZoomed() ? 14.0f : 12.0f) * sc;
    const float areaH = b.getHeight() - topPad - bottomPad;
    const float midY = b.getY() + topPad + areaH * 0.5f;
    const float halfH = areaH * 0.5f;

    g.setColour (th.accent.withAlpha (0.10f));
    g.drawHorizontalLine (juce::roundToInt (midY), b.getX(), b.getRight());

    if (recording)
    {
        // ---- grabando: indicador REC + tiempo + barra de progreso (máx. 30 s)
        const float pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);
        const float dot = 6.0f * sc;

        g.setColour (th.recordColour.withAlpha (0.55f + 0.45f * pulse));
        g.fillEllipse (b.getCentreX() - 92.0f * sc, midY - dot, dot * 2.0f, dot * 2.0f);

        g.setColour (th.text);
        g.setFont (Fonts::mono (16.0f * sc, true));
        g.drawText ("REC  " + juce::String (recordSeconds, 1) + " s / 30 s",
                    juce::Rectangle<float> (b.getCentreX() - 78.0f * sc, midY - 12.0f * sc, 190.0f * sc, 24.0f * sc),
                    juce::Justification::centredLeft, false);

        const float frac = juce::jlimit (0.0f, 1.0f, (float) (recordSeconds / 30.0));
        g.setColour (th.recordColour);
        g.fillRect (b.getX(), b.getBottom() - 3.0f * sc, b.getWidth() * frac, 3.0f * sc);
    }
    else
    {
        const int numBins = (int) peakMax.size();
        const float w = juce::jmax (1.0f, b.getWidth());
        const float span = viewSpan();
        const float barW = juce::jmax (1.2f, 1.5f * sc);
        const float gapW = juce::jmax (0.8f, 1.0f * sc);
        const float barStride = barW + gapW;
        const float barRadius = barW * 0.45f;

        auto sampleMinMax = [&] (float normCenter, float normHalfStep, float& outMin, float& outMax)
        {
            const float loF = juce::jlimit (0.0f, 1.0f, normCenter - normHalfStep) * (float) (numBins - 1);
            const float hiF = juce::jlimit (0.0f, 1.0f, normCenter + normHalfStep) * (float) (numBins - 1);

            if (hiF - loF <= 1.2f)
            {
                const float fIdx = juce::jlimit (0.0f, (float) (numBins - 1), normCenter * (float) (numBins - 1));
                const int i0 = juce::jlimit (0, numBins - 1, (int) fIdx);
                const int i1 = juce::jlimit (0, numBins - 1, i0 + 1);
                const float frac = fIdx - (float) i0;
                outMin = peakMin[(size_t) i0] * (1.0f - frac) + peakMin[(size_t) i1] * frac;
                outMax = peakMax[(size_t) i0] * (1.0f - frac) + peakMax[(size_t) i1] * frac;
                return;
            }

            const int b0 = juce::jlimit (0, numBins - 1, (int) std::floor (loF));
            const int b1 = juce::jlimit (b0, numBins - 1, (int) std::ceil (hiF));
            float mn = 1.0f, mx = -1.0f;
            for (int bi = b0; bi <= b1; ++bi)
            {
                mn = juce::jmin (mn, peakMin[(size_t) bi]);
                mx = juce::jmax (mx, peakMax[(size_t) bi]);
            }
            outMin = mn;
            outMax = mx;
        };

        // ---- 1) Onda original: barras verticales finas simétricas (fondo sutil cuando effectOn=true, protagonistas si effectOn=false)
        {
            const float normHalf = (barStride * 0.5f / w) * span;
            const juce::Colour origCol = th.text.withAlpha (effectOn ? 0.22f : 0.88f);
            const float minBarH = 1.5f * sc;

            if (! effectOn)
            {
                g.setColour (th.text.withAlpha (0.08f));
                for (float x = 0.0f; x + barW <= w + 0.5f; x += barStride)
                {
                    const float norm = viewStartNorm + ((x + barW * 0.5f) / w) * span;
                    float mn = 0.0f, mx = 0.0f;
                    sampleMinMax (norm, normHalf, mn, mx);
                    const float amp = juce::jmax (std::abs (mn), std::abs (mx));
                    const float barH = juce::jmax (minBarH, amp * halfH * 2.0f);
                    g.fillRoundedRectangle (b.getX() + x - 1.5f * sc, midY - barH * 0.5f - 2.5f * sc,
                                            barW + 3.0f * sc, barH + 5.0f * sc, (barW + 3.0f * sc) * 0.5f);
                }
            }

            g.setColour (origCol);
            for (float x = 0.0f; x + barW <= w + 0.5f; x += barStride)
            {
                const float norm = viewStartNorm + ((x + barW * 0.5f) / w) * span;
                float mn = 0.0f, mx = 0.0f;
                sampleMinMax (norm, normHalf, mn, mx);

                const float amp = juce::jmax (std::abs (mn), std::abs (mx));
                const float barH = juce::jmax (minBarH, amp * halfH * 2.0f);
                g.fillRoundedRectangle (b.getX() + x, midY - barH * 0.5f, barW, barH, barRadius);
            }
        }

        // ---- 2) Onda resultante procesada: REVERSE continuo o pulsos rítmicos STUTTER en tiempo real
        float stutterSplitX = -1.0f;
        int stutterNumPulses = 0;
        float stutterEndX = 0.0f;

        if (effectOn)
        {
            const int binStart = juce::jlimit (0, numBins - 1, juce::roundToInt (trimStart * (float) (numBins - 1)));
            const int binEnd   = juce::jlimit (binStart + 1, numBins, juce::roundToInt (trimEnd * (float) numBins));
            const int binSpan  = juce::jmax (1, binEnd - binStart);
            const float trimSpan = juce::jmax (0.0001f, trimEnd - trimStart);

            const float k = (modeIndex == 1 ? 1.5f : 1.0f) + 0.06f * swell;
            const float denom = std::exp (k) - 1.0f;
            const float decayBlend = juce::jlimit (0.0f, 0.75f, (decay - 0.2f) / 7.8f * 0.65f);

            static constexpr double stutterQuarters[3] = { 0.5, 0.25, 0.125 }; // 1/8, 1/16, 1/32
            static constexpr int stutterReps[4]        = { 2, 4, 8, 0 };        // 2, 4, 8, LOOP
            static constexpr int tremCycles[4]         = { 0, 4, 8, 16 };
            const int repCount  = stutterReps[stutterRepeatsIndex];
            const int tremCount = tremCycles[tremoloIndex];

            const double qtrSec    = 60.0 / juce::jlimit (40.0, 240.0, bpm);
            const double sliceSec  = stutterQuarters[stutterRateIndex] * qtrSec;
            const double eighthSec = 0.5 * qtrSec;
            const double effSelSec = sampleSeconds > 0.05 ? sampleSeconds * (double) trimSpan : 2.0;

            const float xStart = juce::jmax (0.0f, normToX (trimStart));
            const float xEnd   = juce::jmin (w,    normToX (trimEnd));
            const float selWidthPx = xEnd - xStart;

            if (selWidthPx > barW)
            {
                struct WaveBar { float x; float halfBarH; };
                std::vector<std::vector<WaveBar>> segments;
                std::vector<WaveBar> currentSeg;
                int prevSegKey = -1;

                const float srcStepBins = (barStride / w) * (span / trimSpan) * (float) binSpan;

                // Parámetros visuales de los pulsos Stutter sincronizados a tasa (1/8, 1/16, 1/32) y repeticiones (2, 4, 8, LOOP)
                int numPulses = 0;
                float stutterVisualFrac = 1.0f;
                int sliceBins = juce::jmax (2, binSpan / 8);

                if (modeIndex == 1)
                {
                    sliceBins = juce::jmax (2, juce::roundToInt ((float) binSpan
                        * juce::jlimit (0.04f, 0.50f, (float) (sliceSec / juce::jmax (0.10, effSelSec)))));

                    if (repCount == 0)
                    {
                        const int baseEighths = juce::jlimit (3, 10, juce::roundToInt (effSelSec / eighthSec));
                        numPulses = baseEighths * (1 << stutterRateIndex);
                        stutterVisualFrac = 1.0f;
                    }
                    else
                    {
                        numPulses = repCount;
                        const float baseEighthFrac = juce::jlimit (0.06f, 0.22f, (float) (eighthSec / juce::jmax (0.25, effSelSec)));
                        const float unitSliceFrac  = baseEighthFrac / (float) (1 << stutterRateIndex);
                        stutterVisualFrac = ((float) numPulses * unitSliceFrac) / ((float) numPulses * unitSliceFrac + 1.0f);

                        const float minStutterPx = juce::jmin (selWidthPx * 0.78f, (float) numPulses * 12.0f * sc);
                        stutterVisualFrac = juce::jlimit (0.05f, 0.85f,
                                                          juce::jmax (stutterVisualFrac, minStutterPx / juce::jmax (1.0f, selWidthPx)));
                        stutterSplitX = b.getX() + xStart + selWidthPx * stutterVisualFrac;
                    }

                    stutterNumPulses = numPulses;
                    stutterEndX = b.getX() + xStart + selWidthPx * stutterVisualFrac;
                }

                const float pulsePx = (modeIndex == 1 && numPulses > 0)
                    ? (selWidthPx * stutterVisualFrac) / (float) numPulses
                    : selWidthPx;
                const float gapPx = juce::jlimit (barStride * 0.9f, pulsePx * 0.36f,
                                                  juce::jmax (barStride * 1.15f, pulsePx * 0.20f));
                const float activeEnd = (pulsePx >= barStride * 2.0f)
                    ? juce::jlimit (0.60f, 0.84f, 1.0f - (gapPx / juce::jmax (1.0f, pulsePx)))
                    : 1.0f;

                const float firstX = std::ceil (xStart / barStride) * barStride;
                for (float x = firstX; x + barW <= xEnd + 0.5f; x += barStride)
                {
                    const float norm = viewStartNorm + ((x + barW * 0.5f) / w) * span;
                    const float t = juce::jlimit (0.0f, 1.0f, (norm - trimStart) / trimSpan);

                    float fSrcBin = (float) binStart;
                    float envGain = 1.0f;
                    int segKey = 0;

                    if (modeIndex == 0)
                    {
                        fSrcBin = (float) binStart + (1.0f - t) * (float) (binSpan - 1);
                        envGain = (std::exp (k * t) - 1.0f) / denom;
                    }
                    else
                    {
                        if (repCount == 0 || t < stutterVisualFrac)
                        {
                            const float stutT = juce::jlimit (0.0f, 1.0f, t / juce::jmax (0.0001f, stutterVisualFrac));
                            const float cyclePos = stutT * (float) juce::jmax (1, numPulses);
                            const int pulseIdx = juce::jlimit (0, juce::jmax (0, numPulses - 1), (int) std::floor (cyclePos));
                            const float slicePhase = cyclePos - (float) pulseIdx;

                            // Pequeña separación limpia entre cada golpe del Stutter para distinguir el ritmo
                            if (slicePhase > activeEnd)
                            {
                                if (! currentSeg.empty())
                                {
                                    segments.push_back (std::move (currentSeg));
                                    currentSeg.clear();
                                }
                                prevSegKey = -1;
                                continue;
                            }

                            const float activePhase = slicePhase / juce::jmax (0.01f, activeEnd);
                            fSrcBin = (float) binStart + activePhase * (float) (sliceBins - 1);

                            // Curva exponencial creciente de SWELL desde 0% hasta 100% + micro-fade del golpe
                            envGain = (std::exp (k * stutT) - 1.0f) / denom;
                            if (activePhase > 0.88f)
                                envGain *= juce::jlimit (0.25f, 1.0f, (1.0f - activePhase) / 0.12f * 0.75f + 0.25f);

                            segKey = pulseIdx;
                        }
                        else
                        {
                            // Frase completa al 100% tras completar las 2, 4 u 8 repeticiones Stutter
                            const float phraseT = (t - stutterVisualFrac) / juce::jmax (0.0001f, 1.0f - stutterVisualFrac);
                            if (phraseT < 0.008f)
                            {
                                if (! currentSeg.empty())
                                {
                                    segments.push_back (std::move (currentSeg));
                                    currentSeg.clear();
                                }
                                prevSegKey = -1;
                                continue;
                            }

                            fSrcBin = (float) binStart + phraseT * (float) (binSpan - 1);
                            envGain = 1.0f;
                            segKey = numPulses + 100;
                        }
                    }

                    if (segKey != prevSegKey && ! currentSeg.empty())
                    {
                        segments.push_back (std::move (currentSeg));
                        currentSeg.clear();
                    }
                    prevSegKey = segKey;

                    float peakAmp = 0.0f;
                    if (srcStepBins <= 1.2f)
                    {
                        const int i0 = juce::jlimit (binStart, binEnd - 1, (int) fSrcBin);
                        const int i1 = juce::jlimit (binStart, binEnd - 1, i0 + 1);
                        const float frac = fSrcBin - (float) i0;
                        const float a0 = juce::jmax (std::abs (peakMax[(size_t) i0]), std::abs (peakMin[(size_t) i0]));
                        const float a1 = juce::jmax (std::abs (peakMax[(size_t) i1]), std::abs (peakMin[(size_t) i1]));
                        peakAmp = a0 * (1.0f - frac) + a1 * frac;
                    }
                    else
                    {
                        const int halfWin = juce::jmax (1, (int) (srcStepBins * 0.45f));
                        const int b0 = juce::jlimit (binStart, binEnd - 1, (int) fSrcBin - halfWin);
                        const int b1 = juce::jlimit (b0, binEnd - 1, (int) fSrcBin + halfWin);
                        for (int bi = b0; bi <= b1; ++bi)
                            peakAmp = juce::jmax (peakAmp, juce::jmax (std::abs (peakMax[(size_t) bi]), std::abs (peakMin[(size_t) bi])));
                    }

                    if (decayBlend > 0.01f)
                    {
                        const int srcIdx = juce::jlimit (binStart, binEnd - 1, juce::roundToInt (fSrcBin));
                        const int neighbor = juce::jlimit (binStart, binEnd - 1, srcIdx + (modeIndex == 0 ? 4 : -2));
                        const float nAmp = juce::jmax (std::abs (peakMax[(size_t) neighbor]), std::abs (peakMin[(size_t) neighbor]));
                        peakAmp = peakAmp * (1.0f - decayBlend) + juce::jmax (peakAmp, nAmp) * decayBlend;
                    }

                    if (tremCount > 0)
                    {
                        const float tremPhase = std::fmod (t * (float) tremCount, 1.0f);
                        envGain *= 0.15f + 0.85f * 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * tremPhase));
                    }

                    const float halfBar = juce::jmax (1.2f * sc, juce::jlimit (0.0f, 1.0f, peakAmp * envGain) * halfH);
                    currentSeg.push_back ({ b.getX() + x, halfBar });
                }

                if (! currentSeg.empty())
                    segments.push_back (std::move (currentSeg));

                // Guías rítmicas sutiles de los cortes Stutter y línea divisoria hacia la frase completa
                if (modeIndex == 1 && stutterNumPulses > 1)
                {
                    const float stutOriginX = b.getX() + xStart;
                    const float stutSpanX   = juce::jmax (1.0f, stutterEndX - stutOriginX);
                    g.setColour (th.accent.withAlpha (0.14f));
                    for (int p = 1; p < stutterNumPulses; ++p)
                    {
                        const float gx = stutOriginX + ((float) p / (float) stutterNumPulses) * stutSpanX;
                        if (gx > b.getX() && gx < b.getRight())
                            g.drawLine (gx, midY - halfH * 0.82f, gx, midY + halfH * 0.82f, 1.0f);
                    }

                    if (stutterSplitX > b.getX() && stutterSplitX < b.getRight())
                    {
                        g.setColour (th.text.withAlpha (0.28f));
                        g.drawLine (stutterSplitX, midY - halfH * 0.92f, stutterSplitX, midY + halfH * 0.92f, 1.2f * sc);
                    }
                }

                auto buildGlowSilhouette = [&] (const std::vector<WaveBar>& seg, float extraPadY)
                {
                    juce::Path p;
                    std::vector<juce::Point<float>> topPts, botPts;
                    topPts.reserve (seg.size());
                    botPts.reserve (seg.size());

                    for (const auto& bar : seg)
                    {
                        const float cx = bar.x + barW * 0.5f;
                        const float h  = bar.halfBarH + extraPadY;
                        topPts.emplace_back (cx, midY - h);
                        botPts.emplace_back (cx, midY + h);
                    }

                    p.startNewSubPath (topPts.front());
                    for (size_t i = 1; i + 1 < topPts.size(); ++i)
                        p.quadraticTo (topPts[i], (topPts[i] + topPts[i + 1]) * 0.5f);
                    p.lineTo (topPts.back());

                    for (size_t i = botPts.size(); i-- > 0;)
                    {
                        if (i == botPts.size() - 1 || i == 0)
                            p.lineTo (botPts[i]);
                        else
                            p.quadraticTo (botPts[i], (botPts[i] + botPts[i - 1]) * 0.5f);
                    }
                    p.closeSubPath();
                    return p;
                };

                // Brillo neón difuminado suave por segmento (sin unir visualmente los cortes separados del Stutter)
                for (const auto& seg : segments)
                {
                    if (seg.size() >= 2)
                    {
                        g.setColour (th.accent.withAlpha (0.06f));
                        g.fillPath (buildGlowSilhouette (seg, 7.5f * sc));

                        g.setColour (th.accent.withAlpha (0.14f));
                        g.fillPath (buildGlowSilhouette (seg, 3.0f * sc));
                    }
                    else if (seg.size() == 1)
                    {
                        const auto& bar = seg.front();
                        g.setColour (th.accent.withAlpha (0.06f));
                        g.fillRoundedRectangle (bar.x - 4.0f * sc, midY - bar.halfBarH - 7.5f * sc,
                                                barW + 8.0f * sc, (bar.halfBarH + 7.5f * sc) * 2.0f, 5.0f * sc);
                        g.setColour (th.accent.withAlpha (0.14f));
                        g.fillRoundedRectangle (bar.x - 2.0f * sc, midY - bar.halfBarH - 3.0f * sc,
                                                barW + 4.0f * sc, (bar.halfBarH + 3.0f * sc) * 2.0f, 3.0f * sc);
                    }
                }

                // Barras verticales finas y densas simétricas sobre el resplandor neón
                g.setColour (th.accent.brighter (0.18f).withAlpha (0.98f));
                for (const auto& seg : segments)
                {
                    for (const auto& bar : seg)
                    {
                        g.fillRoundedRectangle (bar.x, midY - bar.halfBarH,
                                                barW, bar.halfBarH * 2.0f, barRadius);
                    }
                }
            }
        }

        // ---- área fuera de la selección, sombreada
        const float xs = b.getX() + normToX (trimStart);
        const float xe = b.getX() + normToX (trimEnd);

        g.setColour (juce::Colour (0xff0A0A0A).withAlpha (0.76f));
        if (xs > b.getX())
            g.fillRect (b.getX(), b.getY(), juce::jmin (b.getRight(), xs) - b.getX(), b.getHeight());
        if (xe < b.getRight())
            g.fillRect (juce::jmax (b.getX(), xe), b.getY(), b.getRight() - juce::jmax (b.getX(), xe), b.getHeight());

        // ---- marcadores Start / End mejorados (línea brillante + triángulo superior tipo bandera + asa inferior)
        const float handleW = 9.0f * sc;
        const float handleH = 12.0f * sc;
        const float triW = 9.0f * sc;
        const float triH = 9.0f * sc;
        const float triTop = b.getY() + topPad - 4.0f * sc;
        const float handleBottomPad = (isZoomed() ? 9.5f : 3.0f) * sc;

        auto drawMarker = [&] (float xPos, bool isStart, bool isActive)
        {
            if (xPos < b.getX() - 12.0f || xPos > b.getRight() + 12.0f)
                return;

            g.setColour (th.accent.withAlpha (isActive ? 0.45f : 0.22f));
            g.drawLine (xPos, b.getY() + topPad * 0.70f, xPos, b.getBottom(), 4.5f * sc);

            g.setColour (isActive ? juce::Colours::white : th.accent);
            g.drawLine (xPos, b.getY() + topPad * 0.70f, xPos, b.getBottom(), 2.0f * sc);

            juce::Path flag;
            if (isStart)
            {
                flag.startNewSubPath (xPos, triTop);
                flag.lineTo (xPos + triW, triTop + triH * 0.5f);
                flag.lineTo (xPos, triTop + triH);
            }
            else
            {
                flag.startNewSubPath (xPos, triTop);
                flag.lineTo (xPos - triW, triTop + triH * 0.5f);
                flag.lineTo (xPos, triTop + triH);
            }
            flag.closeSubPath();

            g.setColour (isActive ? juce::Colours::white : th.accent);
            g.fillPath (flag);
            g.setColour (juce::Colours::black);
            g.strokePath (flag, juce::PathStrokeType (1.1f * sc));

            const juce::Rectangle<float> handle (xPos - handleW * 0.5f,
                                                 b.getBottom() - handleH - handleBottomPad,
                                                 handleW,
                                                 handleH);
            g.setColour (isActive ? juce::Colours::white : th.accent);
            g.fillRoundedRectangle (handle, 2.0f * sc);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (handle, 2.0f * sc, 1.0f);

            g.setColour (th.textOnAccent);
            g.drawLine (xPos - 1.3f * sc, handle.getY() + 3.0f * sc, xPos - 1.3f * sc, handle.getBottom() - 3.0f * sc, 1.0f);
            g.drawLine (xPos + 1.3f * sc, handle.getY() + 3.0f * sc, xPos + 1.3f * sc, handle.getBottom() - 3.0f * sc, 1.0f);
        };

        drawMarker (xs, true,  activeDrag == Drag::start);
        drawMarker (xe, false, activeDrag == Drag::end);

        // ---- progreso de la preescucha (sobre la selección)
        if (playhead >= 0.0f)
        {
            const float playNorm = trimStart + playhead * (trimEnd - trimStart);
            const float px = b.getX() + normToX (playNorm);
            if (px >= b.getX() && px <= b.getRight())
            {
                g.setColour (th.text.withAlpha (0.95f));
                g.drawLine (px, b.getY() + topPad * 0.5f, px, b.getBottom(), 1.8f * sc);
            }
        }

        // ---- etiqueta flotante con tiempo exacto mientras se arrastra Start o End
        auto formatExact = [] (double sec) -> juce::String
        {
            return sec < 0.1 ? juce::String (juce::roundToInt (sec * 1000.0)) + " ms"
                             : juce::String (sec, 2) + " s";
        };

        const double selSec = sampleSeconds * (double) (trimEnd - trimStart);

        if (activeDrag == Drag::start || activeDrag == Drag::end)
        {
            const bool isStart = (activeDrag == Drag::start);
            const double markerSec = sampleSeconds * (double) (isStart ? trimStart : trimEnd);
            const juce::String badgeText = (isStart ? "START " : "END ")
                                         + formatExact (markerSec)
                                         + "  |  "
                                         + formatExact (selSec);

            const auto font = Fonts::mono (10.5f * sc, true);
            const float badgeW = juce::jmax (132.0f * sc, font.getStringWidthFloat (badgeText) + 14.0f * sc);
            const float badgeH = 18.0f * sc;
            const float anchorX = isStart ? xs : xe;
            float bx = isStart ? (anchorX + 10.0f * sc) : (anchorX - badgeW - 10.0f * sc);
            bx = juce::jlimit (b.getX() + 6.0f * sc, b.getRight() - badgeW - 6.0f * sc, bx);
            const float by = b.getY() + topPad + 4.0f * sc;

            const juce::Rectangle<float> badgeR (bx, by, badgeW, badgeH);
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillRoundedRectangle (badgeR.translated (1.5f, 1.5f), 4.0f * sc);
            g.setColour (th.panel.withAlpha (0.94f));
            g.fillRoundedRectangle (badgeR, 4.0f * sc);
            g.setColour (th.accent);
            g.drawRoundedRectangle (badgeR, 4.0f * sc, 1.2f);

            g.setColour (th.text);
            g.setFont (font);
            g.drawText (badgeText, badgeR.toNearestInt(), juce::Justification::centred, false);
        }

        // ---- barra de desplazamiento horizontal cuando hay zoom activo
        if (isZoomed())
        {
            const auto track = getScrollbarTrackRect();
            const auto thumb = getScrollbarThumbRect();

            g.setColour (juce::Colours::black.withAlpha (0.75f));
            g.fillRoundedRectangle (track, track.getHeight() * 0.5f);
            g.setColour (th.accent.withAlpha (activeDrag == Drag::scrollbar ? 0.95f : 0.72f));
            g.fillRoundedRectangle (thumb, thumb.getHeight() * 0.5f);
        }

        // ---- botones compactos '+' y '-' en la esquina inferior derecha
        auto drawZoomBtn = [&] (juce::Rectangle<float> r, const char* symbol, int hoverId)
        {
            const bool isHover = (hoveredZoomBtn == hoverId);
            const float c = 4.0f * sc;
            g.setColour (isHover ? th.raised.brighter (0.16f) : th.raised.withAlpha (0.85f));
            g.fillRoundedRectangle (r, c);
            g.setColour (isHover ? th.accent : th.border.brighter (0.18f));
            g.drawRoundedRectangle (r, c, 1.2f);

            g.setColour (isHover ? th.accent : th.text);
            g.setFont (Fonts::mono (12.5f * sc, true));
            g.drawText (symbol, r.toNearestInt(), juce::Justification::centred, false);
        };

        drawZoomBtn (getMinusButtonRect(), "-", -1);
        drawZoomBtn (getPlusButtonRect(),  "+",  1);

        // ---- etiqueta discreta superior (SAMPLE total + zoom + modo STUTTER / CLEAN)
        juce::String infoText = "SAMPLE  " + juce::String (sampleSeconds, 2) + " s";
        if (isZoomed())
            infoText += "  |  " + juce::String (1.0f / viewSpan(), 1) + "x";
        if (! effectOn)
        {
            infoText += "  |  CLEAN";
        }
        else if (modeIndex == 1)
        {
            static constexpr const char* rateLabels[3] = { "1/8", "1/16", "1/32" };
            static constexpr const char* repLabels[4]  = { "2x", "4x", "8x", "LOOP" };
            infoText += "  |  STUTTER " + juce::String (repLabels[stutterRepeatsIndex])
                      + " " + juce::String (rateLabels[stutterRateIndex]);
        }

        g.setColour (effectOn ? th.textDim : th.text);
        g.setFont (Fonts::mono (10.5f * sc, true));
        g.drawText (infoText,
                    juce::Rectangle<float> (b.getX() + 10.0f * sc, b.getY() + 6.0f * sc, 340.0f * sc, 16.0f * sc),
                    juce::Justification::centredLeft, false);

        // ---- etiqueta discreta y limpia con la duración exacta del recorte (esquina inferior izquierda)
        const juce::String durText = formatExact (selSec);
        const auto durFont = Fonts::mono (10.5f * sc, true);
        const float durW = durFont.getStringWidthFloat (durText) + 12.0f * sc;
        const float durH = 17.0f * sc;
        const float durY = b.getBottom() - (isZoomed() ? 10.0f : 5.0f) * sc - durH;
        const juce::Rectangle<float> durRect (b.getX() + 8.0f * sc, durY, durW, durH);

        g.setColour (th.displayBg.withAlpha (0.82f));
        g.fillRoundedRectangle (durRect, 4.0f * sc);
        g.setColour (th.border.brighter (0.15f));
        g.drawRoundedRectangle (durRect, 4.0f * sc, 1.0f);

        g.setColour (effectOn ? th.accent : th.text);
        g.setFont (durFont);
        g.drawText (durText, durRect.toNearestInt(), juce::Justification::centred, false);
    }

    if (fileDragOver)
    {
        g.setColour (th.accent.withAlpha (0.14f));
        g.fillAll();
    }

    g.setColour (fileDragOver ? th.accent : juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (0.5f), corner, fileDragOver ? 2.0f : 1.5f);
}

//==============================================================================
// BpmControl: lectura numérica arrastrable / editable (40.0 - 240.0 BPM)
//==============================================================================
BpmControl::BpmControl()
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
}

void BpmControl::setDisplayBpm (double bpm, bool isSyncedToHost)
{
    const double clamped = juce::jlimit (40.0, 240.0, std::round (bpm * 10.0) / 10.0);
    if (! juce::approximatelyEqual (clamped, currentBpm) || synced != isSyncedToHost)
    {
        currentBpm = clamped;
        synced = isSyncedToHost;
        repaint();
    }
}

void BpmControl::paint (juce::Graphics& g)
{
    const auto& th = themeOf (*this);
    const bool hasBg = hasBgImageOf (*this);
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = 5.0f;
    const float sh = hasBg ? 2.2f : 1.2f;
    const float bw = hasBg ? 1.8f : 1.2f;
    const bool lit = isMouseOverOrDragging() || (editor != nullptr && editor->isVisible());

    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillRoundedRectangle (r.translated (sh, sh), corner);

    g.setColour (lit ? th.raised.brighter (0.12f) : th.raised.withAlpha (0.94f));
    g.fillRoundedRectangle (r, corner);

    g.setColour (hasBg ? juce::Colours::black
                       : (lit ? th.accent.withAlpha (0.85f)
                              : (synced ? juce::Colours::black.withAlpha (0.85f) : th.accent.withAlpha (0.75f))));
    g.drawRoundedRectangle (r.reduced (0.4f), corner, bw);

    if (editor != nullptr && editor->isVisible())
        return;

    const float h = r.getHeight();
    g.setFont (Fonts::mono (juce::jmax (10.5f, h * 0.48f), true));
    g.setColour (synced ? (hasBg ? juce::Colours::white.withAlpha (0.85f) : th.textDim) : th.accent);
    g.drawFittedText (juce::String (currentBpm, 1) + " BPM",
                      r.reduced (4.0f, 0.0f).toNearestInt(),
                      juce::Justification::centred, 1);
}

void BpmControl::resized()
{
    if (editor != nullptr)
        editor->setBounds (getLocalBounds().reduced (2));
}

void BpmControl::mouseDown (const juce::MouseEvent&)
{
    if (editor != nullptr && editor->isVisible())
        return;

    dragStartBpm = currentBpm;
    didDrag = false;
}

void BpmControl::mouseDrag (const juce::MouseEvent& e)
{
    if (editor != nullptr && editor->isVisible())
        return;

    if (! didDrag && e.getDistanceFromDragStart() < 3)
        return;

    didDrag = true;

    const bool fine = e.mods.isShiftDown();
    const double sensitivity = fine ? 0.08 : 0.40;
    const double delta = (double) (-e.getDistanceFromDragStartY()) * sensitivity;
    const double next = juce::jlimit (40.0, 240.0, std::round ((dragStartBpm + delta) * 10.0) / 10.0);

    if (! juce::approximatelyEqual (next, currentBpm) || synced)
    {
        currentBpm = next;
        synced = false;
        repaint();
        if (onManualBpmCommitted)
            onManualBpmCommitted (currentBpm);
    }
}

void BpmControl::mouseUp (const juce::MouseEvent& e)
{
    if (! didDrag && e.mods.isLeftButtonDown() && ! e.mouseWasDraggedSinceMouseDown())
        beginTextEdit();

    didDrag = false;
}

void BpmControl::mouseDoubleClick (const juce::MouseEvent&)
{
    if (editor != nullptr)
    {
        editor->setVisible (false);
        juce::Component::SafePointer<BpmControl> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->editor.reset(); });
    }

    currentBpm = 120.0;
    synced = false;
    repaint();

    if (onManualBpmCommitted)
        onManualBpmCommitted (currentBpm);
}

void BpmControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (editor != nullptr && editor->isVisible())
        return;

    if (std::abs (wheel.deltaY) < 0.0001f)
        return;

    const double step = e.mods.isShiftDown() ? 0.1 : 1.0;
    const double dir  = wheel.deltaY > 0.0f ? 1.0 : -1.0;
    const double next = juce::jlimit (40.0, 240.0, std::round ((currentBpm + dir * step) * 10.0) / 10.0);

    currentBpm = next;
    synced = false;
    repaint();

    if (onManualBpmCommitted)
        onManualBpmCommitted (currentBpm);
}

void BpmControl::beginTextEdit()
{
    if (editor != nullptr && editor->isVisible())
        return;

    const auto& th = themeOf (*this);

    editor = std::make_unique<juce::TextEditor>();
    editor->setMultiLine (false);
    editor->setReturnKeyStartsNewLine (false);
    editor->setJustification (juce::Justification::centred);
    editor->setFont (Fonts::mono (juce::jmax (10.5f, (float) getHeight() * 0.46f), true));
    editor->setInputRestrictions (6, "0123456789.,");
    editor->setColour (juce::TextEditor::backgroundColourId, th.displayBg);
    editor->setColour (juce::TextEditor::textColourId, th.text);
    editor->setColour (juce::TextEditor::outlineColourId, th.accent);
    editor->setColour (juce::TextEditor::focusedOutlineColourId, th.accent);
    editor->setText (juce::String (currentBpm, 1), false);
    editor->selectAll();

    editor->onReturnKey = [this] { commitTextEdit(); };
    editor->onFocusLost = [this] { commitTextEdit(); };
    editor->onEscapeKey = [this]
    {
        if (editor != nullptr)
        {
            editor->onFocusLost = nullptr;
            editor->setVisible (false);
            juce::Component::SafePointer<BpmControl> safe (this);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->editor.reset(); });
        }
        repaint();
    };

    addAndMakeVisible (*editor);
    editor->setBounds (getLocalBounds().reduced (2));
    editor->grabKeyboardFocus();
}

void BpmControl::commitTextEdit()
{
    if (editor == nullptr || ! editor->isVisible())
        return;

    editor->onFocusLost = nullptr;
    editor->onReturnKey = nullptr;
    editor->onEscapeKey = nullptr;
    editor->setVisible (false);

    const auto txt = editor->getText().trim().replaceCharacter (',', '.');
    if (txt.isNotEmpty())
    {
        const double parsed = txt.getDoubleValue();
        if (parsed > 0.0)
        {
            const double clamped = juce::jlimit (40.0, 240.0, std::round (parsed * 10.0) / 10.0);
            currentBpm = clamped;
            synced = false;
            if (onManualBpmCommitted)
                onManualBpmCommitted (currentBpm);
        }
    }

    juce::Component::SafePointer<BpmControl> safe (this);
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->editor.reset(); });
    repaint();
}

//==============================================================================
// KnobComponent
//==============================================================================
namespace
{
    juce::String formatValue (KnobComponent::Format f, double v)
    {
        switch (f)
        {
            case KnobComponent::Format::Seconds:
                return v < 1.0 ? juce::String (juce::roundToInt (v * 1000.0)) + " ms"
                               : juce::String (v, 2) + " s";
            case KnobComponent::Format::Percent:
                return juce::String (v, 1) + " %";
            case KnobComponent::Format::Hertz:
                return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz"
                                   : juce::String (juce::roundToInt (v)) + " Hz";
        }
        return {};
    }

    double parseValue (KnobComponent::Format f, const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        double n = t.getDoubleValue();

        if (f == KnobComponent::Format::Seconds && t.endsWith ("ms"))
            n /= 1000.0;
        else if (f == KnobComponent::Format::Hertz && t.contains ("k"))
            n *= 1000.0;

        return n;
    }
}

KnobComponent::KnobComponent (juce::AudioProcessorValueTreeState& apvts,
                              const juce::String& paramID,
                              const juce::String& titleText,
                              Format format)
    : title (titleText)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters ({ juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f,
                                  true });
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);

    // Shift = ajuste fino (modo velocidad); doble clic = valor por defecto
    slider.setVelocityBasedMode (false);
    slider.setVelocityModeParameters (1.0, 1, 0.0, true, juce::ModifierKeys::shiftModifier);

    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);

    // Después del attachment: éste reescribe las funciones de texto del slider
    slider.textFromValueFunction = [format] (double v) { return formatValue (format, v); };
    slider.valueFromTextFunction = [format] (const juce::String& s) { return parseValue (format, s); };

    if (auto* p = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));

    slider.updateText();
}

void KnobComponent::paint (juce::Graphics& g)
{
    const auto& th = themeOf (*this);
    const bool withStroke = hasBgImageOf (*this);
    const float h = (float) getHeight();

    drawBrutalistText (g,
                       title,
                       juce::Rectangle<float> (0.0f, 0.0f, (float) getWidth(), h * 0.16f),
                       Fonts::ui (juce::jmax (10.0f, h * 0.105f), true, 0.12f),
                       withStroke ? juce::Colours::white : th.textDim,
                       juce::Justification::centred,
                       withStroke,
                       h / 114.0f);
}

void KnobComponent::resized()
{
    const int titleH = juce::roundToInt ((float) getHeight() * 0.16f);
    const int textH  = juce::jmax (16, juce::roundToInt ((float) getHeight() * 0.17f));

    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::roundToInt ((float) getWidth() * 0.84f), textH);
    slider.setBounds (0, titleH, getWidth(), getHeight() - titleH);
}

//==============================================================================
// Presets de interfaz (solo escriben parámetros del APVTS)
//==============================================================================
namespace
{
    struct Preset { const char* name; float decay, swell, filter, mix; int sync; };

    constexpr Preset presets[] =
    {
        { "Init",         2.0f, 60.0f,  8000.0f, 35.0f, 1 },
        { "Vocal Swell",  3.0f, 70.0f,  6000.0f, 40.0f, 2 },
        { "Short Riser",  1.2f, 45.0f, 12000.0f, 30.0f, 0 },
        { "Dreamy Wash",  5.5f, 80.0f,  4500.0f, 55.0f, 3 },
        { "Hard Pull",    1.8f, 90.0f, 10000.0f, 45.0f, 1 }
    };

    const juce::Identifier themeIndexId   ("themeIndex");
    const juce::Identifier customAccentId ("customAccent");
    const juce::Identifier bgImagePathId  ("bgImagePath");
    const juce::Identifier panelBlurId    ("panelBlur");

    // Deslizador compacto de "Panel Blur" (0% - 100%) integrado en el menú de paleta
    class PanelBlurMenuItem : public juce::PopupMenu::CustomComponent
    {
    public:
        PanelBlurMenuItem (float initialBlur, std::function<void (float)> onBlurChanged)
            : juce::PopupMenu::CustomComponent (false),
              currentValue (juce::jlimit (0.0f, 100.0f, initialBlur)),
              callback (std::move (onBlurChanged))
        {
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setRange (0.0, 100.0, 1.0);
            slider.setValue ((double) currentValue, juce::dontSendNotification);
            slider.setMouseCursor (juce::MouseCursor::PointingHandCursor);
            slider.onValueChange = [this]
            {
                currentValue = (float) slider.getValue();
                repaint();
                if (callback)
                    callback (currentValue);
            };
            addAndMakeVisible (slider);
        }

        void getIdealSize (int& idealWidth, int& idealHeight) override
        {
            idealWidth  = 216;
            idealHeight = 46;
        }

        void paint (juce::Graphics& g) override
        {
            const auto& th = themeOf (*this);
            const auto area = getLocalBounds().reduced (10, 4);
            const auto topRow = area.withHeight (18);

            g.setFont (Fonts::ui (13.0f, true));
            g.setColour (th.text);
            g.drawText ("Panel Blur", topRow, juce::Justification::centredLeft, false);

            g.setFont (Fonts::mono (12.5f, true));
            g.setColour (currentValue > 0.0f ? th.accent : th.textDim);
            g.drawText (juce::String (juce::roundToInt (currentValue)) + "%",
                        topRow, juce::Justification::centredRight, false);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (10, 4);
            area.removeFromTop (19);
            slider.setBounds (area);
        }

    private:
        juce::Slider slider;
        float currentValue = 0.0f;
        std::function<void (float)> callback;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelBlurMenuItem)
    };

    // ColourSelector que notifica cada cambio de color en vivo
    class AccentPicker : public juce::ColourSelector,
                         private juce::ChangeListener
    {
    public:
        AccentPicker (juce::Colour initial, const Theme& theme, std::function<void (juce::Colour)> onColourChanged)
            : juce::ColourSelector (juce::ColourSelector::showColourAtTop
                                        | juce::ColourSelector::showSliders
                                        | juce::ColourSelector::showColourspace, 4, 7),
              callback (std::move (onColourChanged))
        {
            setColour (juce::ColourSelector::backgroundColourId, theme.panel);
            setColour (juce::ColourSelector::labelTextColourId,  theme.text);
            setCurrentColour (initial, juce::dontSendNotification);
            addChangeListener (this);
            setSize (250, 300);
        }

        ~AccentPicker() override { removeChangeListener (this); }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (callback)
                callback (getCurrentColour());
        }

        std::function<void (juce::Colour)> callback;
    };
}

//==============================================================================
// BackVerbAudioProcessorEditor
//==============================================================================
BackVerbAudioProcessorEditor::BackVerbAudioProcessorEditor (BackVerbAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      apvts (p.apvts),
      decayKnob  (p.apvts, BackVerb::ParamID::decay,    "DECAY",  KnobComponent::Format::Seconds),
      swellKnob  (p.apvts, BackVerb::ParamID::swell,    "SWELL",  KnobComponent::Format::Percent),
      filterKnob (p.apvts, BackVerb::ParamID::filter,   "FILTER", KnobComponent::Format::Hertz),
      panKnob    (p.apvts, BackVerb::ParamID::panDepth, "PAN",    KnobComponent::Format::Percent),
      mixKnob    (p.apvts, BackVerb::ParamID::mix,      "MIX",    KnobComponent::Format::Percent)
{
    setLookAndFeel (&laf);
    laf.setTheme (computeTheme());   // tema guardado en el estado (por defecto: Street Lime)

    // Restaurar nivel de blur e imagen de fondo personalizada si existen en el estado
    panelBlur = juce::jlimit (0.0f, 100.0f, (float) apvts.state.getProperty (panelBlurId, 0.0f));
    const auto savedBgPath = apvts.state.getProperty (bgImagePathId, juce::String()).toString();
    if (savedBgPath.isNotEmpty())
        loadBackgroundImage (juce::File (savedBgPath), false);

    // ---- cabecera: interruptor dual REVERSE / STUTTER + tasa 1/8, 1/16, 1/32 + REPEATS 2, 4, 8, ∞
    for (auto* btn : { &modeReverseBtn, &modeStutterBtn })
    {
        btn->setClickingTogglesState (true);
        btn->setRadioGroupId (1002);
        btn->getProperties().set ("compact", true);
        addAndMakeVisible (*btn);
    }
    modeReverseBtn.onClick = [this]
    {
        if (modeReverseBtn.getToggleState() && modeAttachment != nullptr)
            modeAttachment->setValueAsCompleteGesture (0.0f);
    };
    modeStutterBtn.onClick = [this]
    {
        if (modeStutterBtn.getToggleState() && modeAttachment != nullptr)
            modeAttachment->setValueAsCompleteGesture (1.0f);
    };

    static const char* stutterNames[3] = { "1/8", "1/16", "1/32" };
    for (size_t i = 0; i < stutterButtons.size(); ++i)
    {
        auto& btn = stutterButtons[i];
        btn.setButtonText (stutterNames[i]);
        btn.setClickingTogglesState (true);
        btn.setRadioGroupId (1003);
        btn.getProperties().set ("compact", true);
        btn.onClick = [this, i]
        {
            if (stutterButtons[i].getToggleState() && stutterAttachment != nullptr)
                stutterAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (btn);
    }

    const juce::String repeatNames[4] = { "2", "4", "8", juce::String::fromUTF8 ("\xe2\x88\x9e") };
    for (size_t i = 0; i < repeatButtons.size(); ++i)
    {
        auto& btn = repeatButtons[i];
        btn.setButtonText (repeatNames[i]);
        btn.setClickingTogglesState (true);
        btn.setRadioGroupId (1005);
        btn.getProperties().set ("compact", true);
        btn.onClick = [this, i]
        {
            if (repeatButtons[i].getToggleState() && stutterRepeatsAttachment != nullptr)
                stutterRepeatsAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (btn);
    }

    for (int i = 0; i < (int) std::size (presets); ++i)
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setSelectedId (1, juce::dontSendNotification);
    presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    addAndMakeVisible (paletteButton);
    paletteButton.onClick = [this] { showThemeMenu(); };

    // ---- botón ON / OFF (escucha limpia vs procesada) + BYPASS compacto
    effectOnButton.setClickingTogglesState (true);
    effectOnButton.getProperties().set ("compact", true);
    effectOnButton.setTooltip ("ON: Full effect chain | OFF: Clean original sample audition");
    effectOnButton.onClick = [this]
    {
        if (effectOnAttachment != nullptr)
            effectOnAttachment->setValueAsCompleteGesture (effectOnButton.getToggleState() ? 1.0f : 0.0f);
    };
    addAndMakeVisible (effectOnButton);

    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, BackVerb::ParamID::bypass, bypassButton);

    // ---- visualizador
    addAndMakeVisible (display);

    // ---- barra superior compacta del visualizador: FULL / REC / LOAD / PLAY / DRAG WAV
    display.onTrimChanged = [this] (float start, float end)
    {
        processorRef.setTrim (start, end);
    };
    display.onTrimReleased = [this]
    {
        if (processorRef.isPreviewing())
            processorRef.startPreview();
    };
    display.onViewChanged = [this]
    {
        const bool zoomed = display.hasPeaks() && display.isZoomed() && ! processorRef.isRecording();
        fullButton.setEnabled (zoomed);
        fullButton.setAlpha (zoomed ? 1.0f : 0.38f);
    };
    display.onClickToPreview = [this] (float normPos)
    {
        processorRef.startPreviewFromSampleNorm (normPos);
    };
    display.onFileDropped = [this] (const juce::File& file) { loadSampleFile (file); };

    for (auto* b : { &fullButton, &recButton, &loadButton, &playButton })
    {
        b->getProperties().set ("toolbar", true);
        addAndMakeVisible (*b);
    }
    recButton.getProperties().set ("record", true);
    playButton.getProperties().set ("playIcon", true);

    fullButton.setEnabled (false);
    fullButton.setAlpha (0.38f);
    fullButton.onClick = [this] { display.resetZoom(); };

    recButton.onClick  = [this] { toggleRecording(); };
    loadButton.onClick = [this] { launchFileChooser(); };
    playButton.onClick = [this] { togglePreview(); };

    dragButton.renderFile = [this] { return processorRef.renderTrimmedToTempFile(); };
    addAndMakeVisible (dragButton);

    // ---- pastillas de duración (TRANSITION)
    static const char* syncNames[4] = { "1/2", "1 BAR", "2 BARS", "4 BARS" };
    for (size_t i = 0; i < syncButtons.size(); ++i)
    {
        auto& btn = syncButtons[i];
        btn.setButtonText (syncNames[i]);
        btn.setClickingTogglesState (true);
        btn.setRadioGroupId (1001);
        btn.onClick = [this, i]
        {
            if (syncButtons[i].getToggleState() && syncAttachment != nullptr)
                syncAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (btn);
    }

    // ---- pastillas de TREMOLO (OFF, 1/8, 1/16, 1/32)
    static const char* tremNames[4] = { "OFF", "1/8", "1/16", "1/32" };
    for (size_t i = 0; i < tremoloButtons.size(); ++i)
    {
        auto& btn = tremoloButtons[i];
        btn.setButtonText (tremNames[i]);
        btn.setClickingTogglesState (true);
        btn.setRadioGroupId (1004);
        btn.onClick = [this, i]
        {
            if (tremoloButtons[i].getToggleState() && tremoloAttachment != nullptr)
                tremoloAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (btn);
    }

    // ---- botones de efectos vocales modulares: PHONE, CHORUS, REVERB
    for (auto* fxBtn : { &fxPhoneButton, &fxChorusButton, &fxReverbButton })
    {
        fxBtn->setClickingTogglesState (true);
        addAndMakeVisible (*fxBtn);
    }
    fxPhoneButton.setTooltip ("Radio / Telephone bandpass filter (300 Hz - 3.2 kHz) + warm saturation");
    fxChorusButton.setTooltip ("Stereo Chorus (12 - 22 ms dual modulated delay lines)");
    fxReverbButton.setTooltip ("Enable or disable the reverse reverb tail engine");

    fxPhoneAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, BackVerb::ParamID::fxPhone,  fxPhoneButton);
    fxChorusAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, BackVerb::ParamID::fxChorus, fxChorusButton);
    fxReverbAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, BackVerb::ParamID::fxReverb, fxReverbButton);

    // ---- control de Tempo: SYNC (DAW Host) + BPM manual
    tempoSyncButton.setClickingTogglesState (true);
    tempoSyncButton.getProperties().set ("compact", true);
    tempoSyncButton.getProperties().set ("syncToggle", true);
    tempoSyncButton.setTooltip ("Sync to DAW Host BPM (ON) or use Manual BPM (OFF)");
    tempoSyncButton.onClick = [this]
    {
        if (tempoSyncAttachment != nullptr)
            tempoSyncAttachment->setValueAsCompleteGesture (tempoSyncButton.getToggleState() ? 1.0f : 0.0f);
    };
    addAndMakeVisible (tempoSyncButton);

    bpmControl.onManualBpmCommitted = [this] (double newBpm)
    {
        if (isTempoSynced && tempoSyncAttachment != nullptr)
            tempoSyncAttachment->setValueAsCompleteGesture (0.0f);

        if (manualBpmAttachment != nullptr)
            manualBpmAttachment->setValueAsCompleteGesture ((float) newBpm);
    };
    addAndMakeVisible (bpmControl);

    // ---- attachments hacia UI + visualizador
    syncAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::sync),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 3, juce::roundToInt (v));
            syncButtons[(size_t) idx].setToggleState (true, juce::dontSendNotification);
            display.setSyncIndex (idx);
        });
    syncAttachment->sendInitialUpdate();

    swellAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::swell),
        [this] (float v) { display.setSwell (v); });
    swellAttachment->sendInitialUpdate();

    decayAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::decay),
        [this] (float v) { display.setDecay (v); });
    decayAttachment->sendInitialUpdate();

    modeAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::mode),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 1, juce::roundToInt (v));
            modeReverseBtn.setToggleState (idx == 0, juce::dontSendNotification);
            modeStutterBtn.setToggleState (idx == 1, juce::dontSendNotification);
            display.setMode (idx);
            updateModeControlVisuals();
        });
    modeAttachment->sendInitialUpdate();

    stutterAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::stutterRate),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 2, juce::roundToInt (v));
            stutterButtons[(size_t) idx].setToggleState (true, juce::dontSendNotification);
            display.setStutterRate (idx);
        });
    stutterAttachment->sendInitialUpdate();

    stutterRepeatsAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::stutterRepeats),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 3, juce::roundToInt (v));
            repeatButtons[(size_t) idx].setToggleState (true, juce::dontSendNotification);
            display.setStutterRepeats (idx);
        });
    stutterRepeatsAttachment->sendInitialUpdate();

    tremoloAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::tremolo),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 3, juce::roundToInt (v));
            tremoloButtons[(size_t) idx].setToggleState (true, juce::dontSendNotification);
            display.setTremolo (idx);
        });
    tremoloAttachment->sendInitialUpdate();

    effectOnAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::effectOn),
        [this] (float v)
        {
            const bool on = (v > 0.5f);
            effectOnButton.setToggleState (on, juce::dontSendNotification);
            effectOnButton.setButtonText (on ? "ON" : "OFF");
            display.setEffectOn (on);

            if (processorRef.isPreviewing())
                processorRef.startPreview();
        });
    effectOnAttachment->sendInitialUpdate();

    tempoSyncAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::tempoSync),
        [this] (float v)
        {
            isTempoSynced = (v > 0.5f);
            tempoSyncButton.setToggleState (isTempoSynced, juce::dontSendNotification);
            updateTempoDisplay();

            if (processorRef.isPreviewing())
                processorRef.startPreview();
        });
    tempoSyncAttachment->sendInitialUpdate();

    manualBpmAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::manualBpm),
        [this] (float v)
        {
            currentManualBpm = juce::jlimit (40.0, 240.0, (double) v);
            updateTempoDisplay();

            if (! isTempoSynced && processorRef.isPreviewing())
                processorRef.startPreview();
        });
    manualBpmAttachment->sendInitialUpdate();

    // ---- fila de 5 perillas proporcionales: DECAY, SWELL, FILTER, PAN, MIX
    addAndMakeVisible (decayKnob);
    addAndMakeVisible (swellKnob);
    addAndMakeVisible (filterKnob);
    addAndMakeVisible (panKnob);
    addAndMakeVisible (mixKnob);

    apvts.state.addListener (this);   // restaura tema e imagen si el host recarga el estado

    refreshSampleDisplay();           // si el editor se reabre con un sample ya cargado
    startTimerHz (30);

    // ---- ventana redimensionable manteniendo 700x480
    setResizable (true, true);
    setResizeLimits (560, 384, 1400, 960);
    getConstrainer()->setFixedAspectRatio (700.0 / 480.0);
    setSize (700, 480);
}

BackVerbAudioProcessorEditor::~BackVerbAudioProcessorEditor()
{
    stopTimer();
    apvts.state.removeListener (this);
    cancelPendingUpdate();
    setLookAndFeel (nullptr);
}

void BackVerbAudioProcessorEditor::updateModeControlVisuals()
{
    const bool isStutter = modeStutterBtn.getToggleState();
    for (auto& btn : stutterButtons)
    {
        btn.setEnabled (isStutter);
        btn.setAlpha (isStutter ? 1.0f : 0.42f);
    }
    for (auto& btn : repeatButtons)
    {
        btn.setEnabled (isStutter);
        btn.setAlpha (isStutter ? 1.0f : 0.42f);
    }
    repaint (headerPanel.toNearestInt());
}

void BackVerbAudioProcessorEditor::updateTempoDisplay()
{
    const double shownBpm = isTempoSynced ? processorRef.getLastHostBpm() : currentManualBpm;
    bpmControl.setDisplayBpm (shownBpm, isTempoSynced);
    display.setBpm (shownBpm);
}

void BackVerbAudioProcessorEditor::applyPreset (int index)
{
    if (index < 0 || index >= (int) std::size (presets))
        return;

    const auto& pr = presets[(size_t) index];

    auto setParam = [this] (const char* id, float value)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };

    setParam (BackVerb::ParamID::decay,  pr.decay);
    setParam (BackVerb::ParamID::swell,  pr.swell);
    setParam (BackVerb::ParamID::filter, pr.filter);
    setParam (BackVerb::ParamID::mix,    pr.mix);
    setParam (BackVerb::ParamID::sync,   (float) pr.sync);
}

//==============================================================================
void BackVerbAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float s = uiScale;
    const auto& th = laf.getTheme();
    const bool hasBg = backgroundImage.isValid();

    g.fillAll (th.background);

    float destX = 0.0f, destY = 0.0f, destW = 0.0f, destH = 0.0f;

    // 1) Imagen de fondo nítida cubriendo toda la ventana sin deformar proporciones (cover crop)
    if (hasBg)
    {
        const float w  = (float) getWidth();
        const float h  = (float) getHeight();
        const float iw = (float) backgroundImage.getWidth();
        const float ih = (float) backgroundImage.getHeight();
        const float coverScale = juce::jmax (w / juce::jmax (1.0f, iw), h / juce::jmax (1.0f, ih));

        destW = iw * coverScale;
        destH = ih * coverScale;
        destX = (w - destW) * 0.5f;
        destY = (h - destH) * 0.5f;

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (backgroundImage,
                     destX, destY, destW, destH,
                     0, 0, backgroundImage.getWidth(), backgroundImage.getHeight());
    }

    // 2) Blur exclusivo dentro de los 4 paneles principales + bordes negros (2.2 px) y sombras duras (+4 px)
    const bool usePanelBlur = hasBg && panelBlur > 0.0f && blurredBackgroundImage.isValid();
    const float corner = 10.0f * s;

    for (auto* r : { &headerPanel, &displayPanel, &syncPanel, &knobPanel })
    {
        if (usePanelBlur)
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path panelClip;
            panelClip.addRoundedRectangle (*r, corner);
            g.reduceClipRegion (panelClip, juce::AffineTransform());

            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (blurredBackgroundImage,
                         destX, destY, destW, destH,
                         0, 0, blurredBackgroundImage.getWidth(), blurredBackgroundImage.getHeight());
        }

        laf.drawPanel (g, *r, s);
    }

    // ---- logo (barras de amplitud creciente) + título BACKVERB (+14 px de ancho para lectura íntegra)
    {
        const float bw = 3.0f * s, gap = 1.4f * s;
        const float logoH = 22.0f * s;
        const float x0 = 25.0f * s;
        const float yBottom = headerPanel.getCentreY() + logoH * 0.5f;
        static constexpr float fr[5] = { 0.22f, 0.38f, 0.58f, 0.80f, 1.00f };

        for (int i = 0; i < 5; ++i)
        {
            const float bh = logoH * fr[i];
            const auto barR = juce::Rectangle<float> (x0 + (float) i * (bw + gap), yBottom - bh, bw, bh);
            if (hasBg)
            {
                g.setColour (juce::Colours::black);
                g.fillRoundedRectangle (barR.expanded (1.0f), bw * 0.5f);
            }
            g.setColour (th.accent.withAlpha (0.45f + 0.55f * (float) i / 4.0f));
            g.fillRoundedRectangle (barR, bw * 0.5f);
        }

        drawBrutalistText (g,
                           "BACKVERB",
                           juce::Rectangle<float> (50.0f * s, headerPanel.getY(), 111.0f * s, headerPanel.getHeight()),
                           Fonts::ui (15.5f * s, true, 0.16f),
                           hasBg ? juce::Colours::white : th.text,
                           juce::Justification::centredLeft,
                           hasBg,
                           s);
    }

    // ---- etiqueta "REPEATS" junto a los botones 2 / 4 / 8 / ∞ en la cabecera
    {
        const bool isStutter = modeStutterBtn.getToggleState();
        const auto repFont = Fonts::ui (10.0f * s, true, 0.10f);
        const auto repCol  = (hasBg ? juce::Colours::white : th.textDim).withAlpha (isStutter ? 1.0f : 0.42f);

        drawBrutalistText (g,
                           "REPEATS",
                           juce::Rectangle<float> (216.0f * s, 44.0f * s, 66.0f * s, 21.0f * s),
                           repFont, repCol, juce::Justification::centredRight, hasBg, s);
    }

    // ---- etiquetas de la sección TRANSITION, TREMOLO, VOCAL FX y TEMPO + separador vertical
    const auto labelFont = Fonts::ui (11.0f * s, true, 0.10f);
    const auto labelCol  = hasBg ? juce::Colours::white : th.textDim;

    drawBrutalistText (g,
                       "TRANSITION",
                       juce::Rectangle<float> (28.0f * s, 231.0f * s, 94.0f * s, 25.0f * s),
                       labelFont, labelCol, juce::Justification::centredLeft, hasBg, s);

    drawBrutalistText (g,
                       "TREMOLO",
                       juce::Rectangle<float> (28.0f * s, 266.0f * s, 94.0f * s, 25.0f * s),
                       labelFont, labelCol, juce::Justification::centredLeft, hasBg, s);

    drawBrutalistText (g,
                       "VOCAL FX",
                       juce::Rectangle<float> (28.0f * s, 301.0f * s, 94.0f * s, 25.0f * s),
                       labelFont, labelCol, juce::Justification::centredLeft, hasBg, s);

    g.setColour (juce::Colours::black.withAlpha (hasBg ? 0.85f : 0.55f));
    g.drawLine (518.0f * s, 231.0f * s, 518.0f * s, 291.0f * s, juce::jmax (1.2f, (hasBg ? 2.0f : 1.5f) * s));

    drawBrutalistText (g,
                       "TEMPO",
                       juce::Rectangle<float> (526.0f * s, 231.0f * s, 56.0f * s, 25.0f * s),
                       labelFont, labelCol, juce::Justification::centredLeft, hasBg, s);
}

void BackVerbAudioProcessorEditor::resized()
{
    uiScale = (float) getWidth() / 700.0f;
    const float s = uiScale;

    auto R = [s] (float x, float y, float w, float h)
    {
        return juce::Rectangle<float> (x * s, y * s, w * s, h * s);
    };

    headerPanel  = R (16.0f,  10.0f, 668.0f,  64.0f);
    displayPanel = R (16.0f,  82.0f, 668.0f, 132.0f);
    syncPanel    = R (16.0f, 222.0f, 668.0f, 112.0f);
    knobPanel    = R (16.0f, 342.0f, 668.0f, 126.0f);

    // cabecera: logo/título | fila 1: REVERSE/STUTTER + 1/8..1/32 | fila 2: REPEATS 2/4/8/∞ | presets/paleta/ON/BYPASS
    modeReverseBtn.setBounds (R (164.0f, 17.0f, 58.0f, 23.0f).toNearestInt());
    modeStutterBtn.setBounds (R (224.0f, 17.0f, 58.0f, 23.0f).toNearestInt());

    for (size_t i = 0; i < stutterButtons.size(); ++i)
        stutterButtons[i].setBounds (R (287.0f + (float) i * 34.0f, 17.0f, 32.0f, 23.0f).toNearestInt());

    for (size_t i = 0; i < repeatButtons.size(); ++i)
        repeatButtons[i].setBounds (R (287.0f + (float) i * 25.0f, 44.0f, 23.0f, 21.0f).toNearestInt());

    presetBox.setBounds      (R (395.0f, 28.0f, 109.0f, 28.0f).toNearestInt());
    paletteButton.setBounds  (R (510.0f, 28.0f,  28.0f, 28.0f).toNearestInt());
    effectOnButton.setBounds (R (544.0f, 28.0f,  48.0f, 28.0f).toNearestInt());
    bypassButton.setBounds   (R (598.0f, 28.0f,  78.0f, 28.0f).toNearestInt());

    // barra de herramientas compacta del visualizador (20 px alto): FULL | REC | LOAD | PLAY | DRAG WAV (82 px)
    fullButton.setBounds (R (398.0f, 94.0f, 40.0f, 20.0f).toNearestInt());
    recButton.setBounds  (R (442.0f, 94.0f, 44.0f, 20.0f).toNearestInt());
    loadButton.setBounds (R (490.0f, 94.0f, 44.0f, 20.0f).toNearestInt());
    playButton.setBounds (R (538.0f, 94.0f, 48.0f, 20.0f).toNearestInt());
    dragButton.setBounds (R (590.0f, 94.0f, 82.0f, 20.0f).toNearestInt());

    // visualizador (118 px de alto en escala 1:1)
    display.setBounds (R (24.0f, 89.0f, 652.0f, 118.0f).toNearestInt());

    // fila 1: pastillas de duración TRANSITION (izquierda) + SYNC (derecha)
    for (size_t i = 0; i < syncButtons.size(); ++i)
        syncButtons[i].setBounds (R (126.0f + (float) i * 97.0f, 231.0f, 92.0f, 25.0f).toNearestInt());

    // fila 2: pastillas de modulación TREMOLO (izquierda) + BPM manual (derecha)
    for (size_t i = 0; i < tremoloButtons.size(); ++i)
        tremoloButtons[i].setBounds (R (126.0f + (float) i * 97.0f, 266.0f, 92.0f, 25.0f).toNearestInt());

    tempoSyncButton.setBounds (R (584.0f, 231.0f,  88.0f, 25.0f).toNearestInt());
    bpmControl.setBounds      (R (526.0f, 266.0f, 146.0f, 25.0f).toNearestInt());

    // fila 3: efectos vocales modulares (PHONE, CHORUS, REVERB)
    fxPhoneButton.setBounds  (R (126.0f, 301.0f, 176.0f, 25.0f).toNearestInt());
    fxChorusButton.setBounds (R (311.0f, 301.0f, 176.0f, 25.0f).toNearestInt());
    fxReverbButton.setBounds (R (496.0f, 301.0f, 176.0f, 25.0f).toNearestInt());

    // fila de 5 perillas proporcionales: DECAY, SWELL, FILTER, PAN, MIX
    KnobComponent* knobs[5] = { &decayKnob, &swellKnob, &filterKnob, &panKnob, &mixKnob };
    for (int i = 0; i < 5; ++i)
        knobs[i]->setBounds (R (25.0f + (float) i * 131.0f, 348.0f, 124.0f, 114.0f).toNearestInt());
}

//==============================================================================
// PaletteButton: ícono vectorial limpio de paleta con borde fino de 1.2 px
//==============================================================================
void PaletteButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& th = themeOf (*this);
    const bool hasBg = hasBgImageOf (*this);

    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = 5.0f;
    const float sh = hasBg ? 2.0f : 1.4f;
    const float bw = hasBg ? 1.8f : 1.2f;

    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillRoundedRectangle (r.translated (sh, sh), corner);

    g.setColour (down ? th.raised.brighter (0.18f)
                      : (highlighted ? th.raised.brighter (0.12f) : th.raised.withAlpha (0.94f)));
    g.fillRoundedRectangle (r, corner);
    g.setColour ((highlighted || down) && ! hasBg ? th.accent.withAlpha (0.85f) : juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.4f), corner, bw);

    // cuerpo de la paleta + agujero del pulgar
    const auto icon = r.reduced (r.getHeight() * 0.22f);
    const auto c = icon.getCentre();
    const float rad = icon.getWidth() * 0.5f;

    g.setColour (th.text);
    g.drawEllipse (icon, 1.4f);
    g.drawEllipse (juce::Rectangle<float> (rad * 0.50f, rad * 0.50f)
                       .withCentre ({ c.x + rad * 0.45f, c.y + rad * 0.55f }), 1.2f);

    // gotas de color
    const juce::Colour dots[4] = { th.accent, th.text, th.bypassLed, th.textDim };
    const juce::Point<float> offs[4] = { { -0.52f, 0.10f }, { -0.30f, -0.44f }, { 0.15f, -0.54f }, { 0.54f, -0.14f } };
    const float pr = rad * 0.17f;

    for (int i = 0; i < 4; ++i)
    {
        g.setColour (dots[i]);
        g.fillEllipse (c.x + offs[i].x * rad - pr, c.y + offs[i].y * rad - pr, pr * 2.0f, pr * 2.0f);
    }
}

//==============================================================================
// Temas de color y Custom Skin (estado persistente en apvts.state)
//==============================================================================
Theme BackVerbAudioProcessorEditor::computeTheme() const
{
    const int index = juce::jlimit (0, Theme::numPresets - 1, (int) apvts.state.getProperty (themeIndexId, 0));
    auto theme = Theme::preset (index);

    const auto hex = apvts.state.getProperty (customAccentId, juce::String()).toString();
    if (hex.isNotEmpty())
        theme = theme.withAccent (juce::Colour::fromString (hex));

    return theme;
}

void BackVerbAudioProcessorEditor::applyTheme (const Theme& newTheme)
{
    const auto& current = laf.getTheme();
    if (newTheme == current)
        return;

    const bool accentOnly = newTheme.sameSurfaces (current);
    laf.setTheme (newTheme);

    if (accentOnly)
        repaint();
    else
        sendLookAndFeelChange();
}

void BackVerbAudioProcessorEditor::selectThemePreset (int index)
{
    apvts.state.setProperty (themeIndexId, juce::jlimit (0, Theme::numPresets - 1, index), nullptr);
    apvts.state.removeProperty (customAccentId, nullptr);
    applyTheme (computeTheme());
}

void BackVerbAudioProcessorEditor::setCustomAccent (juce::Colour newAccent)
{
    apvts.state.setProperty (customAccentId, newAccent.withAlpha (1.0f).toString(), nullptr);
    applyTheme (computeTheme());
}

juce::Colour BackVerbAudioProcessorEditor::extractVibrantColour (const juce::Image& image)
{
    if (! image.isValid())
        return juce::Colour (0xffBDFB04);

    constexpr int numBins = 24;
    double binWeight[numBins] = {};
    double binR[numBins] = {};
    double binG[numBins] = {};
    double binB[numBins] = {};

    const int w = image.getWidth();
    const int h = image.getHeight();
    const int stepX = juce::jmax (1, w / 64);
    const int stepY = juce::jmax (1, h / 64);

    juce::Image::BitmapData bmp (image, juce::Image::BitmapData::readOnly);

    for (int y = 0; y < h; y += stepY)
    {
        for (int x = 0; x < w; x += stepX)
        {
            const auto c = bmp.getPixelColour (x, y);
            const float sat = c.getSaturation();
            const float bri = c.getBrightness();

            if (sat < 0.22f || bri < 0.18f || bri > 0.98f)
                continue;

            const float score = sat * sat * (1.0f - std::abs (bri - 0.65f));
            const int bin = juce::jlimit (0, numBins - 1, (int) (c.getHue() * (float) numBins));

            binWeight[bin] += (double) score;
            binR[bin] += (double) c.getFloatRed()   * (double) score;
            binG[bin] += (double) c.getFloatGreen() * (double) score;
            binB[bin] += (double) c.getFloatBlue()  * (double) score;
        }
    }

    int bestBin = -1;
    double bestWeight = 0.0;
    for (int i = 0; i < numBins; ++i)
    {
        if (binWeight[i] > bestWeight)
        {
            bestWeight = binWeight[i];
            bestBin = i;
        }
    }

    if (bestBin < 0 || bestWeight <= 0.0)
        return juce::Colour (0xffBDFB04);

    const float r = (float) (binR[bestBin] / bestWeight);
    const float g = (float) (binG[bestBin] / bestWeight);
    const float b = (float) (binB[bestBin] / bestWeight);
    auto col = juce::Colour::fromFloatRGBA (r, g, b, 1.0f);

    return col.withSaturation (juce::jmax (0.65f, col.getSaturation()))
              .withBrightness (juce::jlimit (0.55f, 0.96f, col.getBrightness()));
}

juce::Image BackVerbAudioProcessorEditor::createBlurredImage (const juce::Image& source, float blurPercent)
{
    if (! source.isValid() || blurPercent <= 0.0f)
        return {};

    const int srcW = source.getWidth();
    const int srcH = source.getHeight();
    if (srcW <= 0 || srcH <= 0)
        return {};

    // Escala de trabajo acotada para desenfoque instantáneo (<5 ms) al mover el deslizador
    const int maxDim = juce::jmax (srcW, srcH);
    const float downScale = maxDim > 960 ? (960.0f / (float) maxDim) : 1.0f;
    const int w = juce::jmax (1, juce::roundToInt ((float) srcW * downScale));
    const int h = juce::jmax (1, juce::roundToInt ((float) srcH * downScale));

    juce::Image result (juce::Image::ARGB, w, h, true);
    {
        juce::Graphics g (result);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (source, 0, 0, w, h, 0, 0, srcW, srcH);
    }

    const int radius = juce::jlimit (1, 36, juce::roundToInt ((juce::jlimit (0.0f, 100.0f, blurPercent) / 100.0f) * 32.0f));
    const int win = 2 * radius + 1;

    std::vector<juce::uint32> bufA ((size_t) (w * h));
    std::vector<juce::uint32> bufB ((size_t) (w * h));

    juce::Image::BitmapData bmp (result, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const auto* px = reinterpret_cast<const juce::PixelARGB*> (bmp.getPixelPointer (x, y));
            bufA[(size_t) (y * w + x)] =
                ((juce::uint32) px->getAlpha() << 24)
              | ((juce::uint32) px->getRed()   << 16)
              | ((juce::uint32) px->getGreen() << 8)
              | ((juce::uint32) px->getBlue());
        }
    }

    auto boxH = [w, h, radius, win] (const std::vector<juce::uint32>& src, std::vector<juce::uint32>& dst)
    {
        for (int y = 0; y < h; ++y)
        {
            const int row = y * w;
            int sA = 0, sR = 0, sG = 0, sB = 0;

            for (int k = -radius; k <= radius; ++k)
            {
                const juce::uint32 c = src[(size_t) (row + juce::jlimit (0, w - 1, k))];
                sA += (int) ((c >> 24) & 0xff);
                sR += (int) ((c >> 16) & 0xff);
                sG += (int) ((c >> 8)  & 0xff);
                sB += (int) (c & 0xff);
            }

            for (int x = 0; x < w; ++x)
            {
                dst[(size_t) (row + x)] =
                    ((juce::uint32) (sA / win) << 24)
                  | ((juce::uint32) (sR / win) << 16)
                  | ((juce::uint32) (sG / win) << 8)
                  | ((juce::uint32) (sB / win));

                const juce::uint32 addC = src[(size_t) (row + juce::jlimit (0, w - 1, x + radius + 1))];
                const juce::uint32 remC = src[(size_t) (row + juce::jlimit (0, w - 1, x - radius))];

                sA += (int) ((addC >> 24) & 0xff) - (int) ((remC >> 24) & 0xff);
                sR += (int) ((addC >> 16) & 0xff) - (int) ((remC >> 16) & 0xff);
                sG += (int) ((addC >> 8)  & 0xff) - (int) ((remC >> 8)  & 0xff);
                sB += (int) (addC & 0xff)         - (int) (remC & 0xff);
            }
        }
    };

    auto boxV = [w, h, radius, win] (const std::vector<juce::uint32>& src, std::vector<juce::uint32>& dst)
    {
        for (int x = 0; x < w; ++x)
        {
            int sA = 0, sR = 0, sG = 0, sB = 0;

            for (int k = -radius; k <= radius; ++k)
            {
                const juce::uint32 c = src[(size_t) (juce::jlimit (0, h - 1, k) * w + x)];
                sA += (int) ((c >> 24) & 0xff);
                sR += (int) ((c >> 16) & 0xff);
                sG += (int) ((c >> 8)  & 0xff);
                sB += (int) (c & 0xff);
            }

            for (int y = 0; y < h; ++y)
            {
                dst[(size_t) (y * w + x)] =
                    ((juce::uint32) (sA / win) << 24)
                  | ((juce::uint32) (sR / win) << 16)
                  | ((juce::uint32) (sG / win) << 8)
                  | ((juce::uint32) (sB / win));

                const juce::uint32 addC = src[(size_t) (juce::jlimit (0, h - 1, y + radius + 1) * w + x)];
                const juce::uint32 remC = src[(size_t) (juce::jlimit (0, h - 1, y - radius) * w + x)];

                sA += (int) ((addC >> 24) & 0xff) - (int) ((remC >> 24) & 0xff);
                sR += (int) ((addC >> 16) & 0xff) - (int) ((remC >> 16) & 0xff);
                sG += (int) ((addC >> 8)  & 0xff) - (int) ((remC >> 8)  & 0xff);
                sB += (int) (addC & 0xff)         - (int) (remC & 0xff);
            }
        }
    };

    // 3 pasadas de box blur separable (~aproximación Gaussiana muy suave)
    for (int pass = 0; pass < 3; ++pass)
    {
        boxH (bufA, bufB);
        boxV (bufB, bufA);
    }

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const juce::uint32 v = bufA[(size_t) (y * w + x)];
            auto* px = reinterpret_cast<juce::PixelARGB*> (bmp.getPixelPointer (x, y));
            px->setARGB ((juce::uint8) ((v >> 24) & 0xff),
                         (juce::uint8) ((v >> 16) & 0xff),
                         (juce::uint8) ((v >> 8)  & 0xff),
                         (juce::uint8) (v & 0xff));
        }
    }

    return result;
}

void BackVerbAudioProcessorEditor::rebuildBlurredBackground()
{
    if (backgroundImage.isValid() && panelBlur > 0.0f)
        blurredBackgroundImage = createBlurredImage (backgroundImage, panelBlur);
    else
        blurredBackgroundImage = {};
}

void BackVerbAudioProcessorEditor::setPanelBlur (float newBlurPercent, bool saveToState)
{
    const float clamped = juce::jlimit (0.0f, 100.0f, std::round (newBlurPercent));
    if (juce::approximatelyEqual (clamped, panelBlur) && (clamped <= 0.0f || blurredBackgroundImage.isValid() || ! backgroundImage.isValid()))
        return;

    panelBlur = clamped;
    if (saveToState)
        apvts.state.setProperty (panelBlurId, (double) panelBlur, nullptr);

    rebuildBlurredBackground();
    repaint();
}

void BackVerbAudioProcessorEditor::launchBackgroundImageChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Cargar Imagen de Fondo", juce::File(), "*.png;*.jpg;*.jpeg");

    juce::Component::SafePointer<BackVerbAudioProcessorEditor> safe (this);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (safe != nullptr && file.existsAsFile())
                                      safe->loadBackgroundImage (file, true);
                              });
}

void BackVerbAudioProcessorEditor::loadBackgroundImage (const juce::File& file, bool saveToState)
{
    if (! file.existsAsFile())
        return;

    auto loaded = juce::ImageFileFormat::loadFrom (file);
    if (! loaded.isValid())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "BackVerb",
                                                "No se pudo cargar la imagen (.png, .jpg, .jpeg).");
        return;
    }

    backgroundImage = loaded;
    laf.setHasBackgroundImage (true);
    rebuildBlurredBackground();

    if (saveToState)
        apvts.state.setProperty (bgImagePathId, file.getFullPathName(), nullptr);

    sendLookAndFeelChange();
    repaint();
}

void BackVerbAudioProcessorEditor::clearBackgroundImage()
{
    backgroundImage = {};
    blurredBackgroundImage = {};
    laf.setHasBackgroundImage (false);
    apvts.state.removeProperty (bgImagePathId, nullptr);
    sendLookAndFeelChange();
    repaint();
}

void BackVerbAudioProcessorEditor::applyAutoColorFromImage()
{
    if (! backgroundImage.isValid())
        return;

    setCustomAccent (extractVibrantColour (backgroundImage));
}

void BackVerbAudioProcessorEditor::showThemeMenu()
{
    const bool hasCustom = apvts.state.getProperty (customAccentId, juce::String()).toString().isNotEmpty();
    const int current = juce::jlimit (0, Theme::numPresets - 1, (int) apvts.state.getProperty (themeIndexId, 0));
    const bool hasBg = backgroundImage.isValid();

    juce::PopupMenu menu;
    for (int i = 0; i < Theme::numPresets; ++i)
        menu.addColouredItem (i + 1, Theme::presetName (i), Theme::preset (i).accent, true, ! hasCustom && i == current);

    menu.addSeparator();
    menu.addItem (100, "Color Personalizado...", true, hasCustom);
    menu.addSeparator();
    menu.addItem (200, "Cargar Imagen de Fondo...", true, false);
    menu.addItem (201, "Quitar Imagen de Fondo", hasBg, false);
    menu.addItem (202, "Auto-Color desde Imagen", hasBg, false);
    menu.addSeparator();
    menu.addCustomItem (300, std::make_unique<PanelBlurMenuItem> (
        panelBlur,
        [safe = juce::Component::SafePointer<BackVerbAudioProcessorEditor> (this)] (float v)
        {
            if (safe != nullptr)
                safe->setPanelBlur (v, true);
        }));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paletteButton),
                        [safe = juce::Component::SafePointer<BackVerbAudioProcessorEditor> (this)] (int result)
                        {
                            if (safe == nullptr || result == 0)
                                return;

                            if (result == 100)
                                safe->showAccentPicker();
                            else if (result == 200)
                                safe->launchBackgroundImageChooser();
                            else if (result == 201)
                                safe->clearBackgroundImage();
                            else if (result == 202)
                                safe->applyAutoColorFromImage();
                            else if (result >= 1 && result <= Theme::numPresets)
                                safe->selectThemePreset (result - 1);
                        });
}

void BackVerbAudioProcessorEditor::showAccentPicker()
{
    auto picker = std::make_unique<AccentPicker> (
        laf.getTheme().accent, laf.getTheme(),
        [safe = juce::Component::SafePointer<BackVerbAudioProcessorEditor> (this)] (juce::Colour c)
        {
            if (safe != nullptr)
                safe->setCustomAccent (c);
        });

    juce::CallOutBox::launchAsynchronously (std::move (picker), paletteButton.getBounds(), this);
}

// Cambios del estado (p. ej. el DAW recarga el proyecto): reaplicar el tema, imagen y blur en el hilo de mensajes
void BackVerbAudioProcessorEditor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == apvts.state
        && (property == themeIndexId || property == customAccentId || property == bgImagePathId || property == panelBlurId))
    {
        triggerAsyncUpdate();
    }
}

void BackVerbAudioProcessorEditor::valueTreeRedirected (juce::ValueTree&)
{
    triggerAsyncUpdate();
}

void BackVerbAudioProcessorEditor::handleAsyncUpdate()
{
    applyTheme (computeTheme());

    const float stateBlur = juce::jlimit (0.0f, 100.0f, (float) apvts.state.getProperty (panelBlurId, 0.0f));
    const bool blurChanged = ! juce::approximatelyEqual (stateBlur, panelBlur);
    panelBlur = stateBlur;

    const auto path = apvts.state.getProperty (bgImagePathId, juce::String()).toString();
    if (path.isEmpty())
    {
        if (backgroundImage.isValid())
        {
            backgroundImage = {};
            blurredBackgroundImage = {};
            laf.setHasBackgroundImage (false);
            sendLookAndFeelChange();
            repaint();
        }
    }
    else
    {
        const juce::File f (path);
        if (f.existsAsFile())
        {
            loadBackgroundImage (f, false);
        }
        else if (blurChanged)
        {
            rebuildBlurredBackground();
            repaint();
        }
    }

    if (blurChanged && backgroundImage.isValid())
    {
        rebuildBlurredBackground();
        repaint();
    }
}

//==============================================================================
// DragWavButton: barra compacta de estudio (82 px ancho, esquinas 4 px, borde fino 1.2 px)
//==============================================================================
void DragWavButton::paint (juce::Graphics& g)
{
    const auto& th = themeOf (*this);

    auto r = getLocalBounds().toFloat().reduced (0.8f);
    const float sc = (float) getHeight() / 21.0f;
    const float corner = 4.0f;
    const bool active = isEnabled() && (isMouseOver() || dragStarted);

    g.setColour (active ? th.raised.brighter (0.14f) : th.raised.withAlpha (0.82f));
    g.fillRoundedRectangle (r, corner);
    g.setColour (isEnabled() ? (active ? th.accent : th.accent.withAlpha (0.75f)) : th.border.brighter (0.15f));
    g.drawRoundedRectangle (r.reduced (0.4f), corner, 1.2f);

    // asa de arrastre vectorial (2 x 3 puntos finos)
    const float dotR = 1.05f * sc;
    const float gx = r.getX() + 6.0f * sc;
    const float gy = r.getCentreY();
    g.setColour (isEnabled() ? th.accent : th.textDim);
    for (int col = 0; col < 2; ++col)
        for (int row = -1; row <= 1; ++row)
            g.fillEllipse (gx + (float) col * 3.2f * sc - dotR,
                           gy + (float) row * 3.2f * sc - dotR, dotR * 2.0f, dotR * 2.0f);

    g.setColour (th.text);
    g.setFont (Fonts::ui (10.5f * sc, true, 0.06f));
    g.drawText ("DRAG WAV", r.withTrimmedLeft (10.5f * sc), juce::Justification::centred, false);
}

void DragWavButton::mouseDown (const juce::MouseEvent&)
{
    dragStarted = false;
}

void DragWavButton::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || ! isEnabled() || e.getDistanceFromDragStart() < 6 || ! renderFile)
        return;

    dragStarted = true;

    // Render offline al soltar el arrastre: limpio si effectOn=OFF o procesado completo si effectOn=ON
    const auto file = renderFile();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);

    repaint();
}

//==============================================================================
// Sample (v2.0 / v4.0): FULL, REC, LOAD, PLAY y sincronización de la UI
//==============================================================================
void BackVerbAudioProcessorEditor::refreshSampleDisplay()
{
    std::vector<float> mins, maxs;

    if (processorRef.hasSample() && processorRef.computePeaks (mins, maxs, 4096))
    {
        display.setPeaks (std::move (mins), std::move (maxs));
        display.setTrim (processorRef.getTrimStart(), processorRef.getTrimEnd());
        display.setSampleSeconds (processorRef.getSampleSeconds());
    }
    else
    {
        display.clearPeaks();
    }
}

void BackVerbAudioProcessorEditor::toggleRecording()
{
    if (processorRef.isRecording())
    {
        processorRef.stopRecording();
        wasRecording = false;
        refreshSampleDisplay();
    }
    else if (processorRef.startRecording())
    {
        wasRecording = true;
        display.clearPeaks();
    }
}

void BackVerbAudioProcessorEditor::togglePreview()
{
    if (processorRef.isPreviewing())
        processorRef.stopPreview();
    else
        processorRef.startPreview();
}

void BackVerbAudioProcessorEditor::launchFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load audio sample", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.flac");

    juce::Component::SafePointer<BackVerbAudioProcessorEditor> safe (this);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (safe != nullptr && file.existsAsFile())
                                      safe->loadSampleFile (file);
                              });
}

void BackVerbAudioProcessorEditor::loadSampleFile (const juce::File& file)
{
    juce::String error;
    wasRecording = false;

    if (processorRef.loadSampleFromFile (file, error))
        refreshSampleDisplay();
    else
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "BackVerb", error);
}

void BackVerbAudioProcessorEditor::timerCallback()
{
    const bool rec = processorRef.isRecording();

    // El buffer se llenó (30 s): el audio paró la captura; cerramos la sesión aquí
    if (wasRecording && ! rec)
    {
        processorRef.stopRecording();
        refreshSampleDisplay();
    }
    wasRecording = rec;

    const bool hasSample  = processorRef.hasSample();
    const bool previewing = processorRef.isPreviewing();
    const bool zoomed     = hasSample && ! rec && display.isZoomed();

    // Sincronización directa con APVTS para que la vista previa del modo STUTTER responda siempre al instante
    if (auto* pMode = apvts.getRawParameterValue (BackVerb::ParamID::mode))
        display.setMode (juce::jlimit (0, 1, juce::roundToInt (pMode->load())));
    if (auto* pRate = apvts.getRawParameterValue (BackVerb::ParamID::stutterRate))
        display.setStutterRate (juce::jlimit (0, 2, juce::roundToInt (pRate->load())));
    if (auto* pReps = apvts.getRawParameterValue (BackVerb::ParamID::stutterRepeats))
        display.setStutterRepeats (juce::jlimit (0, 3, juce::roundToInt (pReps->load())));

    display.setRecording (rec, processorRef.getRecordedSeconds());
    display.setPlayhead (previewing ? processorRef.getPreviewProgress() : -1.0f);

    if (isTempoSynced)
        updateTempoDisplay();

    fullButton.setEnabled (zoomed);
    fullButton.setAlpha (zoomed ? 1.0f : 0.38f);

    recButton.setToggleState (rec, juce::dontSendNotification);
    playButton.setToggleState (previewing, juce::dontSendNotification);
    playButton.setButtonText (previewing ? "STOP" : "PLAY");

    loadButton.setEnabled (! rec);
    playButton.setEnabled (hasSample && ! rec);
    dragButton.setEnabled (hasSample && ! rec);

    loadButton.setAlpha (rec ? 0.4f : 1.0f);
    playButton.setAlpha (hasSample && ! rec ? 1.0f : 0.4f);
    dragButton.setAlpha (hasSample && ! rec ? 1.0f : 0.4f);
}
