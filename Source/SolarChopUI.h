#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace solarchop_ui
{

// Brushed Champagne-Copper & Obsidian Hardware Palette (PixyDreams Audio)
namespace Colors
{
    inline const juce::Colour faceplateTop      { 0xffd7c2a3 };
    inline const juce::Colour faceplateMid      { 0xffc6ad8a };
    inline const juce::Colour faceplateBot      { 0xffad926f };
    inline const juce::Colour bevelLight        { 0xfff0e2cc };
    inline const juce::Colour bevelDark         { 0xff6e573e };
    inline const juce::Colour chassisRim        { 0xff261d15 };

    inline const juce::Colour oledBg            { 0xff0d0b0a };
    inline const juce::Colour oledBgAlt         { 0xff161210 };
    inline const juce::Colour oledBorder        { 0xff3b2d20 };
    inline const juce::Colour oledGrid          { 0x22d99b52 };

    inline const juce::Colour solarAmber        { 0xffffa63b };
    inline const juce::Colour solarGlow         { 0xffffc773 };
    inline const juce::Colour copperAccent      { 0xffd67a36 };
    inline const juce::Colour copperDeep        { 0xff9e4e1c };
    inline const juce::Colour emeraldLed        { 0xff3ee08e };
    inline const juce::Colour cyanLed           { 0xff49d6ff };
    inline const juce::Colour crimsonLed        { 0xffff5454 };

    inline const juce::Colour espressoText      { 0xff23170d };
    inline const juce::Colour espressoMuted     { 0xff5a4531 };
    inline const juce::Colour oledText          { 0xfff7e6ce };
    inline const juce::Colour oledSubText       { 0xffb39a7d };
}

class SolarHardwareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SolarHardwareLookAndFeel()
    {
        setColour(juce::ComboBox::backgroundColourId, Colors::oledBgAlt);
        setColour(juce::ComboBox::textColourId, Colors::oledText);
        setColour(juce::ComboBox::outlineColourId, Colors::bevelDark);
        setColour(juce::ComboBox::arrowColourId, Colors::solarAmber);

        setColour(juce::PopupMenu::backgroundColourId, Colors::oledBgAlt);
        setColour(juce::PopupMenu::textColourId, Colors::oledText);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Colors::copperDeep);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

        setColour(juce::TextEditor::backgroundColourId, Colors::oledBg);
        setColour(juce::TextEditor::textColourId, Colors::solarGlow);
        setColour(juce::TextEditor::outlineColourId, Colors::oledBorder);
        setColour(juce::TextEditor::focusedOutlineColourId, Colors::solarAmber);

        setColour(juce::Label::textColourId, Colors::espressoText);
    }

    static void drawBrushedFaceplate(juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        juce::ColourGradient grad(Colors::faceplateTop, bounds.getTopLeft(),
                                  Colors::faceplateBot, bounds.getBottomLeft(), false);
        grad.addColour(0.45, Colors::faceplateMid);
        g.setGradientFill(grad);
        g.fillRect(bounds);

        // Subtle horizontal brushed-metal grain
        juce::Random rng(4217);
        for (int y = static_cast<int>(bounds.getY()); y < static_cast<int>(bounds.getBottom()); y += 2)
        {
            float alpha = rng.nextFloat() * 0.035f;
            g.setColour((y % 4 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(alpha));
            g.drawHorizontalLine(y, bounds.getX(), bounds.getRight());
        }

        // Top highlight & bottom shadow bevel
        g.setColour(Colors::bevelLight.withAlpha(0.65f));
        g.drawHorizontalLine(static_cast<int>(bounds.getY()), bounds.getX(), bounds.getRight());
        g.setColour(Colors::bevelDark.withAlpha(0.75f));
        g.drawHorizontalLine(static_cast<int>(bounds.getBottom()) - 1, bounds.getX(), bounds.getRight());
    }

    static void drawRecessedOled(juce::Graphics& g, juce::Rectangle<float> bounds, float cornerRadius = 8.0f)
    {
        // Outer recessed bevel
        g.setColour(Colors::bevelDark.withAlpha(0.85f));
        g.fillRoundedRectangle(bounds.expanded(1.5f), cornerRadius + 1.5f);

        juce::ColourGradient bg(Colors::oledBg, bounds.getTopLeft(),
                                Colors::oledBgAlt, bounds.getBottomLeft(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(bounds, cornerRadius);

        // Inner top shadow for recessed depth
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), cornerRadius, 1.5f);

        // Subtle solar underglow border
        g.setColour(Colors::oledBorder);
        g.drawRoundedRectangle(bounds, cornerRadius, 1.0f);
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto r = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool isOn = button.getToggleState();
        const bool isPrimary = button.getProperties().getWithDefault("primary", false);

        if (isPrimary)
        {
            juce::Colour topCol = isOn ? Colors::solarGlow : Colors::solarAmber;
            juce::Colour botCol = isOn ? Colors::copperAccent : Colors::copperDeep;
            if (shouldDrawButtonAsHighlighted) topCol = topCol.brighter(0.12f);
            if (shouldDrawButtonAsDown) { topCol = topCol.darker(0.15f); botCol = botCol.darker(0.15f); }

            // Outer solar glow
            g.setColour(Colors::solarAmber.withAlpha(shouldDrawButtonAsHighlighted ? 0.35f : 0.22f));
            g.fillRoundedRectangle(r.expanded(2.0f), 7.5f);

            juce::ColourGradient grad(topCol, r.getTopLeft(), botCol, r.getBottomLeft(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(r, 6.0f);

            g.setColour(juce::Colours::white.withAlpha(0.35f));
            g.drawRoundedRectangle(r.reduced(0.5f), 5.5f, 1.0f);
            return;
        }

        // Standard 3D beveled brushed champagne-gold button
        juce::Colour topCol = isOn ? Colors::solarAmber.interpolatedWith(Colors::bevelLight, 0.35f)
                                   : Colors::faceplateTop.brighter(0.12f);
        juce::Colour botCol = isOn ? Colors::copperAccent
                                   : Colors::faceplateBot;

        if (backgroundColour.getAlpha() > 0 && backgroundColour != findColour(juce::TextButton::buttonColourId))
        {
            topCol = backgroundColour.brighter(0.15f);
            botCol = backgroundColour.darker(0.20f);
        }
        if (shouldDrawButtonAsHighlighted) topCol = topCol.brighter(0.08f);
        if (shouldDrawButtonAsDown) std::swap(topCol, botCol);

        g.setColour(Colors::chassisRim.withAlpha(0.45f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 6.0f);

        juce::ColourGradient grad(topCol, r.getTopLeft(), botCol, r.getBottomLeft(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(r, 6.0f);

        g.setColour(isOn ? Colors::solarGlow : Colors::bevelLight.withAlpha(0.7f));
        g.drawRoundedRectangle(r.reduced(0.5f), 5.5f, 1.0f);

        g.setColour(Colors::bevelDark.withAlpha(0.7f));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool /*shouldDrawButtonAsHighlighted*/,
                        bool /*shouldDrawButtonAsDown*/) override
    {
        const bool isPrimary = button.getProperties().getWithDefault("primary", false);
        const bool isDarkStyle = button.getProperties().getWithDefault("darkStyle", false);

        g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        if (isPrimary)
            g.setColour(Colors::chassisRim);
        else if (isDarkStyle)
            g.setColour(button.getToggleState() ? Colors::solarGlow : Colors::oledText);
        else
            g.setColour(Colors::espressoText);

        g.drawFittedText(button.getButtonText(),
                         button.getLocalBounds().reduced(6, 2),
                         juce::Justification::centred, 1);
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& /*slider*/) override
    {
        const float radius = juce::jmin(width, height) * 0.42f;
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        // Track arc
        juce::Path track;
        track.addCentredArc(cx, cy, radius + 4.5f, radius + 4.5f, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(Colors::chassisRim.withAlpha(0.55f));
        g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active solar amber arc
        juce::Path activeArc;
        activeArc.addCentredArc(cx, cy, radius + 4.5f, radius + 4.5f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(Colors::solarAmber);
        g.strokePath(activeArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Drop shadow
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillEllipse(cx - radius, cy - radius + 2.5f, radius * 2.0f, radius * 2.0f);

        // Knurled outer rim
        juce::ColourGradient bodyGrad(Colors::bevelLight, cx - radius * 0.6f, cy - radius * 0.6f,
                                      Colors::bevelDark, cx + radius * 0.7f, cy + radius * 0.7f, true);
        g.setGradientFill(bodyGrad);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Fluted ticks around rim
        g.setColour(Colors::chassisRim.withAlpha(0.35f));
        for (int i = 0; i < 16; ++i)
        {
            float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / 16.0f;
            g.drawLine(cx + std::cos(a) * (radius * 0.82f), cy + std::sin(a) * (radius * 0.82f),
                       cx + std::cos(a) * (radius * 0.98f), cy + std::sin(a) * (radius * 0.98f), 1.0f);
        }

        // Machined copper cap
        const float capR = radius * 0.74f;
        juce::ColourGradient capGrad(Colors::faceplateTop, cx - capR * 0.5f, cy - capR * 0.5f,
                                     Colors::copperDeep, cx + capR * 0.6f, cy + capR * 0.6f, true);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        // Glowing pointer notch
        juce::Path pointer;
        pointer.addRoundedRectangle(-1.8f, -capR + 2.0f, 3.6f, capR * 0.55f, 1.5f);
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(Colors::solarGlow);
        g.fillPath(pointer);
    }

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool /*isButtonDown*/,
                      int /*buttonX*/, int /*buttonY*/,
                      int /*buttonW*/, int /*buttonH*/,
                      juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        drawRecessedOled(g, r, 5.0f);

        // Dropdown chevron
        juce::Path arrow;
        const float ax = static_cast<float>(width) - 16.0f;
        const float ay = static_cast<float>(height) * 0.5f - 2.5f;
        arrow.addTriangle(ax, ay, ax + 9.0f, ay, ax + 4.5f, ay + 5.5f);
        g.setColour(box.isEnabled() ? Colors::solarAmber : Colors::oledSubText);
        g.fillPath(arrow);
    }
};

} // namespace solarchop_ui
