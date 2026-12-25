/*
    ZL Compressor as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. ZLCOMPRESSOR_HEADLESS leaves out
    the editor, which is ui.wasm (editor.cpp). sync.h lists what the two exchange beside parameters and states.
*/

#include "sync.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

#include <atomic>

namespace
{
using namespace zl_sync;

/** Runs on the main thread, while the audio thread may be processing. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& processor, std::uint8_t type, const void* payload, std::size_t size) override
    {
        auto& p = static_cast<PluginProcessor&> (processor);

        if (type == kFile)
        {
            files.receive (payload, size);
        }
        else if (Controls received {}; type == kControls && read (payload, size, received))
        {
            if (received.soloBand > zlp::kBandNum || ! std::isfinite (received.soloGain))
                return;
            pageControls = received;
            apply (p, received);
        }
        else if (type == kView)
        {
            const auto parameters = getViewParameters (p);
            View view (parameters.size());
            if (size != view.size() * sizeof (float))
                return;
            std::memcpy (view.data(), payload, size);

            for (size_t i = 0; i < view.size(); ++i)
                if (view[i] >= 0.0f && view[i] <= 1.0f && ! juce::exactlyEqual (view[i], parameters[i]->getValue()))
                {
                    parameters[i]->setValueNotifyingHost (view[i]);
                    pageEditedState = true;
                }
        }
    }

    void opened() override
    {
        files.forget();
        justOpened = true;
        pageControls = {};
        controls.numSoloGainResets = 0; // the page counts from the start
    }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        auto& p = static_cast<PluginProcessor&> (processor);
        auto& compressor = p.getCompressController();
        lastUpdate = juce::Time::getMillisecondCounter();

        if (justOpened)
        {
            if (! files.sendChanges ([&] (const auto& frame) { send (kFile, frame.data(), frame.size()); }, 1 << 20))
                return;
            send (kReady, nullptr, 0);
        }

        if (! pageIsOpen.exchange (true))
        {
            compressor.setMagAnalyzerOn (true);
            apply (p, pageControls); // again, if the host has only stopped for a while
        }

        const Engine engine { p.getSampleRate(), (uint32_t) p.getBlockSize(), compressor.getLUFSMatcherDiff() };
        if (std::exchange (justOpened, false) || std::memcmp (&engine, &sentEngine, sizeof (engine)) != 0)
        {
            std::memcpy (&sentEngine, &engine, sizeof (engine));
            send (kEngine, &engine, sizeof (engine));
        }

        sendAudio (compressor.getMagAnalyzerSender(), kLevels, send);
        sendAudio (p.getEqualizeController().getFFTAnalyzerSender(), kSpectrum, send);
    }

    bool needsMainThread (juce::AudioProcessor&) const noexcept override { return pageIsOpen.load (std::memory_order_relaxed); }

    /** The original's editor switches all this off when it closes. Nobody tells the module, but the updates stop. */
    void runMainThread (juce::AudioProcessor& processor) override
    {
        if (! pageIsOpen || juce::Time::getMillisecondCounter() - lastUpdate < 1000)
            return;

        pageIsOpen = false;
        auto& p = static_cast<PluginProcessor&> (processor);
        p.getCompressController().setMagAnalyzerOn (false);
        apply (p, {});
    }

private:
    void apply (PluginProcessor& p, const Controls& now)
    {
        auto& compressor = p.getCompressController();
        auto& equalizer = p.getEqualizeController();

        const auto before = std::exchange (controls, now);
        if (now.numSoloGainResets != before.numSoloGainResets)
            equalizer.resetSoloGain();
        if (! juce::exactlyEqual (now.soloGain, equalizer.getSoloGain()))
            equalizer.setSoloGain (now.soloGain);
        if (now.soloBand != before.soloBand)
            equalizer.setSoloBand (now.soloBand);
        if (now.loudnessMatchOn != before.loudnessMatchOn)
            compressor.setLUFSMatcherOn (now.loudnessMatchOn != 0);
        if (now.spectrumOn != before.spectrumOn)
            equalizer.setFFTAnalyzerON (now.spectrumOn != 0);
    }

    /** Takes what the engine has put into its FIFO, as the original's analyser threads do. */
    template <typename AnalyzerSender>
    void sendAudio (AnalyzerSender& sender, Frame type, const Sender& send)
    {
        if (! sender.getLock().try_lock())
            return;

        auto& fifo = sender.getAbstractFIFO();
        const auto numSamples = (size_t) fifo.getNumReady();
        const auto range = fifo.prepareToRead ((int) numSamples);

        AudioHeader header {};
        header.sampleRate = sender.getSampleRate();
        header.numSamples = (uint32_t) numSamples;
        std::fill (std::begin (header.channels), std::end (header.channels), AudioHeader::silent);
        const auto numChannels = 2 * sender.getSampleFIFOs().size();
        static_assert (2 * std::tuple_size_v<std::remove_reference_t<decltype (sender.getSampleFIFOs())>> <= AudioHeader::maxChannels);
        size_t numSent = 0;

        for (size_t c = 0; c < numChannels && numSamples > 0; ++c)
        {
            auto& samples = channels[c];
            samples.resize (numSamples);
            const auto* source = sender.getSampleFIFOs()[c / 2][c % 2].data();
            std::copy_n (source + range.start_index1, range.block_size1, samples.begin());
            std::copy_n (source + range.start_index2, range.block_size2, samples.begin() + range.block_size1);

            if (std::all_of (samples.begin(), samples.end(), [] (float s) { return juce::exactlyEqual (s, 0.0f); }))
                continue;
            header.channels[c] = AudioHeader::sent;
            for (size_t other = 0; other < c && header.channels[c] == AudioHeader::sent; ++other)
                if (header.channels[other] == AudioHeader::sent && samples == channels[other])
                    header.channels[c] = (uint8_t) other;
            numSent += header.channels[c] == AudioHeader::sent ? 1 : 0;
        }

        fifo.finishRead ((int) numSamples);
        sender.getLock().unlock();
        if (numSamples == 0)
            return;

        frame.resize (sizeof (header) + numSent * numSamples * sizeof (float));
        std::memcpy (frame.data(), &header, sizeof (header));
        auto* destination = frame.data() + sizeof (header);
        for (size_t c = 0; c < numChannels; ++c)
            if (header.channels[c] == AudioHeader::sent)
            {
                std::memcpy (destination, channels[c].data(), numSamples * sizeof (float));
                destination += numSamples * sizeof (float);
            }
        send (type, frame.data(), frame.size());
    }

    wclap_juce::FileSync files { getUserFolder() };
    Engine sentEngine {};
    Controls controls, pageControls; // what the engine has, and what the page has asked for
    std::array<std::vector<float>, AudioHeader::maxChannels> channels;
    std::vector<uint8_t> frame;
    std::atomic<bool> pageIsOpen { false };
    uint32_t lastUpdate = 0;
    bool justOpened = false;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_COMPRESSOR, nullptr };

    static const PluginInfo info {
        "com.zlaudio.plugins.ZLCompressor", // the original's bundle id is the same for several plugins
        JucePlugin_Name,
        JucePlugin_Manufacturer,
        "https://github.com/ZL-Audio/ZLCompressor",
        JucePlugin_VersionString,
        "Compressor with an equalizer in its sidechain",
        features,
        "/ui/index.html",
        (std::uint32_t) zlstate::PWindowW::kDefaultV,
        (std::uint32_t) zlstate::PWindowH::kDefaultV
    };

    return info;
}
