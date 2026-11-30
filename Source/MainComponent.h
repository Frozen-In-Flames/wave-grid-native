#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Ambisonics.h"
#include "WaveGrid.h"

/**
 * FieldView — draws the actual grid pressure state (an image built
 * from WaveGrid::cur each refresh) and turns pointer input into
 * strikes and probe drags. Clicking the field strikes it; dragging
 * near a probe marker moves that probe.
 */
class FieldView : public juce::Component
{
public:
    std::function<void (double, double)> onStrike;
    std::function<void (int, double, double)> onProbeMove;

    void setFieldImage (juce::Image newImage) { fieldImage = std::move (newImage); repaint(); }
    void setGridSize (int newSize) { gridSize = newSize; }
    void setProbes (std::array<juce::Point<double>, 2> newProbes) { probes = newProbes; repaint(); }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    juce::Point<double> toCells (juce::Point<float> px) const;
    juce::Point<float> toPixels (juce::Point<double> cells) const;

    juce::Image fieldImage;
    int gridSize = 96;
    std::array<juce::Point<double>, 2> probes { juce::Point<double> (48, 48), juce::Point<double> (70, 30) };
    int draggedProbe = -1;
};

/**
 * MainComponent — the Wave Grid Native standalone application.
 *
 * JUCE's audio device layer drives the same DSP code the offline
 * renderer uses: one FDTD step per output sample, probe outputs
 * mixed and passed through the first-order ambisonic encoder and
 * the selected decode (stereo cardioid pair, or the generic
 * headphone decode) to the stereo device output. Excitation comes
 * from clicking the field, the Strike button, MIDI note-on input,
 * or a loaded audio stem injected one sample per step.
 *
 * The GUI is native JUCE components throughout. Nothing here loads
 * or embeds the Studio's web page.
 */
class MainComponent : public juce::Component,
                      public juce::AudioIODeviceCallback,
                      public juce::MidiInputCallback,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // MidiInputCallback
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

private:
    void timerCallback() override;
    void rebuildGrid (int newSize);
    void queueStrike (double x, double y, double amplitude);
    void refreshFieldImage();
    void updateDecodeReadout();
    void loadStem();
    void runSmokeSequenceIfRequested();

    // DSP state. The audio callback and the GUI share the grid under
    // gridLock; strikes and probe moves travel through atomics.
    wavegrid::WaveGrid grid;
    juce::CriticalSection gridLock;
    std::array<std::atomic<double>, 2> probeX { 48.0, 70.0 };
    std::array<std::atomic<double>, 2> probeY { 48.0, 30.0 };
    std::atomic<bool> strikePending { false };
    std::atomic<double> strikeX { 48.0 }, strikeY { 48.0 }, strikeAmp { 1.0 };
    std::atomic<double> azimuthDeg { 0.0 }, elevationDeg { 0.0 };
    std::atomic<int> decodeMode { 0 }; // 0 = stereo, 1 = headphone
    std::atomic<bool> stemArmed { false };
    std::atomic<long> audioCallbackCount { 0 }; // incremented once per audio callback block
    double smokePeakAfter400Steps = -1.0;       // GUI thread only, smoke mode
    juce::AudioBuffer<float> stemBuffer;
    int stemPos = 0; // audio thread only
    double currentSampleRate = 48000.0;

    // Decode state (audio thread only).
    double appliedGainL = 1.0, appliedGainR = 1.0;
    double appliedDelayL = 0.0, appliedDelayR = 0.0; // samples
    std::vector<float> delayLineL, delayLineR;
    int delayWrite = 0;
    juce::IIRFilter shelfL, shelfR;
    double lastAz = 1e9, lastEl = 1e9;
    int lastMode = -1;

    juce::AudioDeviceManager deviceManager;
    juce::AudioFormatManager formatManager;
    std::vector<std::unique_ptr<juce::MidiInput>> midiInputs;

    // GUI.
    FieldView fieldView;
    juce::ComboBox sizeBox, modeBox, sourceBox;
    juce::Slider courantSlider, dampingSlider, azimuthSlider, elevationSlider;
    juce::Label courantLabel, decodeLabel, stemLabel, titleLabel;
    juce::ToggleButton absorbingToggle { "Absorbing boundary (sponge)" };
    juce::TextButton strikeButton { "Strike" }, clearButton { "Clear field" }, loadStemButton { "Load stem..." };
    std::unique_ptr<juce::FileChooser> chooser;
    int refreshCounter = 0;
    bool smokeMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
