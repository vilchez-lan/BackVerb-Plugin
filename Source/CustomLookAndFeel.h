#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace BackVerbUI
{
    //==============================================================================
    struct Theme
    {
        juce::Colour background, panel, displayBg, border, accent, raised, track, led,
                     text, textDim, textOnAccent, bypassLed, recordColour;

        static constexpr int numPresets = 5;

        static const char* presetName (int index)
        {
            static constexpr const char* names[numPresets] =
                { "Street Lime", "BackVerb Purple", "Cyber Cyan", "Analog Amber", "Studio Crimson" };
            return names[juce::jlimit (0, numPresets - 1, index)];
        }

        // Texto sobre el acento: oscuro si el acento es claro, claro si es oscuro
        static juce::Colour contrastOn (juce::Colour accentColour, juce::Colour dark, juce::Colour light)
        {
            return accentColour.getPerceivedBrightness() > 0.55f ? dark : light;
        }

        static Theme make (juce::uint32 bg, juce::uint32 panelC, juce::uint32 display, juce::uint32 borderC,
                           juce::uint32 accentC, juce::uint32 raisedC, juce::uint32 trackC, juce::uint32 ledC,
                           juce::uint32 textC, juce::uint32 bypassLedC = 0xffF59E0B)
        {
            Theme t;
            t.background   = juce::Colour (bg);
            t.panel        = juce::Colour (panelC);
            t.displayBg    = juce::Colour (display);
            t.border       = juce::Colour (borderC);
            t.accent       = juce::Colour (accentC);
            t.raised       = juce::Colour (raisedC);
            t.track        = juce::Colour (trackC);
            t.led          = juce::Colour (ledC);
            t.text         = juce::Colour (textC);
            t.bypassLed    = juce::Colour (bypassLedC);
            t.recordColour = juce::Colour (0xffEF4444);   // REC activo (rojo)
            t.textDim      = t.text.withAlpha (0.72f);
            t.textOnAccent = contrastOn (t.accent, t.background, t.text);
            return t;
        }

        static Theme preset (int index)
        {
            switch (juce::jlimit (0, numPresets - 1, index))
            {
                case 1:  // BackVerb Purple
                    return make (0xff110A1C, 0xff1B102E, 0xff0D0D0D, 0xff5B3394, 0xffC084FC,
                                 0xff241540, 0xff2E1D4D, 0xff4B3570, 0xffE9E1F5);
                case 2:  // Cyber Cyan
                    return make (0xff0B1418, 0xff111E25, 0xff0D0D0D, 0xff1E3A45, 0xff22D3EE,
                                 0xff182A33, 0xff1E3A45, 0xff35505C, 0xffD6EEF2);
                case 3:  // Analog Amber
                    return make (0xff16120C, 0xff211B12, 0xff0D0D0D, 0xff3A2F1E, 0xffFFB020,
                                 0xff2A2217, 0xff3A2F1E, 0xff54452B, 0xffEDE3CF, 0xffEF4444);
                case 4:  // Studio Crimson
                    return make (0xff1A1112, 0xff25181A, 0xff0D0D0D, 0xff3F2629, 0xffF0294B,
                                 0xff2F1E21, 0xff3F2629, 0xff58373B, 0xffEBDDDD);
                default: // Street Lime (por defecto)
                    return make (0xff191919, 0xff242424, 0xff0D0D0D, 0xff333333, 0xffBDFB04,
                                 0xff2D2D2D, 0xff333333, 0xff4A4A4A, 0xffDFDED7);
            }
        }

        Theme withAccent (juce::Colour newAccent) const
        {
            auto t = *this;
            t.accent = newAccent.withAlpha (1.0f);
            t.textOnAccent = contrastOn (t.accent, t.background, t.text);
            return t;
        }

        // Mismas superficies/texto (solo puede variar el acento)
        bool sameSurfaces (const Theme& o) const
        {
            return background == o.background && panel == o.panel && displayBg == o.displayBg
                && border == o.border && raised == o.raised && track == o.track && led == o.led
                && text == o.text && bypassLed == o.bypassLed;
        }

        bool operator== (const Theme& o) const
        {
            return sameSurfaces (o) && accent == o.accent;
        }

        bool operator!= (const Theme& o) const { return ! (*this == o); }
    };

    //==============================================================================
    namespace Fonts
    {
        inline const juce::String& uiTypeface()
        {
            static const juce::String name = []
            {
                const auto names = juce::Font::findAllTypefaceNames();
                if (names.contains ("Bahnschrift"))
                    return juce::String ("Bahnschrift");
                if (names.contains ("Segoe UI"))
                    return juce::String ("Segoe UI");
                return juce::Font::getDefaultSansSerifFontName();
            }();
            return name;
        }

        inline const juce::String& monoTypeface()
        {
            static const juce::String name = []
            {
                const auto names = juce::Font::findAllTypefaceNames();
                if (names.contains ("Cascadia Code"))
                    return juce::String ("Cascadia Code");
                if (names.contains ("Consolas"))
                    return juce::String ("Consolas");
                return juce::Font::getDefaultMonospacedFontName();
            }();
            return name;
        }

        inline juce::Font ui (float height, bool bold = false, float kerning = 0.08f)
        {
            return juce::Font (juce::FontOptions (uiTypeface(),
                                                  height,
                                                  bold ? juce::Font::bold : juce::Font::plain)
                                   .withKerningFactor (kerning));
        }

        // Monoespaciada estilizada y ligera para cifras tabulares precisas (sin negrita excesiva)
        inline juce::Font mono (float height, bool /*bold*/ = false, float kerning = 0.02f)
        {
            return juce::Font (juce::FontOptions (monoTypeface(),
                                                  height * 0.90f,
                                                  juce::Font::plain)
                                   .withKerningFactor (kerning));
        }
    }

    // Dibuja texto con acabado editorial de estudio: sombra sólida nítida (+1.5 px a 0.85f)
    // + micro-contorno sutil (0.75 px a 0.55f) y texto blanco puro (#FFFFFF) encima.
    inline void drawBrutalistText (juce::Graphics& g,
                                   const juce::String& text,
                                   juce::Rectangle<float> bounds,
                                   const juce::Font& font,
                                   juce::Colour textColour,
                                   juce::Justification justification,
                                   bool withBlackStroke,
                                   float scale = 1.0f)
    {
        g.setFont (font);

        if (withBlackStroke)
        {
            const float sh = 1.5f * scale;
            const float o  = 0.75f * scale;

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.drawText (text, bounds.translated (sh, sh), justification, false);

            static constexpr float dx[4] = { -1.0f,  1.0f,  0.0f,  0.0f };
            static constexpr float dy[4] = {  0.0f,  0.0f, -1.0f,  1.0f };

            g.setColour (juce::Colours::black.withAlpha (0.55f));
            for (int i = 0; i < 4; ++i)
                g.drawText (text, bounds.translated (dx[i] * o, dy[i] * o), justification, false);

            g.setColour (juce::Colours::white);
            g.drawText (text, bounds, justification, false);
            return;
        }

        g.setColour (textColour);
        g.drawText (text, bounds, justification, false);
    }

    //==============================================================================
    class CustomLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        CustomLookAndFeel()
        {
            setTheme (Theme::preset (0));   // Street Lime por defecto
        }

        void setTheme (const Theme& newTheme)
        {
            theme = newTheme;
            applyThemeColours();
        }

        const Theme& getTheme() const noexcept { return theme; }

        void setHasBackgroundImage (bool hasImg) noexcept { bgImageActive = hasImg; }
        bool hasBackgroundImage() const noexcept { return bgImageActive; }

        void applyThemeColours()
        {
            setColour (juce::ResizableWindow::backgroundColourId, theme.background);

            setColour (juce::Slider::textBoxTextColourId,       theme.text);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxHighlightColourId,  theme.accent.withAlpha (0.35f));
            setColour (juce::Slider::backgroundColourId,        theme.raised);
            setColour (juce::Slider::trackColourId,             theme.accent.withAlpha (0.55f));
            setColour (juce::Slider::thumbColourId,             theme.accent);

            setColour (juce::TextEditor::backgroundColourId,     theme.displayBg);
            setColour (juce::TextEditor::textColourId,           theme.text);
            setColour (juce::TextEditor::outlineColourId,        theme.accent);
            setColour (juce::TextEditor::focusedOutlineColourId, theme.accent);

            setColour (juce::ComboBox::textColourId,    theme.text);
            setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);

            setColour (juce::PopupMenu::backgroundColourId,            theme.panel);
            setColour (juce::PopupMenu::textColourId,                  theme.text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
            setColour (juce::PopupMenu::highlightedTextColourId,       theme.textOnAccent);

            setColour (juce::ColourSelector::backgroundColourId, theme.panel);
            setColour (juce::ColourSelector::labelTextColourId,  theme.text);
        }

        //----------------------------------------------------------------------
        // Panel Neo-Brutalista / Cómic Urbano:
        // - Con imagen de fondo: tinte ultratransparente (0.06f), sombra dura exterior (+4 px, alpha 0.85f)
        //   recortada para no manchar el interior transparente, y borde negro nítido de 2.2 px.
        // - Sin imagen de fondo: panel opaco del tema, sombra negra dura (+4 px) y borde negro de 2.0 px.
        void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float scale) const
        {
            const float corner = 10.0f * scale;
            const float shadowOff = 4.0f * scale;

            if (bgImageActive)
            {
                // Sombra sólida dura (+4 px en X/Y) dibujada únicamente fuera del panel transparente
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    juce::Path shadowClip;
                    shadowClip.addRoundedRectangle (r.translated (shadowOff, shadowOff), corner);
                    g.reduceClipRegion (shadowClip, juce::AffineTransform());

                    juce::Path cutout;
                    cutout.setUsingNonZeroWinding (false);
                    cutout.addRectangle (r.translated (shadowOff, shadowOff).expanded (4.0f));
                    cutout.addRoundedRectangle (r, corner);

                    g.setColour (juce::Colours::black.withAlpha (0.85f));
                    g.fillPath (cutout);
                }

                // Tinte ultratransparente para que la ilustración de fondo luzca íntegra
                g.setColour (juce::Colours::black.withAlpha (0.06f));
                g.fillRoundedRectangle (r, corner);

                g.setColour (juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.5f), corner, 2.2f);
                return;
            }

            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (shadowOff, shadowOff), corner);

            g.setColour (theme.panel);
            g.fillRoundedRectangle (r, corner);

            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r.reduced (0.5f), corner, 2.0f);
        }

        //----------------------------------------------------------------------
        // Perilla rotatoria:
        // - Anillo exterior negro nítido (2.0f px en #000000) rodeando el arco de progreso
        // - Canal oscuro de contraste detrás del arco para que el color elegido resalte al máximo
        // - Cuerpo metálico oscuro con borde negro nítido de 2.0f px e indicador en color de acento
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPos, float startAngle, float endAngle,
                               juce::Slider& slider) override
        {
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
            const float d = juce::jmin (bounds.getWidth(), bounds.getHeight());
            if (d <= 8.0f)
                return;

            const auto centre = bounds.getCentre();
            const float r = d * 0.5f;
            const float outerR = r - 1.5f;
            const float stroke = juce::jmax (3.2f, r * 0.145f);
            const float arcR = outerR - 2.2f - stroke * 0.5f;
            const float angle = startAngle + sliderPos * (endAngle - startAngle);
            const bool active = slider.isMouseOverOrDragging();

            // Fondo oscuro circular del dial cuando hay skin para aislar el arco de progreso
            if (bgImageActive)
            {
                g.setColour (juce::Colour (0xff0F0F12).withAlpha (0.78f));
                g.fillEllipse (centre.x - outerR, centre.y - outerR, outerR * 2.0f, outerR * 2.0f);
            }

            // Pista del arco (oscura y nítida)
            juce::Path track;
            track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (bgImageActive ? juce::Colour (0xff1E1E22) : theme.track);
            g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Arco de progreso en color de acento a máxima intensidad
            if (sliderPos > 0.001f)
            {
                juce::Path value;
                value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);

                g.setColour (theme.accent.withAlpha (active ? 0.38f : 0.26f));
                g.strokePath (value, juce::PathStrokeType (stroke * 2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (theme.accent.withAlpha (1.0f));
                g.strokePath (value, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // Anillo exterior negro nítido (2.0 px en #000000) rodeando el arco de progreso
            g.setColour (juce::Colours::black);
            g.drawEllipse (centre.x - outerR, centre.y - outerR, outerR * 2.0f, outerR * 2.0f, 2.0f);

            // Sombra dura + cuerpo metálico oscuro de la perilla
            const float bodyR = arcR - stroke * 1.15f;
            g.setColour (juce::Colours::black);
            g.fillEllipse (centre.x - bodyR + 2.0f, centre.y - bodyR + 2.0f, bodyR * 2.0f, bodyR * 2.0f);

            const auto bodyTop = bgImageActive ? juce::Colour (0xff2B2B30) : theme.panel.brighter (0.15f);
            const auto bodyBot = bgImageActive ? juce::Colour (0xff111114) : theme.panel.darker (0.25f);
            juce::ColourGradient body (bodyTop, centre.x, centre.y - bodyR,
                                       bodyBot, centre.x, centre.y + bodyR, false);
            g.setGradientFill (body);
            g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

            // Contorno negro nítido (2.0 px) alrededor del cuerpo metálico oscuro
            g.setColour (juce::Colours::black);
            g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 2.0f);

            if (active)
            {
                g.setColour (theme.accent.withAlpha (0.85f));
                g.drawEllipse (centre.x - bodyR + 1.5f, centre.y - bodyR + 1.5f, (bodyR - 1.5f) * 2.0f, (bodyR - 1.5f) * 2.0f, 1.2f);
            }

            const float w = juce::jmax (2.6f, bodyR * 0.12f);
            juce::Path indicator;
            indicator.addRoundedRectangle (-w * 0.5f, -bodyR * 0.80f, w, bodyR * 0.50f, w * 0.5f);
            g.setColour (theme.accent.withAlpha (1.0f));
            g.fillPath (indicator, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));

            const float dot = juce::jmax (2.0f, bodyR * 0.09f);
            g.setColour (theme.textDim.withAlpha (0.85f));
            g.fillEllipse (centre.x - dot, centre.y - dot, dot * 2.0f, dot * 2.0f);
        }

        juce::Label* createSliderTextBox (juce::Slider& slider) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (slider);
            l->setJustificationType (juce::Justification::centred);
            l->setFont (Fonts::mono (14.0f, false));
            l->getProperties().set ("comicOutline", true);
            return l;
        }

        void drawLabel (juce::Graphics& g, juce::Label& label) override
        {
            if (bgImageActive && ! label.isBeingEdited() && label.getProperties().contains ("comicOutline"))
            {
                const auto b = label.getLocalBounds().toFloat();
                const auto textArea = getLabelBorderSize (label).subtractedFrom (label.getLocalBounds()).toFloat();
                const float scale = juce::jmax (0.85f, b.getHeight() / 18.0f);

                drawBrutalistText (g,
                                   label.getText(),
                                   textArea,
                                   getLabelFont (label),
                                   juce::Colours::white,
                                   label.getJustificationType(),
                                   true,
                                   scale);
                return;
            }

            LookAndFeel_V4::drawLabel (g, label);
        }

        //----------------------------------------------------------------------
        // Deslizador lineal compacto (ej. Panel Blur en el menú de personalización)
        void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                               juce::Slider::SliderStyle style, juce::Slider& slider) override
        {
            if (style != juce::Slider::LinearHorizontal)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
                return;
            }

            const float trackH = 6.0f;
            const float cy = (float) y + (float) height * 0.5f;
            const auto trackR = juce::Rectangle<float> ((float) x + 4.0f, cy - trackH * 0.5f,
                                                        juce::jmax (8.0f, (float) width - 8.0f), trackH);

            g.setColour (theme.displayBg);
            g.fillRoundedRectangle (trackR, trackH * 0.5f);

            const float fillW = juce::jlimit (0.0f, trackR.getWidth(), sliderPos - trackR.getX());
            if (fillW > 0.5f)
            {
                g.setColour (theme.accent);
                g.fillRoundedRectangle (trackR.withWidth (fillW), trackH * 0.5f);
            }

            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (trackR, trackH * 0.5f, 1.2f);

            const float thumbD = slider.isMouseOverOrDragging() ? 13.0f : 11.0f;
            const float tx = juce::jlimit (trackR.getX(), trackR.getRight(), sliderPos);
            const auto thumbR = juce::Rectangle<float> (thumbD, thumbD).withCentre ({ tx, cy });

            g.setColour (juce::Colours::black);
            g.fillEllipse (thumbR.translated (1.2f, 1.2f));
            g.setColour (theme.accent);
            g.fillEllipse (thumbR);
            g.setColour (juce::Colours::black);
            g.drawEllipse (thumbR, 1.5f);
        }

        //----------------------------------------------------------------------
        // Botones de barra de herramientas (4 px), botones de cabecera (compact),
        // y pastillas de tiempo TRANSITION / TREMOLO (con estética cómic cuando hay skin)
        void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                   bool highlighted, bool down) override
        {
            const bool isToolbar = button.getProperties().contains ("toolbar");
            const bool isCompact = button.getProperties().contains ("compact");
            const auto onColour  = button.getProperties().contains ("record") ? theme.recordColour : theme.accent;

            if (isToolbar)
            {
                auto r = button.getLocalBounds().toFloat().reduced (0.8f);
                const float corner = 4.0f;
                const bool on = button.getToggleState();

                if (on)
                {
                    g.setColour (onColour.withAlpha (0.90f));
                    g.fillRoundedRectangle (r, corner);
                    g.setColour (onColour);
                    g.drawRoundedRectangle (r.reduced (0.4f), corner, 1.2f);
                }
                else
                {
                    const auto baseFill = theme.raised.withAlpha (0.82f);
                    g.setColour (down ? baseFill.brighter (0.20f)
                                      : (highlighted ? baseFill.brighter (0.14f) : baseFill));
                    g.fillRoundedRectangle (r, corner);

                    g.setColour (highlighted ? theme.accent.withAlpha (0.85f) : theme.border.brighter (0.18f));
                    g.drawRoundedRectangle (r.reduced (0.4f), corner, 1.2f);
                }
                return;
            }

            auto r = button.getLocalBounds().toFloat().reduced (isCompact ? 1.0f : 1.5f);
            const float corner = isCompact ? 5.0f : r.getHeight() * 0.44f;
            const bool isComicToggle = ! isToolbar && bgImageActive
                                       && (! isCompact || button.getProperties().contains ("syncToggle"));

            // Pastillas TRANSITION / TREMOLO / SYNC con imagen de fondo:
            // - Activo: negro sólido (#0D0D0D), borde negro 2.0 px y texto brillante en acento
            // - Inactivo: blanco limpio (#F4F4F4, alpha 0.88f), borde negro 2.0 px y texto #111111
            if (isComicToggle)
            {
                const float sh = isCompact ? 2.0f : 2.5f;
                g.setColour (juce::Colours::black.withAlpha (0.88f));
                g.fillRoundedRectangle (r.translated (sh, sh), corner);

                if (button.getToggleState())
                {
                    const auto activeFill = down ? juce::Colour (0xff1A1A1A)
                                                 : (highlighted ? juce::Colour (0xff151515) : juce::Colour (0xff0D0D0D));
                    g.setColour (activeFill);
                }
                else
                {
                    const auto lightFill = down ? juce::Colour (0xffE0E0E0).withAlpha (0.90f)
                                                : (highlighted ? juce::Colours::white.withAlpha (0.95f)
                                                               : juce::Colour (0xffF4F4F4).withAlpha (0.88f));
                    g.setColour (lightFill);
                }
                g.fillRoundedRectangle (r, corner);

                g.setColour (juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.4f), corner, 2.0f);
                return;
            }

            const float sh = isCompact ? (bgImageActive ? 2.0f : 1.2f) : 1.8f;
            const float bw = (isCompact && bgImageActive) ? 1.8f : 1.2f;

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillRoundedRectangle (r.translated (sh, sh), corner);

            if (button.getToggleState())
            {
                g.setColour (down ? onColour.darker (0.08f) : onColour);
                g.fillRoundedRectangle (r, corner);
                g.setColour (highlighted && ! bgImageActive ? juce::Colours::white.withAlpha (0.65f) : juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.4f), corner, bw);
            }
            else
            {
                g.setColour (down ? theme.raised.brighter (0.18f)
                                  : (highlighted ? theme.raised.brighter (0.12f) : theme.raised.withAlpha (0.94f)));
                g.fillRoundedRectangle (r, corner);
                g.setColour (highlighted && ! bgImageActive ? theme.accent.withAlpha (0.85f) : juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.4f), corner, bw);
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool highlighted, bool) override
        {
            const bool isToolbar     = button.getProperties().contains ("toolbar");
            const bool isCompact     = button.getProperties().contains ("compact");
            const bool isComicToggle = ! isToolbar && bgImageActive
                                       && (! isCompact || button.getProperties().contains ("syncToggle"));
            const auto onColour      = button.getProperties().contains ("record") ? theme.recordColour : theme.accent;
            const bool on            = button.getToggleState();

            juce::Colour textCol;
            if (isComicToggle)
            {
                const juce::Colour darkInk (0xff111111);
                if (on)
                {
                    textCol = onColour.getPerceivedBrightness() < 0.25f
                                  ? juce::Colours::white
                                  : onColour.withAlpha (1.0f);
                }
                else
                {
                    textCol = darkInk;
                }
            }
            else
            {
                textCol = on ? Theme::contrastOn (onColour, theme.background, theme.text)
                             : (highlighted ? theme.text.brighter (0.15f) : theme.text);
            }

            if (isToolbar)
            {
                const float h = (float) button.getHeight();
                const float sc = h / 21.0f;
                const auto font = Fonts::ui (10.5f * sc, true, 0.07f);
                g.setFont (font);

                auto bounds = button.getLocalBounds().toFloat();

                if (button.getProperties().contains ("record"))
                {
                    const float dotD = 5.5f * sc;
                    const float cx = bounds.getX() + 9.0f * sc;
                    const float cy = bounds.getCentreY();
                    g.setColour (on ? textCol : theme.recordColour);
                    g.fillEllipse (cx - dotD * 0.5f, cy - dotD * 0.5f, dotD, dotD);

                    g.setColour (textCol);
                    g.drawFittedText (button.getButtonText(),
                                      bounds.withTrimmedLeft (11.0f * sc).toNearestInt(),
                                      juce::Justification::centred, 1);
                    return;
                }

                if (button.getProperties().contains ("playIcon"))
                {
                    const float cy = bounds.getCentreY();
                    const float ix = bounds.getX() + 7.5f * sc;
                    const float s = 3.0f * sc;

                    g.setColour (on ? textCol : theme.accent);
                    if (on)
                    {
                        g.fillRoundedRectangle (ix - s * 0.8f, cy - s * 0.8f, s * 1.6f, s * 1.6f, 1.0f);
                    }
                    else
                    {
                        juce::Path tri;
                        tri.startNewSubPath (ix - s * 0.6f, cy - s);
                        tri.lineTo (ix + s * 1.1f, cy);
                        tri.lineTo (ix - s * 0.6f, cy + s);
                        tri.closeSubPath();
                        g.fillPath (tri);
                    }

                    g.setColour (textCol);
                    g.drawFittedText (button.getButtonText(),
                                      bounds.withTrimmedLeft (10.5f * sc).toNearestInt(),
                                      juce::Justification::centred, 1);
                    return;
                }

                g.setColour (textCol);
                g.drawFittedText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
                return;
            }

            const float fontH = isCompact ? ((float) button.getHeight() * 0.41f)
                                          : ((float) button.getHeight() * 0.43f);
            g.setFont (Fonts::ui (fontH, true, 0.08f));
            g.setColour (textCol);
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
        }

        //----------------------------------------------------------------------
        // Bypass: pastilla compacta con LED ámbar cuando está activo
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                               bool highlighted, bool /*down*/) override
        {
            auto r = button.getLocalBounds().toFloat().reduced (1.0f);
            const float h = r.getHeight();
            const bool bypassed = button.getToggleState();
            const float sh = bgImageActive ? 2.0f : 1.4f;
            const float bw = bgImageActive ? 1.8f : 1.2f;

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillRoundedRectangle (r.translated (sh, sh), h * 0.5f);

            g.setColour (highlighted ? theme.raised.brighter (0.12f) : theme.raised.withAlpha (0.94f));
            g.fillRoundedRectangle (r, h * 0.5f);
            g.setColour (bypassed ? theme.bypassLed : (highlighted && ! bgImageActive ? theme.accent.withAlpha (0.85f) : juce::Colours::black));
            g.drawRoundedRectangle (r.reduced (0.4f), h * 0.5f, bw);

            auto led = juce::Rectangle<float> (h * 0.25f, h * 0.25f)
                           .withCentre ({ r.getX() + h * 0.42f, r.getCentreY() });
            if (bypassed)
            {
                g.setColour (theme.bypassLed.withAlpha (0.35f));
                g.fillEllipse (led.expanded (2.5f));
                g.setColour (theme.bypassLed);
            }
            else
            {
                g.setColour (theme.led);
            }
            g.fillEllipse (led);

            g.setColour (bypassed ? theme.text : (highlighted ? theme.text : theme.textDim));
            g.setFont (Fonts::ui (h * 0.37f, true, 0.08f));
            g.drawFittedText (button.getButtonText(),
                              r.withTrimmedLeft (h * 0.68f).reduced (2.0f, 0.0f).toNearestInt(),
                              juce::Justification::centred, 1);
        }

        //----------------------------------------------------------------------
        // ComboBox de presets
        void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                           int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f);
            const float corner = 5.0f;
            const bool lit = isButtonDown || box.isMouseOver (true) || box.hasKeyboardFocus (true);
            const float sh = bgImageActive ? 2.0f : 1.4f;
            const float bw = bgImageActive ? 1.8f : 1.2f;

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.fillRoundedRectangle (r.translated (sh, sh), corner);

            g.setColour (lit ? theme.raised.brighter (0.10f) : theme.raised.withAlpha (0.94f));
            g.fillRoundedRectangle (r, corner);
            g.setColour (lit && ! bgImageActive ? theme.accent.withAlpha (0.85f) : juce::Colours::black);
            g.drawRoundedRectangle (r, corner, bw);

            const float cx = (float) width - (float) height * 0.50f;
            const float cy = (float) height * 0.5f;
            const float a = (float) height * 0.11f;
            juce::Path arrow;
            arrow.startNewSubPath (cx - a * 1.4f, cy - a * 0.6f);
            arrow.lineTo (cx, cy + a * 0.8f);
            arrow.lineTo (cx + a * 1.4f, cy - a * 0.6f);
            g.setColour (theme.accent);
            g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return Fonts::ui ((float) box.getHeight() * 0.42f, true);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            const int h = box.getHeight();
            label.setBounds (juce::roundToInt ((float) h * 0.30f), 1,
                             box.getWidth() - juce::roundToInt ((float) h * 1.05f), h - 2);
            label.setFont (getComboBoxFont (box));
            label.setJustificationType (juce::Justification::centredLeft);
        }

        juce::Font getPopupMenuFont() override
        {
            return Fonts::ui (14.5f, false);
        }

        //----------------------------------------------------------------------
        // CallOutBox (selector de color) con el estilo del tema
        void drawCallOutBoxBackground (juce::CallOutBox& box, juce::Graphics& g,
                                       const juce::Path& path, juce::Image& cachedImage) override
        {
            if (cachedImage.isNull())
            {
                cachedImage = juce::Image (juce::Image::ARGB, box.getWidth(), box.getHeight(), true);
                juce::Graphics g2 (cachedImage);
                juce::DropShadow (juce::Colours::black.withAlpha (0.85f), 8, { 3, 3 }).drawForPath (g2, path);
            }

            g.setColour (juce::Colours::black);
            g.drawImageAt (cachedImage, 0, 0);

            g.setColour (theme.panel);
            g.fillPath (path);
            g.setColour (juce::Colours::black);
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }

    private:
        Theme theme;
        bool bgImageActive = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CustomLookAndFeel)
    };

    // Tema activo visto desde cualquier componente (fallback: Street Lime)
    inline const Theme& themeOf (juce::Component& c)
    {
        if (auto* l = dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel()))
            return l->getTheme();

        static const Theme fallback = Theme::preset (0);
        return fallback;
    }

    inline bool hasBgImageOf (juce::Component& c)
    {
        if (auto* l = dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel()))
            return l->hasBackgroundImage();

        return false;
    }
}
