#include "KitLoader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include "FactoryKits.h"

#include <map>

namespace
{
// Packed files are found by their original file name. Only one factory kit is
// packed so far; when a second arrives, the names will need the kit id in them.
const char* findResource (const juce::String& fileName, int& size)
{
    for (int i = 0; i < FactoryKits::namedResourceListSize; ++i)
        if (fileName == FactoryKits::originalFilenames[i])
            return FactoryKits::getNamedResource (FactoryKits::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

bool decodeWav (const char* data, int size, std::vector<float>& out, double& sampleRate)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (
        wav.createReaderFor (new juce::MemoryInputStream (data, static_cast<size_t> (size), false), true));
    if (reader == nullptr || reader->lengthInSamples <= 1 || reader->numChannels < 1)
        return false;

    const auto length = static_cast<int> (reader->lengthInSamples);
    juce::AudioBuffer<float> buffer (1, length);
    if (! reader->read (&buffer, 0, length, 0, true, false))
        return false;

    out.assign (buffer.getReadPointer (0), buffer.getReadPointer (0) + length);
    sampleRate = reader->sampleRate;
    return true;
}
} // namespace

std::unique_ptr<chanticleer::DrumKit> loadFactoryKit()
{
    int size = 0;
    const char* kitData = findResource ("kit.json", size);
    if (kitData == nullptr)
        return nullptr;

    const auto json = juce::JSON::parse (juce::String::fromUTF8 (kitData, size));
    auto* pads = json.getProperty ("pads", juce::var()).getArray();
    if (pads == nullptr)
        return nullptr;

    auto kit = std::make_unique<chanticleer::DrumKit>();
    kit->id = json.getProperty ("id", "").toString().toStdString();
    kit->name = json.getProperty ("name", "").toString().toStdString();

    std::map<juce::String, int> chokeGroups;

    for (const auto& padJson : *pads)
    {
        chanticleer::DrumPad pad;
        const auto name = padJson.getProperty ("pad", "").toString();
        pad.name = name.toStdString();
        pad.gain = juce::Decibels::decibelsToGain (static_cast<float> (padJson.getProperty ("level_db", 0.0)));

        const auto choke = padJson.getProperty ("choke_group", juce::var());
        if (choke.isString())
        {
            const auto it = chokeGroups.find (choke.toString());
            pad.chokeGroup = it != chokeGroups.end() ? it->second : static_cast<int> (chokeGroups.size());
            chokeGroups.emplace (choke.toString(), pad.chokeGroup);
        }

        for (int k = 1;; ++k)
        {
            const char* wavData = findResource (name + "-rr" + juce::String (k) + ".wav", size);
            if (wavData == nullptr)
                break;

            std::vector<float> samples;
            double rate = 48000.0;
            if (! decodeWav (wavData, size, samples, rate))
                return nullptr;
            kit->sampleRate = rate;
            pad.variations.push_back (std::move (samples));
        }

        if (pad.variations.empty())
            return nullptr;

        kit->pads.push_back (std::move (pad));
    }

    return kit;
}
