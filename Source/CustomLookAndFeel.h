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
        inline juce::Font ui (float height, bool bold = false)
        {
            return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
        }

        // Monoespaciada: cifras tabulares para lecturas numéricas
        inline juce::Font mono (float height, bool bold = false)
        {
            return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                  height,
                                                  bold ? juce::Font::bold : juce::Font::plain));
        }
    }

    // Dibuja texto con contorno negro duro + sombra desplazada cuando hay skin de fondo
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
            const float o = juce::jmax (1.0f, 1.3f * scale);
            const float sh = juce::jmax (1.5f, 2.0f * scale);
            const auto bInt = bounds.toNearestInt();

            g.setColour (juce::Colours::black);
            g.drawText (text, bInt.translated (juce::roundToInt (sh), juce::roundToInt (sh)), justification, false);

            static constexpr float dx[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };
            static constexpr float dy[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
            for (int i = 0; i < 8; ++i)
            {
                g.drawText (text,
                            bounds.translated (dx[i] * o, dy[i] * o).toNearestInt(),
                            justification, false);
            }
        }

        g.setColour (textColour);
        g.drawText (text, bounds.toNearestInt(), justification, false);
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
        // Panel Neo-Brutalista: sombra dura +4px en X/Y + fondo (translúcido 0.72 con skin) + borde negro 2px
        void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float scale) const
        {
            const float corner = 10.0f * scale;
            const float shadowOff = 4.0f * scale;

            // Sombra dura desplazada (+4px X e Y, estilo cómic urbano)
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (shadowOff, shadowOff), corner);

            // Fondo del panel (semi-translúcido alpha 0.72 cuando hay imagen de fondo)
            g.setColour (bgImageActive ? theme.panel.withAlpha (0.72f) : theme.panel);
            g.fillRoundedRectangle (r, corner);

            // Borde negro nítido de 2.0f px
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r.reduced (0.5f), corner, 2.0f);
        }

        //----------------------------------------------------------------------
        // Perilla rotatoria: arco de progreso neón + cuerpo + borde negro duro + indicador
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
            const float stroke = juce::jmax (3.0f, r * 0.14f);
            const float arcR = r - stroke * 0.5f;
            const float angle = startAngle + sliderPos * (endAngle - startAngle);
            const bool active = slider.isMouseOverOrDragging();

            // pista
            juce::Path track;
            track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (theme.track);
            g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // arco de valor con resplandor
            if (sliderPos > 0.001f)
            {
                juce::Path value;
                value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);

                g.setColour (theme.accent.withAlpha (active ? 0.30f : 0.20f));
                g.strokePath (value, juce::PathStrokeType (stroke * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (theme.accent);
                g.strokePath (value, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // sombra dura neo-brutalista bajo el cuerpo de la perilla
            const float bodyR = arcR - stroke * 1.3f;
            g.setColour (juce::Colours::black);
            g.fillEllipse (centre.x - bodyR + 2.5f, centre.y - bodyR + 2.5f, bodyR * 2.0f, bodyR * 2.0f);

            // cuerpo
            juce::ColourGradient body (theme.panel.brighter (0.15f), centre.x, centre.y - bodyR,
                                       theme.panel.darker (0.25f), centre.x, centre.y + bodyR, false);
            g.setGradientFill (body);
            g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
            g.setColour (active ? theme.accent : juce::Colours::black);
            g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.8f);

            // indicador (línea desde el centro hacia el borde)
            const float w = juce::jmax (2.5f, bodyR * 0.11f);
            juce::Path indicator;
            indicator.addRoundedRectangle (-w * 0.5f, -bodyR * 0.80f, w, bodyR * 0.50f, w * 0.5f);
            g.setColour (theme.accent);
            g.fillPath (indicator, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));

            // punto central
            const float dot = juce::jmax (2.0f, bodyR * 0.09f);
            g.setColour (theme.textDim.withAlpha (0.8f));
            g.fillEllipse (centre.x - dot, centre.y - dot, dot * 2.0f, dot * 2.0f);
        }

        juce::Label* createSliderTextBox (juce::Slider& slider) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (slider);
            l->setJustificationType (juce::Justification::centred);
            l->setFont (Fonts::mono (14.5f, true));
            return l;
        }

        //----------------------------------------------------------------------
        // Pastillas (TextButton) con estética Neo-Brutalista
        void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                   bool highlighted, bool /*down*/) override
        {
            const bool compact = button.getProperties().contains ("compact");
            auto r = button.getLocalBounds().toFloat().reduced (compact ? 1.5f : 2.5f);
            const float corner = r.getHeight() * 0.45f;
            const auto onColour = button.getProperties().contains ("record") ? theme.recordColour : theme.accent;
            const float sh = compact ? 1.5f : 2.5f;

            // sombra dura desplazada
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (sh, sh), corner);

            if (button.getToggleState())
            {
                g.setColour (onColour);
                g.fillRoundedRectangle (r, corner);
                g.setColour (juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.8f);
            }
            else
            {
                g.setColour (highlighted ? theme.raised.brighter (0.12f) : theme.raised);
                g.fillRoundedRectangle (r, corner);
                g.setColour (highlighted ? theme.accent : juce::Colours::black);
                g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.6f);
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool) override
        {
            const bool compact = button.getProperties().contains ("compact");
            const auto onColour = button.getProperties().contains ("record") ? theme.recordColour : theme.accent;

            g.setFont (Fonts::ui ((float) button.getHeight() * (compact ? 0.50f : 0.40f), true));
            g.setColour (button.getToggleState() ? Theme::contrastOn (onColour, theme.background, theme.text)
                                                 : theme.text);
            g.drawFittedText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
        }

        //----------------------------------------------------------------------
        // Bypass: pastilla con LED ámbar cuando está activo + sombra dura
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                               bool highlighted, bool /*down*/) override
        {
            auto r = button.getLocalBounds().toFloat().reduced (1.5f);
            const float h = r.getHeight();
            const bool bypassed = button.getToggleState();

            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (2.0f, 2.0f), h * 0.5f);

            g.setColour (highlighted ? theme.raised.brighter (0.12f) : theme.raised);
            g.fillRoundedRectangle (r, h * 0.5f);
            g.setColour (bypassed ? theme.bypassLed : (highlighted ? theme.accent : juce::Colours::black));
            g.drawRoundedRectangle (r.reduced (0.5f), h * 0.5f, 1.8f);

            auto led = juce::Rectangle<float> (h * 0.28f, h * 0.28f)
                           .withCentre ({ r.getX() + h * 0.48f, r.getCentreY() });
            if (bypassed)
            {
                g.setColour (theme.bypassLed.withAlpha (0.35f));
                g.fillEllipse (led.expanded (3.0f));
                g.setColour (theme.bypassLed);
            }
            else
            {
                g.setColour (theme.led);
            }
            g.fillEllipse (led);

            g.setColour (bypassed ? theme.text : theme.textDim);
            g.setFont (Fonts::mono (h * 0.38f, true));
            g.drawText (button.getButtonText(), r.withTrimmedLeft (h * 0.80f), juce::Justification::centred, false);
        }

        //----------------------------------------------------------------------
        // ComboBox de presets
        void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                           int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.5f);
            const float corner = (float) height * 0.28f;
            const bool lit = isButtonDown || box.isMouseOver (true) || box.hasKeyboardFocus (true);

            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (2.0f, 2.0f), corner);

            g.setColour (theme.raised);
            g.fillRoundedRectangle (r, corner);
            g.setColour (lit ? theme.accent : juce::Colours::black);
            g.drawRoundedRectangle (r, corner, 1.8f);

            const float cx = (float) width - (float) height * 0.55f;
            const float cy = (float) height * 0.5f;
            const float a = (float) height * 0.12f;
            juce::Path arrow;
            arrow.startNewSubPath (cx - a * 1.4f, cy - a * 0.6f);
            arrow.lineTo (cx, cy + a * 0.8f);
            arrow.lineTo (cx + a * 1.4f, cy - a * 0.6f);
            g.setColour (theme.accent);
            g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return Fonts::ui ((float) box.getHeight() * 0.44f, true);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            const int h = box.getHeight();
            label.setBounds (juce::roundToInt ((float) h * 0.35f), 1,
                             box.getWidth() - juce::roundToInt ((float) h * 1.15f), h - 2);
            label.setFont (getComboBoxFont (box));
            label.setJustificationType (juce::Justification::centredLeft);
        }

        juce::Font getPopupMenuFont() override
        {
            return Fonts::ui (15.0f, false);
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
            g.strokePath (path, juce::PathStrokeType (2.0f));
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
