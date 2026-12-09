#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>

namespace flheat { namespace metal {
inline const juce::Image& image()
{
    static const auto artwork = juce::ImageCache::getFromMemory(BinaryData::HeatMetal_jpg, BinaryData::HeatMetal_jpgSize);
    return artwork;
}
inline void knob(juce::Graphics& g, int x, int y, int width, int height,
                 float position, float, float, juce::Slider& slider)
{
    juce::Graphics::ScopedSaveState saved(g);
    const float d = (float)std::min(width,height);
    g.addTransform(juce::AffineTransform::scale(d/544.0f).translated((float)x, (float)y));
    const bool drive = slider.getName() == "DRIVE" || slider.getComponentID() == "DRIVE";
    const float sourceY = drive ? 878.0f : 1848.0f;
    constexpr float c=272.0f;
    // Engraved marks surround the photographic moving cap.
    for (int i = 0; i <= 20; ++i)
    {
        const float a = -juce::MathConstants<float>::pi * 0.75f + i * juce::MathConstants<float>::pi * 1.5f / 20;
        const float inner = i == 10 ? 242.0f : 250.0f;
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawLine (c + std::sin(a)*inner, c-std::cos(a)*inner+1,
                    c+std::sin(a)*269, c-std::cos(a)*269+1, 4.0f);
        g.setColour (juce::Colour (i == 10 ? 0xffe6e5e2 : 0xff878b8d));
        g.drawLine (c+std::sin(a)*inner,c-std::cos(a)*inner,
                    c+std::sin(a)*269,c-std::cos(a)*269,3.0f);
    }
    juce::ColourGradient well(juce::Colour(0xff303135),c-150,c-160,
                             juce::Colour(0xff08090a),c+180,c+180,false);
    g.setGradientFill(well);
    g.fillEllipse(c-232,c-232,464,464);
    const float a0 = -juce::MathConstants<float>::pi*.75f;
    const float a1 = juce::MathConstants<float>::pi*.75f;
    const float angle = a0 + position*(a1-a0);
    juce::Path track; track.addCentredArc(c,c,213,213,0,a0,a1,true);
    g.setColour(juce::Colour(0xff080909));
    g.strokePath(track,juce::PathStrokeType(23,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    const auto accent = slider.getValue() < -0.05 ? juce::Colour(0xff42b4ff) : juce::Colour(0xffffa239);
    const float start = std::min(0.0f,angle);
    const float end = std::max(0.0f,angle);
    juce::Path arc; arc.addCentredArc(c,c,213,213,0,start,end,true);
    if (slider.isEnabled()) {
        for (int i=3;i>=1;--i) {
            g.setColour(accent.withAlpha(.055f*(4-i)));
            g.strokePath(arc,juce::PathStrokeType(20.0f+9.0f*i,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
        g.setColour(accent);
        g.strokePath(arc,juce::PathStrokeType(18,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setColour(accent.brighter(.35f));
        g.strokePath(arc,juce::PathStrokeType(6,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    }
    // Sample the actual reference cap, rotating its physical pointer with the parameter.
    juce::Graphics::ScopedSaveState cap(g);
    const float originalAngle = juce::degreesToRadians(drive ? 24.0f : -36.0f);
    g.addTransform(juce::AffineTransform::rotation(angle-originalAngle,c,c));
    juce::Path circle; circle.addEllipse(c-182,c-182,364,364);
    g.reduceClipRegion(circle);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    if (!slider.isEnabled()) g.setOpacity(.5f);
    g.drawImage(image().getClippedImage({568,(int)sourceY-184,368,368}), juce::Rectangle<float>(c-184,c-184,368,368));
}
inline void button(juce::Graphics& g, juce::Rectangle<float> b, const juce::String& text, bool active, bool power)
{
    juce::DropShadow (juce::Colours::black.withAlpha (0.8f), 3, {0, 2}).drawForRectangle (g, b.reduced(1).toNearestInt());
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff99958b), b.getX(), b.getY(),
                                            juce::Colour (0xff161718), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b.reduced (0.5f), 4.0f);
    const auto face = b.reduced (2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4b4d), face.getX(),face.getY(),
                                            juce::Colour (0xff232527),face.getX(),face.getBottom(),false));
    g.fillRoundedRectangle (face, 2.8f);
    g.setColour (active ? juce::Colour (0xffe7a54c) : juce::Colour (0xff626365));
    g.drawRoundedRectangle (b.reduced (1.0f), 3.5f, 0.8f);
    g.setFont (juce::Font (juce::FontOptions (b.getHeight() * (power ? 0.40f : 0.35f), juce::Font::bold)));
    g.setColour (juce::Colours::black);
    g.drawText (text, face.translated (0,0.7f),juce::Justification::centred,false);
    g.setColour (active ? juce::Colour (0xffedb663) : juce::Colour (0xffa4a6a6));
    g.drawText (text,face,juce::Justification::centred,false);
}
} }
