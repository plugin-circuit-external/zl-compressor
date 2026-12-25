/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters and states. Both hold a complete
    PluginProcessor, but the editor's never plays.

        file        both           the user's files in the original's folder: settings (ui.xml) and presets, see
                                   wclap_juce/file_sync.h. To the module when the user changes them, back when a page opens
        ready       module -> UI   empty, when a page opens, after the files
        engine      module -> UI   Engine: sample rate, block size and the learned loudness, when it changes
        levels      module -> UI   AudioHeader and samples: what the curves and meters read, while audio runs
        spectrum    module -> UI   the same for the analyser of the sidechain's equaliser, while that is open
        controls    UI -> module   Controls: what the panels set directly in the engine
        view        UI -> module   na_parameters_, the values in the state that aren't parameters of the host

    Everything here runs on the main thread.
*/

#pragma once

#include "PluginProcessor.hpp"

#include <wclap_juce/file_sync.h>
#include <wclap_juce/protocol.h>

#include <cstring>

namespace zl_sync
{
enum Frame : uint8_t
{
    kFile = juce::webclap::protocol::firstPluginType,
    kReady,
    kEngine,
    kLevels,
    kSpectrum,
    kControls,
    kView
};

struct Engine
{
    double sampleRate; // 0 before the plugin is activated
    uint32_t maxBlockSize;
    float loudnessDifference;
};

/** Followed by the samples (float) of every channel that is `sent`. */
struct AudioHeader
{
    static constexpr uint32_t maxChannels = 8; // stereo: before, compressed, after the gain, sidechain. The spectrum has two
    static constexpr uint8_t silent = 0xff, sent = 0xfe; // or the number of an earlier channel that is the same

    double sampleRate;
    uint32_t numSamples;
    uint8_t channels[maxChannels];
    uint8_t unused[4];
};

struct Controls
{
    double soloGain = 0.0;
    uint32_t soloBand = zlp::kBandNum; // none
    uint32_t numSoloGainResets = 0;
    uint32_t loudnessMatchOn = 0, spectrumOn = 0;

    bool operator== (const Controls&) const = default;
};

/** False if the frame is damaged. */
template <typename T>
bool read (const void* data, size_t size, T& value)
{
    static_assert (std::is_trivially_copyable_v<T>);
    if (size != sizeof (T))
        return false;
    std::memcpy (&value, data, sizeof (T));
    return true;
}

using View = std::vector<float>;

/** na_parameters_ in the order both sides create them, without the settings (state_), which hang on the same processor. */
inline std::vector<juce::RangedAudioParameter*> getViewParameters (PluginProcessor& p)
{
    std::vector<juce::RangedAudioParameter*> parameters;
    for (auto* parameter : p.na_parameters_.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
            ranged != nullptr && p.na_parameters_.getParameter (ranged->paramID) == ranged)
            parameters.push_back (ranged);
    return parameters;
}

/** The original's, see state/property.hpp and preset_browser.cpp. */
inline juce::File getUserFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ZL Audio").getChildFile (JucePlugin_Name);
}
} // namespace zl_sync
