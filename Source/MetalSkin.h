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
    // Keep the original engraved ticks; repaint only the moving ring and cap.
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
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    const auto src = power ? juce::Rectangle<int>(64,2446,1376,238) : juce::Rectangle<int>(1126,132,314,159);
    g.drawImage(image().getClippedImage(src), b);
    if (active) return;
    const float sx = b.getWidth()/(float)src.getWidth();
    const float sy = b.getHeight()/(float)src.getHeight();
    const auto label = power ? juce::Rectangle<float>(370,40,700,155) : juce::Rectangle<float>(51,40,213,83);
    const auto r=juce::Rectangle<float>(b.getX()+label.getX()*sx,b.getY()+label.getY()*sy,label.getWidth()*sx,label.getHeight()*sy);
    g.setColour(juce::Colour(power ? 0xff303031 : 0xff453a30));g.fillRect(r);
    g.setColour(juce::Colour(0xffa4a4a4));
    g.setFont(juce::Font(juce::FontOptions(r.getHeight()*.78f,juce::Font::bold)));
    g.drawText(text,r,juce::Justification::centred,false);
    if (power) {g.setColour(juce::Colour(0xff37322b));g.fillRoundedRectangle(b.getX()+70*sx,b.getY()+65*sy,34*sx,104*sy,12*sx);}
}
} }
