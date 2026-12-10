#include "PluginProcessor.h"
#include "PluginEditor.h"

FLHeatAudioProcessorEditor::FLHeatAudioProcessorEditor (FLHeatAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&flLookAndFeel);

    contentCanvas.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (contentCanvas);

    contentCanvas.addAndMakeVisible (driveKnob);
    contentCanvas.addAndMakeVisible (toneKnob);
    contentCanvas.addAndMakeVisible (linkButton);
    contentCanvas.addAndMakeVisible (bypassButton);

    auto& apvts = audioProcessor.getAPVTS();
    driveAttachment  = std::make_unique<SliderAttachment> (apvts, FLHeatAudioProcessor::kParamDrive,  driveKnob);
    toneAttachment   = std::make_unique<SliderAttachment> (apvts, FLHeatAudioProcessor::kParamTone,   toneKnob);
    linkAttachment = std::make_unique<juce::ParameterAttachment> (*apvts.getParameter (FLHeatAudioProcessor::kParamLink),
        [this] (float value)
        {
            const bool linked = value >= 0.5f;
            linkButton.setToggleState (currentSkinStyle == flheat::kSkinProTools ? !linked : linked,
                                       juce::dontSendNotification);
            linkButton.repaint();
        }, nullptr);
    driveKnob.setComponentID ("drive");
    toneKnob.setComponentID ("tone");
    linkButton.setComponentID ("link");
    bypassButton.setComponentID ("bypass");
    bypassAttachment = std::make_unique<ButtonAttachment> (apvts, FLHeatAudioProcessor::kParamBypass, bypassButton);

    auto openContextMenuCallback = [this]()
    {
        showContextMenu();
    };

    driveKnob.onRightClickMenu    = openContextMenuCallback;
    toneKnob.onRightClickMenu     = openContextMenuCallback;
    linkButton.onRightClickMenu   = openContextMenuCallback;
    bypassButton.onRightClickMenu = openContextMenuCallback;

    driveKnob.onValueChange = [this]() { repaint(); };
    toneKnob.onValueChange  = [this]() { repaint(); };
    linkButton.onClick = [this]()
    {
        const bool linked = currentSkinStyle == flheat::kSkinProTools ? !linkButton.getToggleState() : linkButton.getToggleState();
        linkAttachment->setValueAsCompleteGesture (linked ? 1.0f : 0.0f);
        repaint();
    };
    bypassButton.onClick    = [this]()
    {
        const bool isActive = ! bypassButton.getToggleState();
        driveKnob.setEnabled (isActive);
        toneKnob.setEnabled (isActive);
        repaint();
    };

    const bool initialActive = ! bypassButton.getToggleState();
    driveKnob.setEnabled (initialActive);
    toneKnob.setEnabled (initialActive);

    currentSkinStyle = audioProcessor.getSkinIndex();
    displayedOSMode  = audioProcessor.getOversamplingMode();
    flLookAndFeel.setSkinStyle (currentSkinStyle);
    linkButton.skinStyle   = currentSkinStyle;
    bypassButton.skinStyle = currentSkinStyle;
    linkAttachment->sendInitialUpdate();
    linkButton.setTooltip (currentSkinStyle == flheat::kSkinProTools
        ? "OMITIR seleccionado: INDIVIDUAL. Apagado: ENLAZADO."
        : "LNK: enlazado. IND: individual.");
    bypassButton.setTooltip ("BYPASS: activar o desactivar el procesamiento.");

    setResizable (true, true);
    applyViewSize();

    startTimerHz (24);
}

FLHeatAudioProcessorEditor::~FLHeatAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void FLHeatAudioProcessorEditor::applyViewSize()
{
    changingView = true;
    compactView = audioProcessor.isEditorCompact();
    const int width = juce::jlimit (kMinWidth, kMaxWidth, audioProcessor.getSavedEditorWidth());
    const int fullHeight = juce::jlimit (kMinHeight, kMaxHeight, audioProcessor.getSavedEditorHeight());
    audioProcessor.setSavedEditorSize (width, fullHeight);
    const float fullScale = std::min (width / static_cast<float> (kDesignWidth),
                                     fullHeight / static_cast<float> (kDesignHeight));
    const int height = compactView ? juce::roundToInt (fullScale * kCompactHeight) : fullHeight;
    setResizeLimits (kMinWidth, compactView ? 60 : kMinHeight,
                     kMaxWidth, compactView ? 600 : kMaxHeight);
    getConstrainer()->setFixedAspectRatio (compactView ? static_cast<double> (width) / height : 1504.0 / 2824.0);
    setSize (width, height);
    changingView = false;
    resized();
    repaint();
}

const char* FLHeatAudioProcessorEditor::getOversamplingShortTag (int osMode) noexcept
{
    switch (juce::jlimit (0, 3, osMode))
    {
        case 0:  return "1x";
        case 1:  return "2x";
        case 2:  return "4x";
        default: return "8x";
    }
}

void FLHeatAudioProcessorEditor::showContextMenu()
{
    juce::PopupMenu menu;

    const int curSkin = audioProcessor.getSkinIndex();
    const int curOS   = audioProcessor.getOversamplingMode();
    const bool isLnk  = audioProcessor.isLinkedMode();

    menu.addSectionHeader ("SKIN");
    menu.addItem (1, "Brushed Metal", true, curSkin == flheat::kSkinMetal);
    menu.addItem (2, "Pro Tools", true, curSkin == flheat::kSkinProTools);
    menu.addSeparator();
    menu.addSectionHeader ("ENGINE");
    menu.addItem (40, "HEAT", true, !audioProcessor.isHarmonix());
    menu.addItem (41, "Harmonix - Ocelot + Chebyshev", true, audioProcessor.isHarmonix());
    menu.addSeparator();
    menu.addSectionHeader ("OVERSAMPLING (ENGINE QUALITY)");
    menu.addItem (10, "1x Native (0 Latency)", true, curOS == 0);
    menu.addItem (11, "2x Oversampling (Low Latency IIR)",           true, curOS == 1);
    menu.addItem (12, "4x Oversampling (Default Studio HQ)",         true, curOS == 2);
    menu.addItem (13, "8x Oversampling (Ultra Mastering)",           true, curOS == 3);

    menu.addSeparator();
    menu.addSectionHeader ("CONSOLE LINK (FL STUDIO / ABLETON)");
    menu.addItem (20, "LNK: Master Linked Console (All Tracks)", true,  isLnk);
    menu.addItem (21, "IND: Individual Track Controls",          true, !isLnk);

    menu.addSeparator();
    menu.addSectionHeader ("UI SIZE (FL STUDIO SAFE)");
    menu.addItem (36, "Vista corta (sin knobs)", true, compactView);
    const int curW = getWidth();
    menu.addItem (30, "Mini (118 x 222 px)",            true, curW <= 122);
    menu.addItem (31, "Compact (130 x 244 px Default)", true, curW > 122 && curW <= 140);
    menu.addItem (32, "Medium (150 x 282 px)",          true, curW > 140 && curW <= 158);
    menu.addItem (33, "Classic (168 x 315 px)", true, curW > 158 && curW < 250);
    menu.addItem (34, "Metal 100% (360 x 676 px)", true, curW >= 250 && curW < 450);
    menu.addItem (35, "Metal 150% (540 x 1014 px)", true, curW >= 450);

    juce::Component::SafePointer<FLHeatAudioProcessorEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int result)
    {
        if (safeThis == nullptr || result == 0)
            return;

        auto& proc = safeThis->audioProcessor;

        if (result == 1 || result == 2)
        {
            proc.setSkinIndex (result == 1 ? flheat::kSkinMetal : flheat::kSkinProTools);
            safeThis->syncSkinState();
        }
        else if (result == 40 || result == 41)
        {
            proc.setHarmonix (result == 41);
            safeThis->repaint();
        }
        else if (result >= 10 && result <= 13)
        {
            proc.setOversamplingMode (result - 10);
            safeThis->displayedOSMode = proc.getOversamplingMode();
            safeThis->repaint();
        }
        else if (result == 20 || result == 21)
        {
            if (auto* p = proc.getAPVTS().getParameter (FLHeatAudioProcessor::kParamLink))
                p->setValueNotifyingHost (result == 20 ? 1.0f : 0.0f);
            safeThis->repaint();
        }
        else if (result == 36)
        {
            proc.setEditorCompact (!safeThis->compactView);
            safeThis->applyViewSize();
        }
        else if (result >= 30 && result <= 35)
        {
            static constexpr int kWidths[6]  = { 118, 130, 150, 168, 360, 540 };
            static constexpr int kHeights[6] = { 222, 244, 282, 315, 676, 1014 };
            const int idx = result - 30;
            proc.setSavedEditorSize (kWidths[idx], kHeights[idx]);
            safeThis->applyViewSize();
        }
    });
}

void FLHeatAudioProcessorEditor::syncSkinState()
{
    const int wantSkin = audioProcessor.getSkinIndex();
    const int wantOS   = audioProcessor.getOversamplingMode();

    if (currentSkinStyle != wantSkin || displayedOSMode != wantOS)
    {
        currentSkinStyle = wantSkin;
        displayedOSMode  = wantOS;
        flLookAndFeel.setSkinStyle (currentSkinStyle);
        linkButton.skinStyle   = currentSkinStyle;
        bypassButton.skinStyle = currentSkinStyle;
    linkAttachment->sendInitialUpdate();
    linkButton.setTooltip (currentSkinStyle == flheat::kSkinProTools
        ? "OMITIR seleccionado: INDIVIDUAL. Apagado: ENLAZADO."
        : "LNK: enlazado. IND: individual.");
    bypassButton.setTooltip ("BYPASS: activar o desactivar el procesamiento.");
        resized();
        contentCanvas.repaint();
        repaint();
    }
}

juce::String FLHeatAudioProcessorEditor::formatSignedValue (double value)
{
    if (std::abs (value) < 0.05)
        return "0.0";

    return (value > 0.0 ? "+" : "") + juce::String (value, 1);
}

void FLHeatAudioProcessorEditor::timerCallback()
{
    if (!isVisible() || (getPeer() != nullptr && !isShowing()))
        return;
    audioProcessor.pullSharedBusIfNeeded();
    syncSkinState();
    if (compactView != audioProcessor.isEditorCompact())
        applyViewSize();
    if (displayedEngine != audioProcessor.isHarmonix())
    {
        displayedEngine = audioProcessor.isHarmonix();
        repaint();
    }

    const bool isActive = ! bypassButton.getToggleState();
    if (driveKnob.isEnabled() != isActive)
    {
        driveKnob.setEnabled (isActive);
        toneKnob.setEnabled (isActive);
    }

    const float newAudio = audioProcessor.getAudioActivity();
    const float newAct = audioProcessor.getHarmonicActivity();
    const float newPol = audioProcessor.getHarmonicPolarity();

    if (std::abs (newAudio - displayedAudioActivity) > 0.002f
        || std::abs (newAct - displayedActivity) > 0.004f
        || std::abs (newPol - displayedPolarity) > 0.01f)
    {
        displayedAudioActivity = newAudio;
        displayedActivity = newAct;
        displayedPolarity = newPol;
        repaint (ptMeterSlotBounds.toNearestInt().toFloat().transformedBy (juce::AffineTransform::scale (logicalScale)).toNearestInt().expanded (2));
    }
}

void FLHeatAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    juce::AudioProcessorEditor::mouseDown (event);
}

void FLHeatAudioProcessorEditor::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return;

    const juce::Point<float> logicalPos (event.position.x / std::max (0.1f, logicalScale),
                                         event.position.y / std::max (0.1f, logicalScale));

    if (ptTitleBounds.contains (logicalPos))
    {
        audioProcessor.setEditorCompact (!compactView);
        applyViewSize();
        return;
    }
    if (ptDriveLabelBounds.contains (logicalPos))
        driveKnob.setValue (0.0, juce::sendNotificationSync);
    else if (ptToneLabelBounds.contains (logicalPos))
        toneKnob.setValue (0.0, juce::sendNotificationSync);

}

void FLHeatAudioProcessorEditor::resized()
{
    if (!changingView && getWidth() >= kMinWidth)
    {
        if (!compactView && getHeight() >= kMinHeight)
            audioProcessor.setSavedEditorSize (getWidth(), getHeight());
        else if (compactView && getWidth() != audioProcessor.getSavedEditorWidth())
        {
            const double ratio = static_cast<double> (getWidth()) / audioProcessor.getSavedEditorWidth();
            audioProcessor.setSavedEditorSize (getWidth(), juce::roundToInt (audioProcessor.getSavedEditorHeight() * ratio));
        }
    }
    driveKnob.setVisible (!compactView);
    toneKnob.setVisible (!compactView);

    const float scaleX = static_cast<float> (getWidth())  / static_cast<float> (kDesignWidth);
    const float scaleY = static_cast<float> (getHeight()) / static_cast<float> (compactView ? kCompactHeight : kDesignHeight);
    logicalScale = std::max (0.25f, compactView ? scaleY : std::min (scaleX, scaleY));
    logicalW     = static_cast<float> (getWidth())  / logicalScale;
    logicalH     = static_cast<float> (getHeight()) / logicalScale;

    contentCanvas.setBounds (0, 0,
                             static_cast<int> (std::ceil (logicalW)),
                             static_cast<int> (std::ceil (logicalH)));
    contentCanvas.setTransform (juce::AffineTransform::scale (logicalScale, logicalScale));

    const float w = logicalW;
    const float h = logicalH;

    {
        // =====================================================================
        // SKIN 1: Pro Tools HEAT 1:1 Original Layout (130x290 logical space)
        // =====================================================================
        const float outerMarginX = 4.5f;
        const float topCapH      = 16.0f;

        ptOuterTabBounds  = juce::Rectangle<float> (outerMarginX, 2.0f,
                                                    w - outerMarginX * 2.0f, h - 4.0f);
        ptDarkStripBounds = juce::Rectangle<float> (outerMarginX + 1.0f,
                                                    topCapH,
                                                    w - (outerMarginX + 1.0f) * 2.0f,
                                                    h - topCapH - 3.0f);

        const float innerX = ptDarkStripBounds.getX() + 5.0f;
        const float innerW = ptDarkStripBounds.getWidth() - 10.0f;

        ptTitleBounds = juce::Rectangle<float> (innerX,
                                                ptDarkStripBounds.getY() + 3.0f,
                                                innerW,
                                                18.0f);

        const float btnRowY = ptTitleBounds.getBottom() + 2.0f;
        const float btnRowH = 25.0f;
        const float powerW  = 26.0f;
        const float gapW    = 3.5f;
        const float omitirW = innerW - powerW - gapW;

        const auto smallButton = juce::Rectangle<float> (innerX, btnRowY, powerW, btnRowH).toNearestInt();
        const auto largeButton = juce::Rectangle<float> (innerX + powerW + gapW, btnRowY, omitirW, btnRowH).toNearestInt();
        const bool proTools = currentSkinStyle == flheat::kSkinProTools;
        bypassButton.setBounds (proTools ? smallButton : largeButton);
        linkButton.setBounds (proTools ? largeButton : smallButton);

        const float slotY = btnRowY + btnRowH + 5.5f;
        const float slotH = 12.0f;
        ptMeterSlotBounds = juce::Rectangle<float> (innerX + 1.0f, slotY, innerW - 2.0f, slotH);

        if (compactView)
        {
            ptGreyCardBounds = ptDriveLabelBounds = ptToneLabelBounds = {};
            return;
        }
        const float cardY = ptMeterSlotBounds.getBottom() + 6.0f;
        const float cardH = ptDarkStripBounds.getBottom() - cardY - 5.0f;
        ptGreyCardBounds = juce::Rectangle<float> (innerX, cardY, innerW, cardH);

        const float halfCardH = ptGreyCardBounds.getHeight() * 0.5f;
        const float labelH    = 17.5f;
        const float knobBoxH  = halfCardH - labelH - 2.0f;
        const float knobDiam  = std::min (ptGreyCardBounds.getWidth() * 0.76f, knobBoxH * 0.96f);

        const float k1Y = ptGreyCardBounds.getY() + 4.0f + (knobBoxH - knobDiam) * 0.5f;
        driveKnob.setBounds (juce::Rectangle<float> (ptGreyCardBounds.getCentreX() - knobDiam * 0.5f,
                                                     k1Y,
                                                     knobDiam,
                                                     knobDiam).toNearestInt());
        ptDriveLabelBounds = juce::Rectangle<float> (ptGreyCardBounds.getX() + 2.0f,
                                                     ptGreyCardBounds.getY() + halfCardH - labelH - 1.0f,
                                                     ptGreyCardBounds.getWidth() - 4.0f,
                                                     labelH);

        const float k2Top = ptGreyCardBounds.getY() + halfCardH;
        const float k2Y   = k2Top + 2.0f + (knobBoxH - knobDiam) * 0.5f;
        toneKnob.setBounds (juce::Rectangle<float> (ptGreyCardBounds.getCentreX() - knobDiam * 0.5f,
                                                    k2Y,
                                                    knobDiam,
                                                    knobDiam).toNearestInt());
        ptToneLabelBounds = juce::Rectangle<float> (ptGreyCardBounds.getX() + 2.0f,
                                                    ptGreyCardBounds.getBottom() - labelH - 3.0f,
                                                    ptGreyCardBounds.getWidth() - 4.0f,
                                                    labelH);
        return;
    }

}

void FLHeatAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState saveState (g);
    g.addTransform (juce::AffineTransform::scale (logicalScale, logicalScale));

    if (ptMeterSlotBounds.expanded (2.0f).contains (g.getClipBounds().toFloat()))
    {
        paintHarmonicMeter (g);
        return;
    }
    if (currentSkinStyle == flheat::kSkinMetal)
        paintMetalSkin (g);
    else
        paintProToolsSkin (g);
}



void FLHeatAudioProcessorEditor::paintProToolsSkin (juce::Graphics& g)
{
    const float w = logicalW;
    const float h = logicalH;

    g.fillAll (juce::Colour (0xff232527));

    const float outerCorner = 6.5f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff898b8e), 0, 0,
                                            juce::Colour (0xff484b4f), w, h, false));
    g.fillRoundedRectangle (ptOuterTabBounds, outerCorner);

    g.setColour (juce::Colour (0xff18191b));
    g.drawRoundedRectangle (ptOuterTabBounds, outerCorner, 1.0f);

    const float bodyCorner = 5.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff44474a), 0, 16,
                                            juce::Colour (0xff292c2f), w, h, false));
    g.fillRoundedRectangle (ptDarkStripBounds, bodyCorner);

    g.setColour (flheat::FLStudioLookAndFeel::kPTBodyBorder);
    g.drawRoundedRectangle (ptDarkStripBounds, bodyCorner, 1.1f);

    g.setFont (flheat::FLStudioLookAndFeel::getFLFont (13.0f, false));
    g.setColour (flheat::FLStudioLookAndFeel::kPTTitleText);
    g.drawText (audioProcessor.isHarmonix() ? "HARMONIX" : "HEAT", ptTitleBounds, juce::Justification::centred, false);

    g.setFont (flheat::FLStudioLookAndFeel::getFLFont (7.8f, true));
    g.setColour (flheat::FLStudioLookAndFeel::kPTTitleText.withAlpha (0.55f));
    g.drawText (getOversamplingShortTag (displayedOSMode),
                ptTitleBounds.withTrimmedRight (2.0f),
                juce::Justification::centredRight,
                false);

    paintHarmonicMeter (g);
    if (compactView) return;

    {
        const float cardCorner = 4.0f;
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 3, {0, 1}).drawForRectangle (g, ptGreyCardBounds.toNearestInt());
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff75787b), ptGreyCardBounds.getX(), ptGreyCardBounds.getY(),
                                                juce::Colour (0xff45494d), ptGreyCardBounds.getRight(), ptGreyCardBounds.getBottom(), false));
        g.fillRoundedRectangle (ptGreyCardBounds, cardCorner);

        g.setColour (flheat::FLStudioLookAndFeel::kPTInnerHi.withAlpha (0.55f));
        g.drawLine (ptGreyCardBounds.getX() + cardCorner,
                    ptGreyCardBounds.getY() + 0.8f,
                    ptGreyCardBounds.getRight() - cardCorner,
                    ptGreyCardBounds.getY() + 0.8f,
                    1.0f);

        g.setColour (flheat::FLStudioLookAndFeel::kPTInnerBorder);
        g.drawRoundedRectangle (ptGreyCardBounds, cardCorner, 1.0f);
    }

    const bool controlsActive = ! bypassButton.getToggleState();
    const float textAlpha = controlsActive ? 1.0f : 0.55f;

    g.setFont (flheat::FLStudioLookAndFeel::getFLFont (13.2f, false));
    g.setColour (flheat::FLStudioLookAndFeel::kPTLabelText.withAlpha (textAlpha));

    const juce::String satText ("Drive");
    g.setColour (juce::Colours::black.withAlpha (0.35f * textAlpha));
    g.drawText (satText, ptDriveLabelBounds.translated (0.0f, 0.8f), juce::Justification::centred, false);
    g.drawText ("Tono",  ptToneLabelBounds.translated (0.0f, 0.8f),  juce::Justification::centred, false);

    g.setColour (flheat::FLStudioLookAndFeel::kPTLabelText.withAlpha (textAlpha));
    g.drawText (satText, ptDriveLabelBounds, juce::Justification::centred, false);
    g.drawText ("Tono",  ptToneLabelBounds,  juce::Justification::centred, false);
    juce::ignoreUnused (w, h);
}



void FLHeatAudioProcessorEditor::paintHarmonicMeter (juce::Graphics& g)
{
    const auto slot = ptMeterSlotBounds;
    juce::DropShadow (juce::Colours::black.withAlpha (0.65f), 3, {0, 1}).drawForRectangle (g, slot.toNearestInt());
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff080a0b), slot.getX(), slot.getY(),
                                            juce::Colour (0xff24282a), slot.getX(), slot.getBottom(), false));
    g.fillRoundedRectangle (slot, 2.5f);
    g.setColour (juce::Colour (0xff767a7b).withAlpha (0.45f));
    g.drawRoundedRectangle (slot, 2.5f, 0.65f);
    const auto inner = slot.reduced (2.5f, 2.8f);
    const float activity = bypassButton.getToggleState() ? 0.0f : juce::jlimit (0.0f, 1.0f, displayedAudioActivity);
    const auto colour = driveKnob.getValue() < 0 ? juce::Colour (0xff49b9f1) : juce::Colour (0xffffb348);
    if (activity > 0.001f)
    {
        const float width = inner.getWidth() * activity;
        const auto light = juce::Rectangle<float> (inner.getCentreX() - width * 0.5f,
                                                    inner.getY(), width, inner.getHeight());
        {
            juce::Graphics::ScopedSaveState glowState (g);
            juce::Path glass; glass.addRoundedRectangle (slot.reduced (0.7f), 2.0f);
            g.reduceClipRegion (glass);
            // Layered translucent gradients simulate light diffusing behind dark glass.
            // Both the horizontal ends and vertical edges fade into the recess.
            for (int layer = 6; layer >= 0; --layer)
            {
                const float height = inner.getHeight() * (0.28f + layer * 0.28f);
                const auto bloom = light.withSizeKeepingCentre (width + layer * 1.4f, height);
                const float alpha = (0.045f + (6 - layer) * 0.045f) * (0.45f + 0.55f * activity);
                juce::ColourGradient glow (colour.withAlpha (0.0f), bloom.getX(), bloom.getCentreY(),
                                           colour.withAlpha (0.0f), bloom.getRight(), bloom.getCentreY(), false);
                glow.addColour (0.12, colour.withAlpha (alpha * 0.35f));
                glow.addColour (0.35, colour.withAlpha (alpha));
                glow.addColour (0.50, colour.brighter (0.6f).withAlpha (alpha));
                glow.addColour (0.65, colour.withAlpha (alpha));
                glow.addColour (0.88, colour.withAlpha (alpha * 0.35f));
                g.setGradientFill (glow);
                g.fillRoundedRectangle (bloom, height * 0.5f);
            }

        }
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.12f), slot.getX(), slot.getY(),
                                            juce::Colours::transparentWhite, slot.getX(), slot.getCentreY(), false));
    g.fillRoundedRectangle (slot.withHeight (slot.getHeight() * 0.48f), 2.0f);
}

void FLHeatAudioProcessorEditor::paintMetalSkin (juce::Graphics& g)
{
    const auto body = juce::Rectangle<float> (0, 0, logicalW, logicalH);
    g.fillAll (juce::Colour (0xff151617));
    // Sample the original unlettered brushed aluminium, preserving real photographic grain.
    static const auto texture = flheat::metal::image().getClippedImage ({35, 310, 1430, 75});
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (texture, body.reduced (2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.09f), 0, 0,
                                            juce::Colours::black.withAlpha (0.35f), logicalW, logicalH, false));
    g.fillRoundedRectangle (body.reduced (2.0f), 6.0f);
    g.setColour (juce::Colour (0xff999b9b));
    g.drawRoundedRectangle (body.reduced (1.5f), 6.0f, 1.0f);
    g.setColour (juce::Colour (0xff090a0b));
    g.drawRoundedRectangle (body.reduced (3.0f), 5.0f, 1.0f);
    for (const float x : {7.0f, logicalW - 7.0f})
        for (const float y : {8.0f, logicalH - 8.0f})
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff777b7e), x-2, y-2,
                                                    juce::Colour (0xff101112), x+2, y+2, false));
            g.fillEllipse (x-2.7f,y-2.7f,5.4f,5.4f);
            g.setColour (juce::Colour (0xff0a0a0a));
            g.drawLine (x-1.3f,y+0.7f,x+1.3f,y-0.7f,0.8f);
        }
    const juce::String title = audioProcessor.isHarmonix() ? "HARMONIX" : "HEAT";
    const auto titleBox = ptTitleBounds.reduced (14.0f, 0.0f);
    g.setFont (flheat::FLStudioLookAndFeel::getFLFont (12.0f, true));
    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawText (title, titleBox.translated (0,1.0f), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xffd5d7d7));
    g.drawText (title, titleBox, juce::Justification::centred, false);
    g.setFont (flheat::FLStudioLookAndFeel::getFLFont (7.0f, true));
    g.drawText (getOversamplingShortTag (displayedOSMode), ptTitleBounds.withTrimmedRight (1.0f), juce::Justification::centredRight, false);
    if (compactView) { paintHarmonicMeter (g); return; }
    const auto card = ptGreyCardBounds;
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 3, {0,2}).drawForRectangle (g, card.toNearestInt());
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff303337), card.getX(), card.getY(),
                                            juce::Colour (0xff141618), card.getRight(), card.getBottom(), false));
    g.fillRoundedRectangle (card, 4.0f);
    g.setColour (juce::Colour (0xff606265));
    g.drawRoundedRectangle (card, 4.0f, 0.7f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawHorizontalLine (juce::roundToInt(card.getCentreY()), card.getX()+5, card.getRight()-5);
    auto label = [&g] (juce::Rectangle<float> box, const juce::String& name, double value)
    {
        const auto text = name + "  " + formatSignedValue (value);
        g.setFont (flheat::FLStudioLookAndFeel::getFLFont (9.5f, true));
        g.setColour (juce::Colours::black);
        g.drawText (text, box.translated(0,0.8f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffc7c9cb));
        g.drawText (text, box, juce::Justification::centred, false);
    };
    label (ptDriveLabelBounds, "DRIVE", driveKnob.getValue());
    label (ptToneLabelBounds, "TONE", toneKnob.getValue());
    paintHarmonicMeter (g);
}
