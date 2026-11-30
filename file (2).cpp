#pragma once
#include "PluginProcessor.h"

// Custom neon rotary knob
struct NXBULook : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
        const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = startAngle + pos * (endAngle - startAngle);

        g.setColour (juce::Colour (0xff10151f));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

        juce::Path track;
        track.addCentredArc (c.x, c.y, r - 3, r - 3, 0, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.strokePath (track, juce::PathStrokeType (4.0f));

        juce::Path val;
        val.addCentredArc (c.x, c.y, r - 3, r - 3, 0, startAngle, ang, true);
        g.setColour (juce::Colour (0xff7fffd4).withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (9.0f));
        g.setColour (juce::Colour (0xff7fffd4));
        g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        juce::Path tick;
        tick.addRoundedRectangle (-1.5f, -r + 8, 3.0f, r * 0.35f, 1.5f);
        g.setColour (juce::Colours::white);
        g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }
};

// XY morph pad with glowing trail
class XYPad : public juce::Component, private juce::Timer
{
public:
    XYPad() { startTimerHz (40); }
    std::function<void (float, float)> onMove;

    void setPosition (float x, float y) { px = tx = x; py = ty = y; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b1a2c), b.getTopLeft(),
                                                 juce::Colour (0xff1a0f2e), b.getBottomRight(), false));
        g.fillRoundedRectangle (b, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.0f);

        for (int i = 1; i < 8; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            g.drawVerticalLine ((int) (b.getWidth() * i / 8), 0.0f, b.getHeight());
            g.drawHorizontalLine ((int) (b.getHeight() * i / 8), 0.0f, b.getWidth());
        }

        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawText ("DEEP",    getLocalBounds().reduced (12), juce::Justification::topLeft);
        g.drawText ("ROBOTIC", getLocalBounds().reduced (12), juce::Justification::topRight);
        g.drawText ("UNDERWATER", getLocalBounds().reduced (12), juce::Justification::bottomLeft);
        g.drawText ("ALIEN",   getLocalBounds().reduced (12), juce::Justification::bottomRight);

        // trail
        for (size_t i = 0; i < trail.size(); ++i)
        {
            const float t = (float) i / (float) trail.size();
            g.setColour (juce::Colour (0xff7fffd4).withAlpha (t * 0.35f));
            const float rad = 3.0f + 8.0f * t;
            g.fillEllipse (trail[i].x * b.getWidth() - rad, trail[i].y * b.getHeight() - rad,
                           rad * 2.0f, rad * 2.0f);
        }

        const float cx = px * b.getWidth(), cy = py * b.getHeight();
        const float pulse = 1.0f + 0.15f * std::sin (phase);
        g.setColour (juce::Colour (0xff7fffd4).withAlpha (0.18f));
        g.fillEllipse (cx - 26 * pulse, cy - 26 * pulse, 52 * pulse, 52 * pulse);
        g.setColour (juce::Colour (0xff7fffd4));
        g.fillEllipse (cx - 9, cy - 9, 18, 18);
        g.setColour (juce::Colours::white);
        g.fillEllipse (cx - 3, cy - 3, 6, 6);
    }

    void mouseDown (const juce::MouseEvent& e) override { setTarget (e); }
    void mouseDrag (const juce::MouseEvent& e) override { setTarget (e); }

private:
    void setTarget (const juce::MouseEvent& e)
    {
        tx = juce::jlimit (0.0f, 1.0f, e.position.x / (float) getWidth());
        ty = juce::jlimit (0.0f, 1.0f, e.position.y / (float) getHeight());
        if (onMove) onMove (tx, ty);
    }

    void timerCallback() override
    {
        px += (tx - px) * 0.35f;
        py += (ty - py) * 0.35f;
        phase += 0.2f;
        trail.push_back ({ px, py });
        if (trail.size() > 14) trail.erase (trail.begin());
        repaint();
    }

    float px = 0.5f, py = 0.5f, tx = 0.5f, ty = 0.5f, phase = 0.0f;
    std::vector<juce::Point<float>> trail;
};

class NXBUAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit NXBUAudioProcessorEditor (NXBUAudioProcessor&);
    ~NXBUAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    NXBUAudioProcessor& proc;
    NXBULook look;
    XYPad pad;

    std::vector<std::unique_ptr<juce::Slider>> knobs;
    std::vector<std::unique_ptr<juce::Label>> labels;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> atts;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NXBUAudioProcessorEditor)
};
