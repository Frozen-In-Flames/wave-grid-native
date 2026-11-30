#include <cstdio>
#include <cstring>

#include <juce_gui_basics/juce_gui_basics.h>

#include "MainComponent.h"
#include "RenderFixture.h"

/**
 * Wave Grid Native — entry point.
 *
 * Two modes share this one binary:
 * - `--render-fixture <spec.json> <out.wav> <sidecar.json>`: the
 *   offline render mode. It is handled here, before any GUI
 *   initialisation, so it runs with no display and no audio device.
 * - Otherwise: the JUCE standalone application.
 */
class WaveGridNativeApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Wave Grid Native"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override { mainWindow = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : juce::DocumentWindow (name,
                                    juce::Desktop::getInstance().getDefaultLookAndFeel()
                                        .findColour (juce::ResizableWindow::backgroundColourId),
                                    juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    std::unique_ptr<MainWindow> mainWindow;
};

static juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new WaveGridNativeApp();
}

int main (int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--render-fixture") == 0)
        {
            if (argc < i + 4)
            {
                std::fprintf (stderr, "usage: WaveGridNative --render-fixture <spec.json> <out.wav> <sidecar.json>\n");
                return 2;
            }
            return runRenderFixture (argv[i + 1], argv[i + 2], argv[i + 3]);
        }
    }

    juce::JUCEApplicationBase::createInstance = &juce_CreateApplication;
    return juce::JUCEApplicationBase::main (argc, (const char**) argv);
}
