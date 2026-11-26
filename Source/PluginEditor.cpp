#include "PluginEditor.h"

namespace
{
    const juce::Colour bg     { 0xff16181d };
    const juce::Colour panel  { 0xff20232a };
    const juce::Colour text   { 0xffe6e8ee };
    const juce::Colour dim    { 0xff9aa0ab };
    const juce::Colour accent { 0xff4fb3ff };
    const juce::Colour good   { 0xff5fd38a };
    const juce::Colour warn   { 0xffffb347 };
}

OBSBridgeEditor::OBSBridgeEditor (OBSBridgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      gainAttachment (p.params, "sendGain", gainSlider),
      sendAttachment (p.params, "sendOn", sendToggle)
{
    auto setupLabel = [this] (juce::Label& l, const juce::String& t)
    {
        l.setText (t, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, dim);
        addAndMakeVisible (l);
    };

    title.setText ("OBS Bridge", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (title);

    setupLabel (typeLabel, "Driver");
    setupLabel (deviceLabel, "Send to");
    setupLabel (gainLabel, "Send level");
    setupLabel (latencyLabel, "Buffer (ms)");

    status.setColour (juce::Label::textColourId, text);
    status.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (status);

    hint.setText ("In OBS: add an Audio Output Capture source and pick the same device.",
                  juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, dim);
    hint.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (hint);

    for (auto* box : { &typeBox, &deviceBox })
    {
        box->setColour (juce::ComboBox::backgroundColourId, panel);
        box->setColour (juce::ComboBox::textColourId, text);
        box->setColour (juce::ComboBox::outlineColourId, panel.brighter (0.2f));
        addAndMakeVisible (*box);
    }

    typeBox.onChange = [this] { refreshDevices(); };
    refreshButton.onClick = [this] { refreshDevices(); };
    connectButton.onClick = [this] { connectPressed(); };
    addAndMakeVisible (refreshButton);
    addAndMakeVisible (connectButton);

    sendToggle.setColour (juce::ToggleButton::textColourId, text);
    sendToggle.setColour (juce::ToggleButton::tickColourId, accent);
    addAndMakeVisible (sendToggle);

    for (auto* s : { &gainSlider, &latencySlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        s->setColour (juce::Slider::thumbColourId, accent);
        s->setColour (juce::Slider::trackColourId, accent.withAlpha (0.5f));
        s->setColour (juce::Slider::textBoxTextColourId, text);
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (*s);
    }

    gainSlider.setTextValueSuffix (" dB");

    latencySlider.setRange (10.0, 300.0, 1.0);
    latencySlider.setValue (proc.getSender().getTargetLatencyMs(), juce::dontSendNotification);
    latencySlider.onValueChange = [this] { proc.getSender().setTargetLatencyMs ((float) latencySlider.getValue()); };

    refreshTypes();
    updateConnectButton();

    setSize (460, 300);
    startTimerHz (5);
}

void OBSBridgeEditor::refreshTypes()
{
    auto& sender = proc.getSender();
    const auto types = sender.getDeviceTypeNames();

    typeBox.clear (juce::dontSendNotification);
    typeBox.addItemList (types, 1);

    auto wanted = sender.isOpen() ? sender.getOpenTypeName()
                                  : proc.params.state.getProperty ("deviceType").toString();

    if (! types.contains (wanted))
        wanted = sender.getPreferredDeviceType();

    typeBox.setSelectedItemIndex (juce::jmax (0, types.indexOf (wanted)), juce::dontSendNotification);
    refreshDevices();
}

void OBSBridgeEditor::refreshDevices()
{
    auto& sender = proc.getSender();
    const auto names = sender.getDeviceNames (typeBox.getText());

    deviceBox.clear (juce::dontSendNotification);
    deviceBox.addItemList (names, 1);

    auto wanted = sender.isOpen() ? sender.getOpenDeviceName()
                                  : proc.params.state.getProperty ("deviceName").toString();

    // A virtual cable is the usual choice, so pick one by default if it exists.
    if (! names.contains (wanted))
        for (auto& n : names)
            if (n.containsIgnoreCase ("CABLE") || n.containsIgnoreCase ("Virtual"))
            {
                wanted = n;
                break;
            }

    const int idx = names.indexOf (wanted);
    deviceBox.setSelectedItemIndex (idx >= 0 ? idx : 0, juce::dontSendNotification);
}

void OBSBridgeEditor::connectPressed()
{
    if (proc.getSender().isOpen())
        proc.disconnect();
    else if (deviceBox.getText().isNotEmpty())
        proc.connect (typeBox.getText(), deviceBox.getText());

    updateConnectButton();
}

void OBSBridgeEditor::updateConnectButton()
{
    const bool open = proc.getSender().isOpen();
    connectButton.setButtonText (open ? "Disconnect" : "Connect");
    connectButton.setColour (juce::TextButton::buttonColourId, open ? good.darker (0.6f) : panel.brighter (0.1f));
    typeBox.setEnabled (! open);
    deviceBox.setEnabled (! open);
    refreshButton.setEnabled (! open);
}

void OBSBridgeEditor::timerCallback()
{
    auto& s = proc.getSender();
    updateConnectButton();

    juce::String msg;
    juce::Colour colour = text;

    if (s.isOpen())
    {
        msg << "Sending to " << s.getOpenDeviceName()
            << "  |  " << juce::String (s.getDeviceSampleRate() / 1000.0, 1) << " kHz"
            << "  |  buffer " << juce::String (s.getFillMs(), 0) << " ms";

        if (s.getUnderruns() > 0)
        {
            msg << "  |  dropouts " << s.getUnderruns();
            colour = warn;
        }
        else
        {
            colour = good;
        }
    }
    else if (proc.lastError.isNotEmpty())
    {
        msg = "Error: " + proc.lastError;
        colour = warn;
    }
    else
    {
        msg = "Not connected";
        colour = dim;
    }

    status.setText (msg, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, colour);
}

void OBSBridgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (panel);
    g.fillRoundedRectangle (getLocalBounds().reduced (10).withTrimmedTop (40).toFloat(), 8.0f);
}

void OBSBridgeEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    title.setBounds (area.removeFromTop (36).withTrimmedLeft (6));

    area = area.reduced (12, 10);
    const int labelW = 90, rowH = 26, gap = 8;

    auto row = [&] { auto r = area.removeFromTop (rowH); area.removeFromTop (gap); return r; };

    auto r1 = row();
    typeLabel.setBounds (r1.removeFromLeft (labelW));
    refreshButton.setBounds (r1.removeFromRight (80));
    r1.removeFromRight (6);
    typeBox.setBounds (r1);

    auto r2 = row();
    deviceLabel.setBounds (r2.removeFromLeft (labelW));
    connectButton.setBounds (r2.removeFromRight (80));
    r2.removeFromRight (6);
    deviceBox.setBounds (r2);

    auto r3 = row();
    gainLabel.setBounds (r3.removeFromLeft (labelW));
    sendToggle.setBounds (r3.removeFromRight (80));
    gainSlider.setBounds (r3);

    auto r4 = row();
    latencyLabel.setBounds (r4.removeFromLeft (labelW));
    latencySlider.setBounds (r4.withTrimmedRight (86));

    status.setBounds (row());
    hint.setBounds (area.removeFromTop (rowH));
}
