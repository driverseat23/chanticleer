// Start-up for the standalone .exe.
//
// JUCE's built-in standalone start-up saves its settings (audio device and so on)
// in the user's AppData folder. CLAUDE.md rule 5 says user data lives in a folder
// next to the .exe, so the app runs portably from a USB stick. This file is a copy
// of JUCE's own start-up with only that one change: settings go to
// "Chanticleer data\Chanticleer.settings" beside Chanticleer.exe.

#include <juce_core/system/juce_TargetPlatform.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "PluginProcessor.h"

namespace
{
// True if we can create the folder and write a file inside it.
bool isWritableFolder (const juce::File& folder)
{
    if (! folder.createDirectory().wasOk())
        return false;

    const auto probe = folder.getNonexistentChildFile ("write-test", ".tmp", false);
    const bool ok = probe.replaceWithText ("ok");
    probe.deleteFile();
    return ok;
}

// The "Chanticleer data" folder next to the .exe. If that place can't be written
// (a read-only USB stick, Program Files), fall back to Documents (spec P5).
juce::File getUserDataFolder()
{
    const auto besideExe = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                               .getParentDirectory()
                               .getChildFile ("Chanticleer data");

    if (isWritableFolder (besideExe))
        return besideExe;

    const auto inDocuments = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                 .getChildFile ("Chanticleer data");
    inDocuments.createDirectory();
    return inDocuments;
}

class ChanticleerStandaloneApp final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override           { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override        { return JucePlugin_VersionString; }

    // One copy at a time: two copies would fight over the audio device and the settings file.
    bool moreThanOneInstanceAllowed() override                 { return false; }

    void anotherInstanceStarted (const juce::String&) override
    {
        if (mainWindow != nullptr)
            mainWindow->toFront (true);
    }

    void initialise (const juce::String&) override
    {
        const auto folder = getUserDataFolder();

        juce::PropertiesFile::Options options;
        options.applicationName = JucePlugin_Name;
        options.filenameSuffix = ".settings";
        options.storageFormat = juce::PropertiesFile::storeAsXML;

        settings = std::make_unique<juce::PropertiesFile> (folder.getChildFile ("Chanticleer.settings"), options);

        auto holder = std::make_unique<juce::StandalonePluginHolder> (settings.get(),
                                                                      false,
                                                                      juce::String {},
                                                                      nullptr,
                                                                      juce::Array<juce::StandalonePluginHolder::PluginInOuts> {},
                                                                      true); // a plugged-in MIDI keyboard plays the pads

        // Named songs go in "Chanticleer data\Songs" (P5). The last state, song
        // included, was already restored from the settings file by the holder.
        if (auto* processor = dynamic_cast<ChanticleerProcessor*> (holder->processor.get()))
            processor->setSongsFolder (folder.getChildFile ("Songs"));

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            pluginHolder = std::move (holder);
            return;
        }

        mainWindow = std::make_unique<juce::StandaloneFilterWindow> (
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
            std::move (holder));

        // A normal Windows title bar with minimise, maximise and close buttons.
        mainWindow->setUsingNativeTitleBar (true);
        mainWindow->setTitleBarButtonsRequired (juce::DocumentWindow::allButtons, false);
        mainWindow->setResizable (true, false);

        mainWindow->setVisible (true);
        timerCallback();
        startTimer (1000);
    }

    void shutdown() override
    {
        stopTimer();
        pluginHolder = nullptr;
        mainWindow = nullptr;

        if (settings != nullptr)
            settings->saveIfNeeded();

        settings = nullptr;
    }

    void systemRequestedQuit() override
    {
        if (pluginHolder != nullptr)
            pluginHolder->savePluginState();

        if (mainWindow != nullptr)
            mainWindow->pluginHolder->savePluginState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay (100, []
            {
                if (auto* app = juce::JUCEApplicationBase::getInstance())
                    app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

private:
    // Recording needs to know how long the sound card takes to play a sound, which
    // changes when another sound card is plugged in.
    void timerCallback() override
    {
        if (mainWindow == nullptr || mainWindow->pluginHolder == nullptr)
            return;
        auto& holder = *mainWindow->pluginHolder;
        if (auto* processor = dynamic_cast<ChanticleerProcessor*> (holder.processor.get()))
            if (auto* device = holder.deviceManager.getCurrentAudioDevice())
                processor->setOutputLatency (device->getOutputLatencyInSamples());
    }

    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::StandaloneFilterWindow> mainWindow;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
};
} // namespace

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new ChanticleerStandaloneApp();
}

#endif
