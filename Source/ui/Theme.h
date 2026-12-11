#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// ECHOSCAPE colours: dark MPC-style base with hyperpop accents.
namespace Theme
{
    const juce::Colour bg       { 0xff101014 };
    const juce::Colour panel    { 0xff1a1a21 };
    const juce::Colour cell     { 0xff262630 };
    const juce::Colour text     { 0xffeeeef5 };
    const juce::Colour textDim  { 0xff8a8a9a };
    const juce::Colour accent   { 0xffff5fd2 };   // pink
    const juce::Colour accent2  { 0xff5ff3ff };   // cyan
    const juce::Colour folder   { 0xffffc75f };
    const juce::Colour reverse  { 0xff8f7bff };
    const juce::Colour stutter  { 0xffffa04d };

    inline juce::Font font (float size, bool bold = false)
    {
       #if JUCE_MAJOR_VERSION >= 8
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
       #else
        return juce::Font (size, bold ? juce::Font::bold : juce::Font::plain);
       #endif
    }

    inline void apply (juce::LookAndFeel_V4& lf)
    {
        lf.setColourScheme ({ bg, panel, panel, textDim, text, accent, text, cell, text });
        lf.setColour (juce::TextButton::buttonColourId, cell);
        lf.setColour (juce::TextButton::buttonOnColourId, accent);
        lf.setColour (juce::TextButton::textColourOffId, text);
        lf.setColour (juce::ComboBox::backgroundColourId, cell);
        lf.setColour (juce::Slider::rotarySliderFillColourId, accent);
        lf.setColour (juce::Slider::thumbColourId, accent2);
        lf.setColour (juce::TextEditor::backgroundColourId, cell);
        lf.setColour (juce::ToggleButton::tickColourId, accent);
    }
}
