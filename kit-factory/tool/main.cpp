// Chanticleer Kit Factory: renders factory sounds from recipe files.
//
// Usage:
//   ChanticleerKitFactory <recipes dir> <out dir> [--kit <kit id>] [--round-robins] [--metrics <file.json>]
//
// Writes <out dir>/<kit id>/<pad>-rr<k>.wav (48 kHz, 24-bit, mono) for each pad, and
// optionally a JSON file of measurements per render (test T3). Rendered audio
// belongs in out/, which Git ignores (CLAUDE.md rule 2).

#include <juce_core/juce_core.h>

#include "chanticleer/kitfactory/Models.h"

#include <cmath>
#include <iostream>

using namespace chanticleer::kitfactory;

namespace
{
juce::String getString (const juce::var& obj, const char* key)
{
    return obj.getProperty (key, juce::var()).toString();
}

Recipe parseRecipe (const juce::File& file)
{
    const auto json = juce::JSON::parse (file);
    if (! json.isObject())
        throw std::invalid_argument (file.getFullPathName().toStdString() + ": not valid JSON");
    if (getString (json, "format") != "chanticleer-recipe" || static_cast<int> (json.getProperty ("version", 0)) != 1)
        throw std::invalid_argument (file.getFullPathName().toStdString() + ": not a version 1 recipe");

    Recipe r;
    r.id = getString (json, "id").toStdString();
    r.pad = getString (json, "pad").toStdString();
    r.model = getString (json, "model").toStdString();
    r.seed = static_cast<std::uint64_t> (static_cast<juce::int64> (json.getProperty ("seed", 0)));

    if (auto* params = json.getProperty ("params", juce::var()).getDynamicObject())
    {
        for (const auto& p : params->getProperties())
        {
            const auto name = p.name.toString().toStdString();
            if (p.value.isArray())
            {
                std::vector<double> values;
                for (const auto& v : *p.value.getArray())
                    values.push_back (static_cast<double> (v));
                r.lists[name] = values;
            }
            else if (p.value.isDouble() || p.value.isInt() || p.value.isInt64())
            {
                r.numbers[name] = static_cast<double> (p.value);
            }
        }
    }

    if (auto* chain = json.getProperty ("chain", juce::var()).getArray())
    {
        for (const auto& step : *chain)
        {
            Stage stage;
            stage.name = getString (step, "stage").toStdString();
            if (auto* settings = step.getDynamicObject())
                for (const auto& p : settings->getProperties())
                    if (p.value.isDouble() || p.value.isInt() || p.value.isInt64())
                        stage.numbers[p.name.toString().toStdString()] = static_cast<double> (p.value);
            r.chain.push_back (stage);
        }
    }

    const auto variations = json.getProperty ("variations", juce::var());
    r.roundRobins = juce::jmax (1, static_cast<int> (variations.getProperty ("round_robins", 1)));
    const auto drift = variations.getProperty ("drift", juce::var());
    if (drift.isObject())
        r.drift = Drift { static_cast<double> (drift.getProperty ("tune_pct", 0.0)),
                          static_cast<double> (drift.getProperty ("decay_pct", 0.0)),
                          static_cast<double> (drift.getProperty ("pulse_pct", 0.0)) };
    return r;
}

// 24-bit mono WAV, written like the Python reference's write_wav24().
void writeWav24 (const juce::File& file, const Signal& x)
{
    juce::MemoryOutputStream data;
    for (double v : x)
    {
        const double clipped = juce::jlimit (-1.0, 1.0, v);
        const auto sample = static_cast<juce::int32> (clipped * 8388607.0); // truncates like numpy astype
        data.writeByte (static_cast<char> (sample & 0xff));
        data.writeByte (static_cast<char> ((sample >> 8) & 0xff));
        data.writeByte (static_cast<char> ((sample >> 16) & 0xff));
    }

    juce::MemoryOutputStream wav;
    const auto dataSize = static_cast<int> (data.getDataSize());
    wav.write ("RIFF", 4);
    wav.writeInt (36 + dataSize);
    wav.write ("WAVEfmt ", 8);
    wav.writeInt (16);
    wav.writeShort (1);            // PCM
    wav.writeShort (1);            // mono
    wav.writeInt (48000);
    wav.writeInt (48000 * 3);
    wav.writeShort (3);
    wav.writeShort (24);
    wav.write ("data", 4);
    wav.writeInt (dataSize);
    wav.write (data.getData(), data.getDataSize());

    file.getParentDirectory().createDirectory();
    if (! file.replaceWithData (wav.getData(), wav.getDataSize()))
        throw std::runtime_error ("could not write " + file.getFullPathName().toStdString());
}

double round1 (double v) { return std::round (v * 10.0) / 10.0; }

int run (const juce::StringArray& args)
{
    juce::StringArray positional;
    juce::String onlyKit, metricsPath;
    bool allRoundRobins = false;

    for (int i = 0; i < args.size(); ++i)
    {
        if (args[i] == "--kit" && i + 1 < args.size()) onlyKit = args[++i];
        else if (args[i] == "--metrics" && i + 1 < args.size()) metricsPath = args[++i];
        else if (args[i] == "--round-robins") allRoundRobins = true;
        else positional.add (args[i]);
    }

    if (positional.size() != 2)
    {
        std::cerr << "Usage: ChanticleerKitFactory <recipes dir> <out dir> [--kit <id>] [--round-robins] [--metrics <file.json>]\n";
        return 2;
    }

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto recipesDir = cwd.getChildFile (positional[0]);
    const auto outDir = cwd.getChildFile (positional[1]);

    auto kitFiles = recipesDir.findChildFiles (juce::File::findFiles, true, "kit.json");
    kitFiles.sort();

    auto* report = new juce::DynamicObject();
    int rendered = 0;

    for (const auto& kitFile : kitFiles)
    {
        const auto kit = juce::JSON::parse (kitFile);
        const auto kitId = getString (kit, "id");
        if (onlyKit.isNotEmpty() && kitId != onlyKit)
            continue;

        if (auto* pads = kit.getProperty ("pads", juce::var()).getArray())
        {
            for (const auto& pad : *pads)
            {
                const auto recipe = parseRecipe (kitFile.getSiblingFile (getString (pad, "recipe")));
                if (! isSupported (recipe))
                {
                    std::cerr << "Skipping " << recipe.id << ": its model (" << recipe.model << ") or a stage in its chain is not ported to C++ yet\n";
                    continue;
                }

                const int count = allRoundRobins ? recipe.roundRobins : 1;
                for (int k = 0; k < count; ++k)
                {
                    const auto x = renderRecipe (recipe, k);
                    const auto name = getString (pad, "pad") + "-rr" + juce::String (k + 1);
                    writeWav24 (outDir.getChildFile (kitId).getChildFile (name + ".wav"), x);

                    const auto m = measure (x);
                    auto* entry = new juce::DynamicObject();
                    entry->setProperty ("peak_dbfs", round1 (m.peakDbfs));
                    entry->setProperty ("decay_to_-40dB_ms", m.decayToMinus40DbMs);
                    entry->setProperty ("level_at_end_db", round1 (m.levelAtEndDb));
                    entry->setProperty ("spectral_centroid_hz", juce::roundToInt (m.spectralCentroidHz));
                    entry->setProperty ("length_ms", m.lengthMs);
                    report->setProperty (kitId + "/" + name, juce::var (entry));
                    ++rendered;
                }
            }
        }
    }

    const auto json = juce::JSON::toString (juce::var (report));
    std::cout << json << "\n";
    if (metricsPath.isNotEmpty())
        cwd.getChildFile (metricsPath).replaceWithText (json);

    std::cerr << "Rendered " << rendered << " sounds into " << outDir.getFullPathName() << "\n";
    return rendered > 0 ? 0 : 1;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    try
    {
        return run (args);
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
