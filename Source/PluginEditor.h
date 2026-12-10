#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "FLStudioLookAndFeel.h"
#include <functional>

/** Bipolar Drive/Tone control, fine drag and context menu. */
class FLHeatKnob : public juce::Slider
{
public:
    FLHeatKnob (const juce::String& paramName, bool isDriveKnob)
        : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox),
          name (paramName),
          driveKnob (isDriveKnob)
    {
        setName(paramName);
        setComponentID(paramName);
        setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                             juce::MathConstants<float>::pi * 2.75f,
                             true);
        setDoubleClickReturnValue (true, 0.0);
        setVelocityBasedMode (false);
        setSliderSnapsToMousePosition (false);
        setMouseDragSensitivity (135);
        setScrollWheelEnabled (true);
    }

    std::function<void()> onRightClickMenu;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClickMenu)
                onRightClickMenu();
            return;
        }

        updateDragSensitivity (e.mods);
        juce::Slider::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        updateDragSensitivity (e.mods);
        juce::Slider::mouseDrag (e);
    }

    juce::String getTooltip() override
    {
        const double v = getValue();
        juce::String valStr = (std::abs (v) < 0.005)
                                ? "0.0"
                                : ((v > 0.0 ? "+" : "") + juce::String (v, 2));

        if (driveKnob)
        {
            juce::String character = "Clean Bypass";
            if (v > 0.05)
                character = "Tube / Tape (Even Harmonics)";
            else if (v < -0.05)
                character = "Transistor / Console (Odd Harmonics)";

            return name + ": " + valStr + " [" + character + "] (Click derecho: Skin y Oversampling)";
        }

        juce::String tiltInfo = "Flat Pivot";
        if (v > 0.05)
            tiltInfo = "Bright Pre-Emphasis";
        else if (v < -0.05)
            tiltInfo = "Warm Pre-Emphasis";

        return name + ": " + valStr + " [" + tiltInfo + "] (Click derecho: Skin y Oversampling)";
    }

private:
    void updateDragSensitivity (const juce::ModifierKeys& mods)
    {
        const bool fineMode = mods.isCtrlDown() || mods.isShiftDown() || mods.isCommandDown();
        setMouseDragSensitivity (fineMode ? 550 : 135);
    }

    juce::String name;
    bool driveKnob = false;
};

/** Linked/individual console switch. */
class FLModePillButton : public juce::ToggleButton
{
public:
    FLModePillButton()
    {
        setClickingTogglesState (true);
        setTooltip ("IND: Individual Track | LNK: Global Linked Console Bus (Click derecho: Skin y Oversampling)");
    }

    std::function<void()> onRightClickMenu;
    int skinStyle = flheat::kSkinMetal;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClickMenu)
                onRightClickMenu();
            return;
        }
        juce::ToggleButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        juce::ignoreUnused (shouldDrawButtonAsDown);

        switch (skinStyle)
        {
            case flheat::kSkinMetal:
                flheat::metal::button (g, getLocalBounds().toFloat(), getToggleState() ? "LNK" : "IND", getToggleState(), false);
                return;
            case flheat::kSkinProTools:
                paintProToolsIndividualButton (g, shouldDrawButtonAsHighlighted);
                return;
            default:
                break;
        }

        paintProToolsIndividualButton (g, shouldDrawButtonAsHighlighted);
    }

private:



    void paintProToolsIndividualButton (juce::Graphics& g, bool highlighted)
    {
        const auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float scale = b.getHeight() / 22.0f;
        const float corner = 3.2f * scale;
        const bool isIndividual = getToggleState();

        g.setColour (juce::Colour (0xff232527));
        g.fillRoundedRectangle (b, corner);

        g.setColour (juce::Colour (0xff4e5052));
        g.drawRoundedRectangle (b, corner, std::max (1.0f, 1.0f * scale));

        const auto inner = b.reduced (2.0f * scale);
        if (isIndividual)
        {
            juce::ColourGradient litGrad (juce::Colour (0xfff0b23a),
                                          inner.getX(), inner.getY(),
                                          juce::Colour (0xffc88718),
                                          inner.getX(), inner.getBottom(),
                                          false);
            g.setGradientFill (litGrad);
        }
        else
        {
            juce::ColourGradient offGrad (juce::Colour (highlighted ? 0xff5c5f62 : 0xff525558),
                                          inner.getX(), inner.getY(),
                                          juce::Colour (0xff3a3c3e),
                                          inner.getX(), inner.getBottom(),
                                          false);
            g.setGradientFill (offGrad);
        }
        g.fillRoundedRectangle (inner, corner * 0.75f);

        g.setColour (juce::Colour (0xff242628));
        g.drawRoundedRectangle (inner, corner * 0.75f, std::max (0.8f, 0.9f * scale));

        g.setFont (flheat::FLStudioLookAndFeel::getFLFont (std::max (5.0f, inner.getHeight() * 0.62f), false));
        g.setColour (isIndividual ? flheat::FLStudioLookAndFeel::kPTOmitirTextOn
                                : flheat::FLStudioLookAndFeel::kPTOmitirTextOff);
        g.drawFittedText ("OMITIR", inner.toNearestInt(), juce::Justification::centred, 1);
    }
};

/**
 * Bypass Switch Button:
 * - Skin 0 (FL Studio): Bottom mixer bar "ACTIVE" / "BYPASS" switch.
 * - Skin 1 (Pro Tools 1:1): Top-right "OMITIR" beveled button.
 * - Skin 2 (Atari ST / Retro PC): GEM 3D beveled CRT "* ONLINE *" / "- BYPASS -" switch.
 * - Skin 3 (Ableton Live 12): Flat yellow Ableton Device Activator switch.
 * - Skin 4 (Apple Logic Pro X): Glowing Logic blue power switch.
 * - Skin 5 (Steinberg Cubase 14): Cubase MixConsole Insert Activate/Bypass button.
 */
class FLBypassSwitchButton : public juce::ToggleButton
{
public:
    FLBypassSwitchButton()
    {
        setClickingTogglesState (true);
        setTooltip ("OMITIR / BYPASS: Activar o desactivar HEAT (Click derecho: Skin y Oversampling)");
    }

    std::function<void()> onRightClickMenu;
    int skinStyle = flheat::kSkinMetal;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClickMenu)
                onRightClickMenu();
            return;
        }
        juce::ToggleButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        juce::ignoreUnused (shouldDrawButtonAsDown);

        switch (skinStyle)
        {
            case flheat::kSkinMetal:
                flheat::metal::button (g, getLocalBounds().toFloat(), getToggleState() ? "BYPASS" : "ACTIVE", !getToggleState(), true);
                return;
            case flheat::kSkinProTools:
                paintProToolsBypassPower (g, shouldDrawButtonAsHighlighted);
                return;
            default:
                break;
        }

        paintProToolsBypassPower (g, shouldDrawButtonAsHighlighted);
    }

private:



    void paintProToolsBypassPower (juce::Graphics& g, bool highlighted)
    {
        const auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float scale = b.getHeight() / 22.0f;
        const float corner = 3.2f * scale;
        const bool isActive = ! getToggleState();

        g.setColour (juce::Colour (0xff232527));
        g.fillRoundedRectangle (b, corner);

        g.setColour (juce::Colour (0xff4e5052));
        g.drawRoundedRectangle (b, corner, std::max (1.0f, 1.0f * scale));

        const auto inner = b.reduced (2.0f * scale);
        juce::ColourGradient grad (juce::Colour (highlighted ? 0xff626568 : 0xff57595c),
                                   inner.getX(), inner.getY(),
                                   juce::Colour (0xff3c3e40),
                                   inner.getX(), inner.getBottom(),
                                   false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (inner, corner * 0.75f);

        g.setColour (juce::Colour (0xff252729));
        g.drawRoundedRectangle (inner, corner * 0.75f, std::max (0.8f, 0.9f * scale));

        const juce::Point<float> c = inner.getCentre();
        const float r = std::min (inner.getWidth(), inner.getHeight()) * 0.27f;
        const float strokeW = std::max (1.3f, 1.85f * scale);

        const juce::Colour iconCol = isActive
                                      ? flheat::FLStudioLookAndFeel::kPTGreenLED
                                      : juce::Colour (0xffc4c6c8);

        juce::Path arcPath;
        arcPath.addCentredArc (c.x, c.y + 0.5f * scale, r, r,
                               0.0f,
                               juce::MathConstants<float>::pi * 0.24f,
                               juce::MathConstants<float>::pi * 1.76f,
                               true);
        g.setColour (iconCol);
        g.strokePath (arcPath, juce::PathStrokeType (strokeW,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));

        g.drawLine (c.x, c.y - r * 1.15f, c.x, c.y + 0.4f * scale, strokeW);
    }
};

class FLHeatAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    // Logical internal design canvas coordinates remain 130x290 for crisp vector layout
    static constexpr int kDesignWidth  = 130;
    static constexpr int kDesignHeight = 290;
    static constexpr int kCompactHeight = 88;

    // Default compact size; subsequent openings restore the saved dimensions.
    static constexpr int kBaseWidth  = 130;
    static constexpr int kBaseHeight = 244;
    static constexpr int kMinWidth   = 118;
    static constexpr int kMinHeight  = 218;
    static constexpr int kMaxWidth   = 900;
    static constexpr int kMaxHeight  = 1690;

    explicit FLHeatAudioProcessorEditor (FLHeatAudioProcessor&);
    ~FLHeatAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

private:
    void timerCallback() override;
    void syncSkinState();
    void applyViewSize();
    bool compactView = false;
    bool changingView = true;
    void showContextMenu();
    bool displayedEngine = false;
    void paintHarmonicMeter (juce::Graphics& g);
    void paintMetalSkin (juce::Graphics& g);
    void paintProToolsSkin (juce::Graphics& g);
    static juce::String formatSignedValue (double value);
    static const char* getOversamplingShortTag (int osMode) noexcept;

    FLHeatAudioProcessor& audioProcessor;
    flheat::FLStudioLookAndFeel flLookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 350 };

    juce::Component contentCanvas;

    FLHeatKnob driveKnob { "DRIVE", true };
    FLHeatKnob toneKnob  { "TONE",  false };
    FLModePillButton linkButton;
    FLBypassSwitchButton bypassButton;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> driveAttachment;
    std::unique_ptr<SliderAttachment> toneAttachment;
    std::unique_ptr<juce::ParameterAttachment> linkAttachment;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    // Logical 130x290 layout rectangles
    juce::Rectangle<float> headerBounds;
    juce::Rectangle<float> drivePanelBounds;
    juce::Rectangle<float> tonePanelBounds;
    juce::Rectangle<float> footerBounds;
    juce::Rectangle<float> driveReadoutBounds;
    juce::Rectangle<float> toneReadoutBounds;

    // Pro Tools 1:1 Skin layout rectangles
    juce::Rectangle<float> ptOuterTabBounds;
    juce::Rectangle<float> ptDarkStripBounds;
    juce::Rectangle<float> ptTitleBounds;
    juce::Rectangle<float> ptMeterSlotBounds;
    juce::Rectangle<float> ptGreyCardBounds;
    juce::Rectangle<float> ptDriveLabelBounds;
    juce::Rectangle<float> ptToneLabelBounds;

    float displayedAudioActivity = 0.0f;
    float displayedActivity = 0.0f;
    float displayedPolarity = 0.0f;
    int   currentSkinStyle  = flheat::kSkinMetal;
    int   displayedOSMode   = 2;

    float logicalScale = 1.0f;
    float logicalW     = 130.0f;
    float logicalH     = 290.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FLHeatAudioProcessorEditor)
};
