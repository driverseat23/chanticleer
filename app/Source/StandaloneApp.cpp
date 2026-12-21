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

namespace
{
juce::File getUserDataFolder()
{
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile)
               .getParentDirectory()
               .getChildFile ("Chanticleer data");
}

class ChanticleerStandaloneApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override           { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override        { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override                 { return true; }
    void anotherInstanceStarted (const juce::String&) override {}

    void initialise (const juce::String&) override
    {
        const auto folder = getUserDataFolder();
        folder.createDirectory();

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
                                                                      false);

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            pluginHolder = std::move (holder);
            return;
        }

        mainWindow = std::make_unique<juce::StandaloneFilterWindow> (
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
            std::move (holder));

        mainWindow->setVisible (true);
    }

    void shutdown() override
    {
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
