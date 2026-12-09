#pragma once
#include "MetalSkin.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace flheat
{

enum SkinStyle { kSkinMetal = 0, kSkinProTools = 1, kNumSkins = 2 };

class FLStudioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    // =========================================================================
    // Shared dark chrome palette
    // =========================================================================
    static inline const juce::Colour kChassisBg       { 0xff262a2e }; // #262A2E
    static inline const juce::Colour kChassisBorder   { 0xff171a1d }; // #171A1D
    static inline const juce::Colour kChassisBevel    { 0xff363b40 }; // #363B40
    static inline const juce::Colour kRecessedPanel   { 0xff1e2124 }; // #1E2124
    static inline const juce::Colour kRecessedBorder  { 0xff141618 }; // #141618
    static inline const juce::Colour kTextPrimary     { 0xffd4d8dc }; // #D4D8DC
    static inline const juce::Colour kTextHeader      { 0xffe2e6ea }; // #E2E6EA
    static inline const juce::Colour kTextSecondary   { 0xff8c939a }; // #8C939A
    static inline const juce::Colour kAccentOrange    { 0xffff9e2c }; // #FF9E2C (+ Tube/Tape)
    static inline const juce::Colour kAccentCyan      { 0xff42a5f5 }; // #42A5F5 (- Transistor)
    static inline const juce::Colour kButtonOff       { 0xff34393e }; // #34393E

    // =========================================================================
    // SKIN 1: Pro Tools Classic HEAT 1:1 Palette (from reference screenshot)
    // =========================================================================
    static inline const juce::Colour kPTOuterFrame    { 0xff6e7072 };
    static inline const juce::Colour kPTDarkBody      { 0xff37393b };
    static inline const juce::Colour kPTBodyBorder    { 0xff1f2123 };
    static inline const juce::Colour kPTInnerCard     { 0xff5a5c5e };
    static inline const juce::Colour kPTInnerBorder   { 0xff2c2e30 };
    static inline const juce::Colour kPTInnerHi       { 0xff707275 };
    static inline const juce::Colour kPTTitleText     { 0xffd6d8da };
    static inline const juce::Colour kPTLabelText     { 0xffd0d2d4 };
    static inline const juce::Colour kPTOmitirTextOff { 0xff888a8c };
    static inline const juce::Colour kPTOmitirTextOn  { 0xff232527 };
    static inline const juce::Colour kPTGreenLED      { 0xff82b83a };
    static inline const juce::Colour kPTAmberBypass   { 0xffe5a024 };

    FLStudioLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, kTextPrimary);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TooltipWindow::backgroundColourId, kRecessedPanel);
        setColour (juce::TooltipWindow::textColourId, kTextHeader);
        setColour (juce::TooltipWindow::outlineColourId, kAccentOrange.withAlpha (0.6f));
        setColour (juce::PopupMenu::backgroundColourId, kRecessedPanel);
        setColour (juce::PopupMenu::textColourId, kTextHeader);
        setColour (juce::PopupMenu::headerTextColourId, kAccentOrange);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, kAccentOrange.withAlpha (0.28f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    }

    void setSkinStyle (int styleIndex) noexcept
    {
        skinStyle = juce::jlimit (0, static_cast<int> (kNumSkins) - 1, styleIndex);
    }

    int getSkinStyle() const noexcept
    {
        return skinStyle;
    }

    static juce::Font getFLFont (float heightPx, bool bold = false)
    {
        juce::FontOptions opts (juce::Font::getDefaultSansSerifFontName(),
                                std::max (4.5f, heightPx),
                                bold ? juce::Font::bold : juce::Font::plain);
        return juce::Font (opts);
    }

    static juce::Font getAtariFont (float heightPx, bool bold = true)
    {
        juce::FontOptions opts (juce::Font::getDefaultMonospacedFontName(),
                                std::max (5.0f, heightPx),
                                bold ? juce::Font::bold : juce::Font::plain);
        return juce::Font (opts);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        switch (skinStyle)
        {
            case kSkinMetal:
                metal::knob (g, x, y, width, height, sliderPosProportional, rotaryStartAngle, rotaryEndAngle, slider);
                return;
            case kSkinProTools:
                drawProToolsRotarySlider (g, x, y, width, height,
                                          sliderPosProportional, rotaryStartAngle, rotaryEndAngle, slider);
                return;
            default:
                drawProToolsRotarySlider (g, x, y, width, height,
                                          sliderPosProportional, rotaryStartAngle, rotaryEndAngle, slider);
                return;
        }
    }













    // =========================================================================
    // Pro Tools collar and LED with a photographic machined cap
    // =========================================================================
    void drawProToolsRotarySlider (juce::Graphics& g,
                                   int x, int y, int width, int height,
                                   float sliderPosProportional,
                                   float rotaryStartAngle,
                                   float rotaryEndAngle,
                                   juce::Slider& slider)
    {
        juce::ignoreUnused (sliderPosProportional);

        const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                    static_cast<float> (y),
                                                    static_cast<float> (width),
                                                    static_cast<float> (height));
        const float diameter = std::min (bounds.getWidth(), bounds.getHeight());
        if (diameter <= 8.0f)
            return;

        const juce::Point<float> center (bounds.getCentreX(), bounds.getCentreY() + diameter * 0.04f);
        const float scale = diameter / 62.0f;

        const double minVal = slider.getMinimum();
        const double maxVal = slider.getMaximum();
        const double curVal = slider.getValue();
        const double normVal = (maxVal > minVal) ? ((curVal - minVal) / (maxVal - minVal)) : 0.5;
        const float currentAngle = rotaryStartAngle + static_cast<float> (normVal) * (rotaryEndAngle - rotaryStartAngle);

        const bool isEnabled = slider.isEnabled();
        const float alphaMul = isEnabled ? 1.0f : 0.55f;

        const float outerRadius = diameter * 0.39f;
        const float grooveThickness = std::max (2.0f, 4.2f * scale);

        {
            juce::Path darkWellPath;
            darkWellPath.addCentredArc (center.x, center.y, outerRadius, outerRadius,
                                        0.0f, rotaryStartAngle - 0.08f, rotaryEndAngle + 0.08f, true);
            g.setColour (juce::Colour (0xff2d2f31).withAlpha (0.9f * alphaMul));
            g.strokePath (darkWellPath, juce::PathStrokeType (grooveThickness * 1.45f,
                                                              juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
        }

        const float collarRadius = diameter * 0.355f;
        const float collarThickness = std::max (1.8f, 3.3f * scale);
        {
            juce::Path collarPath;
            collarPath.addCentredArc (center.x, center.y, collarRadius, collarRadius,
                                      0.0f, rotaryStartAngle, rotaryEndAngle, true);

            juce::ColourGradient collarGrad (juce::Colour (0xff8a8c8f).withAlpha (alphaMul),
                                             center.x, center.y - collarRadius,
                                             juce::Colour (0xff484a4d).withAlpha (alphaMul),
                                             center.x, center.y + collarRadius,
                                             false);
            g.setGradientFill (collarGrad);
            g.strokePath (collarPath, juce::PathStrokeType (collarThickness,
                                                            juce::PathStrokeType::curved,
                                                            juce::PathStrokeType::rounded));

            if (std::abs (curVal) > 0.05)
            {
                const float centerAngle = 0.5f * (rotaryStartAngle + rotaryEndAngle);
                const float startA = std::min (centerAngle, currentAngle);
                const float endA   = std::max (centerAngle, currentAngle);

                juce::Path activeArc;
                activeArc.addCentredArc (center.x, center.y, collarRadius, collarRadius,
                                         0.0f, startA, endA, true);
                const juce::Colour arcCol = (curVal >= 0.0)
                                              ? juce::Colour (0xff97d844)
                                              : juce::Colour (0xff64b5f6);
                g.setColour (arcCol.withAlpha (0.55f * alphaMul));
                g.strokePath (activeArc, juce::PathStrokeType (collarThickness * 0.75f,
                                                               juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
            }
        }

        {
            const float ledY = center.y - outerRadius - 2.2f * scale;
            const float ledW = 5.2f * scale;
            const float ledH = 6.2f * scale;
            const juce::Rectangle<float> ledRect (center.x - ledW * 0.5f,
                                                  ledY - ledH * 0.45f,
                                                  ledW,
                                                  ledH);

            const float glowR = 8.0f * scale;
            juce::ColourGradient halo (kPTGreenLED.withAlpha (0.55f * alphaMul),
                                       ledRect.getCentreX(), ledRect.getCentreY(),
                                       kPTGreenLED.withAlpha (0.0f),
                                       ledRect.getCentreX() + glowR, ledRect.getCentreY(),
                                       true);
            g.setGradientFill (halo);
            g.fillEllipse (ledRect.getCentreX() - glowR, ledRect.getCentreY() - glowR, glowR * 2.0f, glowR * 2.0f);

            g.setColour (kPTGreenLED.withAlpha (alphaMul));
            g.fillRoundedRectangle (ledRect, 1.8f * scale);

            g.setColour (juce::Colour (0xffaee65c).withAlpha (0.85f * alphaMul));
            g.fillRoundedRectangle (ledRect.reduced (1.1f * scale), 1.2f * scale);
        }

        const float gapRadius = diameter * 0.295f;
        g.setColour (juce::Colour (0xff232527).withAlpha (alphaMul));
        g.fillEllipse (center.x - gapRadius, center.y - gapRadius, gapRadius * 2.0f, gapRadius * 2.0f);

        const float capRadius = diameter * 0.255f;
        const juce::Rectangle<float> capRect (center.x - capRadius,
                                              center.y - capRadius,
                                              capRadius * 2.0f,
                                              capRadius * 2.0f);

        juce::ColourGradient capRimGrad (juce::Colour (0xff8c8e91).withAlpha (alphaMul),
                                         capRect.getX(), capRect.getY(),
                                         juce::Colour (0xff4e5053).withAlpha (alphaMul),
                                         capRect.getX(), capRect.getBottom(),
                                         false);
        g.setGradientFill (capRimGrad);
        g.fillEllipse (capRect);

        const juce::Rectangle<float> faceRect = capRect.reduced (2.1f * scale);
        juce::ColourGradient faceGrad (juce::Colour (0xff47494c).withAlpha (alphaMul),
                                       faceRect.getX(), faceRect.getY(),
                                       juce::Colour (0xff343638).withAlpha (alphaMul),
                                       faceRect.getX(), faceRect.getBottom(),
                                       false);
        g.setGradientFill (faceGrad);
        g.fillEllipse (faceRect);

        {
            juce::Graphics::ScopedSaveState capState (g);
            const bool drive = slider.getComponentID() == "DRIVE";
            const int sourceY = drive ? 694 : 1664;
            const float referenceAngle = juce::degreesToRadians (drive ? 24.0f : -36.0f);
            g.addTransform (juce::AffineTransform::rotation (currentAngle - referenceAngle, center.x, center.y));
            juce::Path clip; clip.addEllipse (capRect);
            g.reduceClipRegion (clip);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (alphaMul);
            g.drawImage (metal::image().getClippedImage ({568, sourceY, 368, 368}), capRect);
        }
        g.setColour (juce::Colours::white.withAlpha (0.25f * alphaMul));
        g.drawEllipse (capRect.reduced (0.5f), 0.6f);

    }

    // =========================================================================
    // SKIN 0: FL Studio Dark Mixer Bipolar Rotary Knob
    // =========================================================================



private:
    int skinStyle = kSkinMetal;
};

} // namespace flheat
