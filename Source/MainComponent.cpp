#include "MainComponent.h"

#include <cmath>

// ---------------------------------------------------------------------------
// FieldView
// ---------------------------------------------------------------------------
juce::Point<double> FieldView::toCells (juce::Point<float> px) const
{
    const auto b = getLocalBounds().toFloat();
    return { (double) (px.x / std::max (1.0f, b.getWidth())) * gridSize,
             (double) (px.y / std::max (1.0f, b.getHeight())) * gridSize };
}

juce::Point<float> FieldView::toPixels (juce::Point<double> cells) const
{
    const auto b = getLocalBounds().toFloat();
    return { (float) (cells.x / gridSize) * b.getWidth(),
             (float) (cells.y / gridSize) * b.getHeight() };
}

void FieldView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0a0e14));
    if (fieldImage.isValid())
        g.drawImage (fieldImage, getLocalBounds().toFloat(),
                     juce::RectanglePlacement::stretchToFit);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    for (int i = 0; i < 2; ++i)
    {
        const auto px = toPixels (probes[(std::size_t) i]);
        g.drawEllipse (px.x - 7.0f, px.y - 7.0f, 14.0f, 14.0f, 2.0f);
        g.drawText (i == 0 ? "A" : "B", (int) px.x - 10, (int) px.y - 22, 20, 14,
                    juce::Justification::centred);
    }
}

void FieldView::mouseDown (const juce::MouseEvent& e)
{
    const auto cells = toCells (e.position);
    draggedProbe = -1;
    for (int i = 0; i < 2; ++i)
    {
        if (toPixels (probes[(std::size_t) i]).getDistanceFrom (e.position) < 16.0f)
        {
            draggedProbe = i;
            if (onProbeMove != nullptr)
                onProbeMove (i, cells.x, cells.y);
            return;
        }
    }
    if (onStrike != nullptr)
        onStrike (cells.x, cells.y);
}

void FieldView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggedProbe >= 0 && onProbeMove != nullptr)
    {
        const auto cells = toCells (e.position);
        onProbeMove (draggedProbe, cells.x, cells.y);
    }
}

void FieldView::mouseUp (const juce::MouseEvent&)
{
    draggedProbe = -1;
}

// ---------------------------------------------------------------------------
// MainComponent
// ---------------------------------------------------------------------------
MainComponent::MainComponent()
{
    formatManager.registerBasicFormats();

    titleLabel.setText ("Wave Grid Native: finite-difference wave grid + first-order ambisonic panner (JUCE application)",
                        juce::dontSendNotification);
    titleLabel.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    addAndMakeVisible (titleLabel);
    addAndMakeVisible (fieldView);

    sizeBox.addItemList ({ "64 x 64", "96 x 96", "128 x 128" }, 1);
    sizeBox.setSelectedId (2, juce::dontSendNotification);
    sizeBox.onChange = [this] { rebuildGrid (sizeBox.getSelectedId() == 1 ? 64 : sizeBox.getSelectedId() == 3 ? 128 : 96); };
    addAndMakeVisible (sizeBox);

    courantSlider.setRange (0.05, 0.99, 0.001);
    courantSlider.setValue (0.5, juce::dontSendNotification);
    courantSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    courantSlider.onValueChange = [this]
    {
        const juce::ScopedLock sl (gridLock);
        grid.setCourant (courantSlider.getValue());
    };
    addAndMakeVisible (courantSlider);
    addAndMakeVisible (courantLabel);

    dampingSlider.setRange (0.0, 0.05, 0.0005);
    dampingSlider.setValue (0.002, juce::dontSendNotification);
    dampingSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    dampingSlider.onValueChange = [this]
    {
        const juce::ScopedLock sl (gridLock);
        grid.damping = dampingSlider.getValue();
    };
    addAndMakeVisible (dampingSlider);

    absorbingToggle.onClick = [this]
    {
        const juce::ScopedLock sl (gridLock);
        grid.boundary = absorbingToggle.getToggleState() ? wavegrid::BoundaryMode::absorbing
                                                         : wavegrid::BoundaryMode::reflective;
    };
    addAndMakeVisible (absorbingToggle);

    strikeButton.onClick = [this] { queueStrike (grid.getSize() / 2.0, grid.getSize() / 2.0, 1.0); };
    addAndMakeVisible (strikeButton);
    clearButton.onClick = [this]
    {
        const juce::ScopedLock sl (gridLock);
        grid.reset();
    };
    addAndMakeVisible (clearButton);

    sourceBox.addItemList ({ "Excitation: trigger / MIDI", "Excitation: loaded stem (looped)" }, 1);
    sourceBox.setSelectedId (1, juce::dontSendNotification);
    sourceBox.onChange = [this] { stemArmed = sourceBox.getSelectedId() == 2 && stemBuffer.getNumSamples() > 0; };
    addAndMakeVisible (sourceBox);
    loadStemButton.onClick = [this] { loadStem(); };
    addAndMakeVisible (loadStemButton);
    stemLabel.setText ("No stem loaded", juce::dontSendNotification);
    addAndMakeVisible (stemLabel);

    azimuthSlider.setRange (-180.0, 180.0, 0.5);
    azimuthSlider.setValue (0.0, juce::dontSendNotification);
    azimuthSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    azimuthSlider.onValueChange = [this] { azimuthDeg = azimuthSlider.getValue(); updateDecodeReadout(); };
    addAndMakeVisible (azimuthSlider);

    elevationSlider.setRange (-90.0, 90.0, 0.5);
    elevationSlider.setValue (0.0, juce::dontSendNotification);
    elevationSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    elevationSlider.onValueChange = [this] { elevationDeg = elevationSlider.getValue(); updateDecodeReadout(); };
    addAndMakeVisible (elevationSlider);

    modeBox.addItemList ({ "Stereo decode (cardioid pair at +/-30 deg)",
                           "Headphone decode (generic: +/-65 deg pair, fixed ITD and shelf)" }, 1);
    modeBox.setSelectedId (1, juce::dontSendNotification);
    modeBox.onChange = [this] { decodeMode = modeBox.getSelectedId() - 1; updateDecodeReadout(); };
    addAndMakeVisible (modeBox);
    addAndMakeVisible (decodeLabel);

    fieldView.onStrike = [this] (double x, double y) { queueStrike (x, y, 1.0); };
    fieldView.onProbeMove = [this] (int i, double x, double y)
    {
        probeX[(std::size_t) i] = x;
        probeY[(std::size_t) i] = y;
        fieldView.setProbes ({ juce::Point<double> (probeX[0].load(), probeY[0].load()),
                               juce::Point<double> (probeX[1].load(), probeY[1].load()) });
    };
    fieldView.setGridSize (grid.getSize());

    // MIDI input: open every available device (none exist in the
    // build sandbox; on a real machine any connected device works).
    for (const auto& device : juce::MidiInput::getAvailableDevices())
    {
        auto input = juce::MidiInput::openDevice (device.identifier, this);
        if (input != nullptr)
        {
            input->start();
            midiInputs.push_back (std::move (input));
        }
    }

    updateDecodeReadout();
    setSize (980, 660);

    deviceManager.initialiseWithDefaultDevices (0, 2);
    deviceManager.addAudioCallback (this);

    startTimerHz (30);
    runSmokeSequenceIfRequested();
}

MainComponent::~MainComponent()
{
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    for (auto& input : midiInputs)
        input->stop();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff11151c));
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (12);
    titleLabel.setBounds (area.removeFromTop (24));
    area.removeFromTop (8);
    auto controls = area.removeFromRight (330);
    fieldView.setBounds (area.reduced (0, 0).withHeight (std::min (area.getHeight(), area.getWidth())));

    auto row = [&controls] (int h) { return controls.removeFromTop (h); };
    sizeBox.setBounds (row (28)); controls.removeFromTop (6);
    courantSlider.setBounds (row (28)); controls.removeFromTop (2);
    courantLabel.setBounds (row (20)); controls.removeFromTop (6);
    dampingSlider.setBounds (row (28)); controls.removeFromTop (6);
    absorbingToggle.setBounds (row (26)); controls.removeFromTop (6);
    auto buttons = row (30);
    strikeButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 3));
    buttons.removeFromLeft (6);
    clearButton.setBounds (buttons);
    controls.removeFromTop (10);
    sourceBox.setBounds (row (28)); controls.removeFromTop (6);
    loadStemButton.setBounds (row (28)); controls.removeFromTop (2);
    stemLabel.setBounds (row (20)); controls.removeFromTop (10);
    azimuthSlider.setBounds (row (28)); controls.removeFromTop (6);
    elevationSlider.setBounds (row (28)); controls.removeFromTop (6);
    modeBox.setBounds (row (28)); controls.removeFromTop (2);
    decodeLabel.setBounds (row (40));
}

void MainComponent::rebuildGrid (int newSize)
{
    const juce::ScopedLock sl (gridLock);
    wavegrid::WaveGridOptions opts;
    opts.size = newSize;
    opts.courant = grid.getCourant();
    opts.damping = grid.damping;
    opts.boundary = grid.boundary;
    grid = wavegrid::WaveGrid (opts);
    fieldView.setGridSize (newSize);
}

void MainComponent::queueStrike (double x, double y, double amplitude)
{
    strikeX = x;
    strikeY = y;
    strikeAmp = amplitude;
    strikePending = true;
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    if (message.isNoteOn())
    {
        const double frac = juce::jlimit (0.0, 1.0, message.getNoteNumber() / 127.0);
        queueStrike (frac * (grid.getSize() - 1), grid.getSize() / 2.0,
                     juce::jlimit (0.1, 1.0, (double) message.getVelocity() / 127.0));
    }
}

void MainComponent::loadStem()
{
    chooser = std::make_unique<juce::FileChooser> ("Load an audio stem", juce::File(), "*.wav;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file == juce::File())
            return;
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr)
        {
            stemLabel.setText ("Could not read that file", juce::dontSendNotification);
            return;
        }
        stemBuffer.setSize (1, (int) reader->lengthInSamples);
        reader->read (&stemBuffer, 0, (int) reader->lengthInSamples, 0, true, reader->numChannels > 1);
        stemPos = 0;
        stemLabel.setText ("Stem loaded: " + file.getFileName()
                               + " (" + juce::String (stemBuffer.getNumSamples()) + " samples)",
                           juce::dontSendNotification);
        stemArmed = sourceBox.getSelectedId() == 2;
    });
}

void MainComponent::updateDecodeReadout()
{
    const double az = azimuthDeg.load(), el = elevationDeg.load();
    juce::String text;
    if (decodeMode.load() == 0)
    {
        const auto s = ambisonics::decodeStereoGains (az, el);
        text = "Stereo decode gains: L " + juce::String (s.left, 3) + "  R " + juce::String (s.right, 3);
    }
    else
    {
        const auto b = ambisonics::binauralDecode (az, el);
        text = "Headphone decode: L " + juce::String (b.leftGain, 3) + "  R " + juce::String (b.rightGain, 3)
             + ", ITD L " + juce::String (b.leftDelaySec * 1000.0, 2) + " ms / R "
             + juce::String (b.rightDelaySec * 1000.0, 2) + " ms, shelf L "
             + juce::String (b.leftShelfDb, 1) + " dB / R " + juce::String (b.rightShelfDb, 1) + " dB";
    }
    decodeLabel.setText (text, juce::dontSendNotification);

    const juce::ScopedLock sl (gridLock);
    courantLabel.setText ("Applied Courant: " + juce::String (grid.getCourant(), 4)
                              + (grid.courantClamped ? " (request clamped to the stability limit)" : ""),
                          juce::dontSendNotification);
}

void MainComponent::refreshFieldImage()
{
    std::vector<float> field;
    int n = 0;
    {
        const juce::ScopedLock sl (gridLock);
        field = grid.cur;
        n = grid.getSize();
    }
    juce::Image image (juce::Image::RGB, n, n, false);
    juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < n; ++y)
    {
        for (int x = 0; x < n; ++x)
        {
            const float v = field[(std::size_t) y * (std::size_t) n + (std::size_t) x];
            const float a = juce::jlimit (0.0f, 1.0f, std::abs (v));
            juce::Colour c;
            if (v >= 0)
                c = juce::Colour::fromRGB ((juce::uint8) (20 + 235 * a), (juce::uint8) (30 + 120 * a),
                                           (juce::uint8) (50 + 30 * a));
            else
                c = juce::Colour::fromRGB ((juce::uint8) (20 + 20 * a), (juce::uint8) (40 + 60 * a),
                                           (juce::uint8) (60 + 195 * a));
            data.setPixelColour (x, y, c);
        }
    }
    fieldView.setFieldImage (image);
    fieldView.setProbes ({ juce::Point<double> (probeX[0].load(), probeY[0].load()),
                           juce::Point<double> (probeX[1].load(), probeY[1].load()) });
}

void MainComponent::timerCallback()
{
    refreshFieldImage();
    if (++refreshCounter % 15 == 0)
        updateDecodeReadout();
}

// ---------------------------------------------------------------------------
// Real-time audio path: the same DSP code as the offline renderer.
// ---------------------------------------------------------------------------
void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    currentSampleRate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
    const int maxDelay = (int) std::ceil (0.001 * currentSampleRate) + 2;
    delayLineL.assign ((std::size_t) maxDelay, 0.0f);
    delayLineR.assign ((std::size_t) maxDelay, 0.0f);
    delayWrite = 0;
    stemPos = 0;
    lastAz = 1e9;
    lastMode = -1;
}

void MainComponent::audioDeviceStopped()
{
}

void MainComponent::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                      float* const* outputChannelData,
                                                      int numOutputChannels,
                                                      int numSamples,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    if (numOutputChannels < 2 || outputChannelData[0] == nullptr || outputChannelData[1] == nullptr)
        return;
    audioCallbackCount.fetch_add (1);

    // Refresh decode parameters when they change (the pure functions'
    // numbers, applied to gains, delays and shelf, as in the web suite).
    const double az = azimuthDeg.load(), el = elevationDeg.load();
    const int mode = decodeMode.load();
    if (az != lastAz || el != lastEl || mode != lastMode)
    {
        lastAz = az; lastEl = el; lastMode = mode;
        if (mode == 0)
        {
            const auto s = ambisonics::decodeStereoGains (az, el);
            appliedGainL = s.left; appliedGainR = s.right;
            appliedDelayL = appliedDelayR = 0.0;
            shelfL.setCoefficients (juce::IIRCoefficients::makeHighShelf (currentSampleRate, ambisonics::SHELF_FREQ_HZ, 0.707, 1.0));
            shelfR.setCoefficients (juce::IIRCoefficients::makeHighShelf (currentSampleRate, ambisonics::SHELF_FREQ_HZ, 0.707, 1.0));
        }
        else
        {
            const auto b = ambisonics::binauralDecode (az, el);
            appliedGainL = b.leftGain; appliedGainR = b.rightGain;
            appliedDelayL = b.leftDelaySec * currentSampleRate;
            appliedDelayR = b.rightDelaySec * currentSampleRate;
            const double q = 0.707;
            shelfL.setCoefficients (juce::IIRCoefficients::makeHighShelf (
                currentSampleRate, ambisonics::SHELF_FREQ_HZ, q, juce::Decibels::decibelsToGain (b.leftShelfDb)));
            shelfR.setCoefficients (juce::IIRCoefficients::makeHighShelf (
                currentSampleRate, ambisonics::SHELF_FREQ_HZ, q, juce::Decibels::decibelsToGain (b.rightShelfDb)));
        }
    }

    const juce::ScopedLock sl (gridLock);
    const int delaySize = (int) delayLineL.size();
    auto readDelayed = [] (const std::vector<float>& line, int writePos, double delaySamples) -> float
    {
        if (line.empty())
            return 0.0f;
        const int size = (int) line.size();
        double readPos = (double) writePos - delaySamples;
        while (readPos < 0) readPos += size;
        const int i0 = (int) std::floor (readPos) % size;
        const int i1 = (i0 + 1) % size;
        const float frac = (float) (readPos - std::floor (readPos));
        return line[(std::size_t) i0] * (1.0f - frac) + line[(std::size_t) i1] * frac;
    };

    for (int s = 0; s < numSamples; ++s)
    {
        if (strikePending.exchange (false))
            grid.strike (strikeX.load(), strikeY.load(), strikeAmp.load(), 2.0);

        if (stemArmed.load() && stemBuffer.getNumSamples() > 0)
        {
            const float v = stemBuffer.getSample (0, stemPos);
            stemPos = (stemPos + 1) % stemBuffer.getNumSamples();
            grid.inject (grid.getSize() / 2.0, grid.getSize() / 2.0, (double) v);
        }

        grid.step();
        const double mono = 0.5 * (grid.read (probeX[0].load(), probeY[0].load())
                                   + grid.read (probeX[1].load(), probeY[1].load()));

        if (delaySize > 0)
        {
            delayLineL[(std::size_t) delayWrite] = (float) (mono * appliedGainL);
            delayLineR[(std::size_t) delayWrite] = (float) (mono * appliedGainR);
        }
        const float outL = shelfL.processSingleSampleRaw (readDelayed (delayLineL, delayWrite, appliedDelayL));
        const float outR = shelfR.processSingleSampleRaw (readDelayed (delayLineR, delayWrite, appliedDelayR));
        if (delaySize > 0)
            delayWrite = (delayWrite + 1) % delaySize;

        outputChannelData[0][s] = outL;
        outputChannelData[1][s] = outR;
    }
    for (int ch = 2; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            std::fill_n (outputChannelData[ch], numSamples, 0.0f);
}

// ---------------------------------------------------------------------------
// Smoke sequence (build-sandbox verification only; enabled by WG_SMOKE=1).
// Strikes the field, snapshots the window to a PNG, prints the field's
// peak pressure as proof the DSP ran in the GUI process, and quits.
// This is a smoke check, not a user test: no audio device or real
// display is involved.
// ---------------------------------------------------------------------------
void MainComponent::runSmokeSequenceIfRequested()
{
    if (juce::SystemStats::getEnvironmentVariable ("WG_SMOKE", "") != "1")
        return;
    smokeMode = true;
    const juce::String pngPath = juce::SystemStats::getEnvironmentVariable ("WG_SMOKE_PNG", "smoke.png");
    auto* self = this;
    juce::Timer::callAfterDelay (1200, [self]
    {
        self->queueStrike (self->grid.getSize() / 2.0, self->grid.getSize() / 2.0, 1.0);
        // Drive the DSP directly as well, so the captured field is
        // non-trivial even with no audio device running callbacks.
        // The peak is measured here, inside the same locked section,
        // so the printed number means exactly "after the strike and
        // these 400 steps" even if the audio callback is also
        // stepping the grid in the background.
        const juce::ScopedLock sl (self->gridLock);
        self->grid.strike (self->grid.getSize() / 2.0, self->grid.getSize() / 2.0, 1.0, 2.0);
        for (int i = 0; i < 400; ++i)
            self->grid.step();
        self->smokePeakAfter400Steps = self->grid.maxAbs();
        self->refreshFieldImage();
    });
    juce::Timer::callAfterDelay (2800, [self, pngPath]
    {
        if (auto* top = self->getTopLevelComponent())
        {
            const auto image = top->createComponentSnapshot (top->getLocalBounds(), false, 1.0f);
            const juce::File out (pngPath);
            if (auto stream = out.createOutputStream())
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
            }
        }
        double peakAtSnapshot = 0.0;
        {
            const juce::ScopedLock sl (self->gridLock);
            peakAtSnapshot = self->grid.maxAbs();
        }
        std::printf ("SMOKE: window snapshot written to %s; field maxAbs immediately after strike + 400 steps = %.6f; "
                     "field maxAbs at snapshot time = %.6f; audio callback blocks so far = %ld "
                     "(a count above zero means a device, real or null, is also stepping the grid in real time)\n",
                     pngPath.toRawUTF8(), self->smokePeakAfter400Steps, peakAtSnapshot,
                     self->audioCallbackCount.load());
        std::fflush (stdout);
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    });
}
