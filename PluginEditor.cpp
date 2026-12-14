#include "PluginEditor.h"

using namespace juce;

static const char* kRootNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

GlideChordEditor::GlideChordEditor (GlideChordProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setSize (780, 440);
    setWantsKeyboardFocus (true);

    chordLabel.setFont (FontOptions (30.0f, Font::bold));
    chordLabel.setJustificationType (Justification::centredLeft);
    chordLabel.setText ("-", dontSendNotification);
    addAndMakeVisible (chordLabel);

    for (int i = 0; i < 12; ++i)
    {
        rootBtns[i].setButtonText (kRootNames[i]);
        rootBtns[i].setMouseClickGrabsKeyboardFocus (false);
        rootBtns[i].onClick = [this, i] { heldKey = -1; proc.pushCommand (0, i); };
        addAndMakeVisible (rootBtns[i]);
    }
    for (int i = 0; i < gc::kNumChords; ++i)
    {
        qualBtns[i].setButtonText (String ((i + 1) % 10) + " " + gc::chordDefs()[i].name);
        qualBtns[i].setMouseClickGrabsKeyboardFocus (false);
        qualBtns[i].setColour (TextButton::buttonOnColourId, Colour (0xff3b6cff));
        qualBtns[i].onClick = [this, i] { setQuality (i); };
        addAndMakeVisible (qualBtns[i]);
    }
    releaseBtn.setMouseClickGrabsKeyboardFocus (false);
    releaseBtn.onClick = [this] { heldKey = -1; proc.pushCommand (1, 0); };
    addAndMakeVisible (releaseBtn);

    const char* ids[8]   = { "glide", "attack", "release", "cutoff", "detune", "spread", "low", "gain" };
    const char* names[8] = { "Glide ms", "Attack ms", "Release ms", "Cutoff Hz", "Detune ct", "Spread", "Low note", "Gain dB" };
    for (int i = 0; i < 8; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.s.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        k.s.setMouseClickGrabsKeyboardFocus (false);
        k.l.setText (names[i], dontSendNotification);
        k.l.setJustificationType (Justification::centred);
        k.a = std::make_unique<SA> (proc.apvts, ids[i], k.s);
        addAndMakeVisible (k.s);
        addAndMakeVisible (k.l);
    }

    waveBox.addItemList (StringArray { "Saw", "Square", "Triangle", "Sine" }, 1);
    waveBox.setMouseClickGrabsKeyboardFocus (false);
    waveA = std::make_unique<CA> (proc.apvts, "wave", waveBox);
    waveLabel.setText ("Wave", dontSendNotification);
    waveLabel.setJustificationType (Justification::centred);
    latchBtn.setMouseClickGrabsKeyboardFocus (false);
    latchA = std::make_unique<BA> (proc.apvts, "latch", latchBtn);
    addAndMakeVisible (waveBox);
    addAndMakeVisible (waveLabel);
    addAndMakeVisible (latchBtn);

    startTimerHz (20);
    grabKeyboardFocus();
}

GlideChordEditor::~GlideChordEditor() { stopTimer(); }

void GlideChordEditor::setQuality (int idx)
{
    if (auto* prm = proc.apvts.getParameter ("quality"))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
    proc.pushCommand (2, 0);
}

bool GlideChordEditor::keyPressed (const KeyPress& key)
{
    int kc = key.getKeyCode();
    if (kc >= 'a' && kc <= 'z') kc -= 32;

    if (kc == KeyPress::spaceKey || kc == KeyPress::escapeKey)
    {
        heldKey = -1; proc.pushCommand (1, 0); return true;
    }
    if (kc >= 'A' && kc <= 'G')
    {
        static const int pc[7] = { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
        const int root = (pc[kc - 'A'] + (key.getModifiers().isShiftDown() ? 1 : 0)) % 12;
        heldKey = kc;
        proc.pushCommand (0, root);
        return true;
    }
    if (kc >= '0' && kc <= '9')
    {
        setQuality (kc == '0' ? 9 : kc - '1');
        return true;
    }
    return false;
}

bool GlideChordEditor::keyStateChanged (bool)
{
    if (heldKey >= 0 && ! latchBtn.getToggleState() && ! KeyPress::isKeyCurrentlyDown (heldKey))
    {
        proc.pushCommand (1, 0);
        heldKey = -1;
    }
    return false;
}

void GlideChordEditor::timerCallback()
{
    const int q = (int) proc.apvts.getRawParameterValue ("quality")->load();
    const int r = proc.curRoot.load();
    chordLabel.setText (r < 0 ? String ("-") : String (kRootNames[r]) + " " + gc::chordDefs()[q].name, dontSendNotification);
    for (int i = 0; i < gc::kNumChords; ++i)
        qualBtns[i].setToggleState (i == q, dontSendNotification);
    for (int i = 0; i < 12; ++i)
        rootBtns[i].setToggleState (i == r, dontSendNotification);
}

void GlideChordEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff12141c));
    g.setColour (Colours::white.withAlpha (0.5f));
    g.setFont (13.0f);
    g.drawText ("Keys A-G = root (Shift = sharp)   |   1-9, 0 = chord type   |   Space = release   |   MIDI note = root",
                getLocalBounds().removeFromBottom (24), Justification::centred);
}

void GlideChordEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    r.removeFromBottom (18);

    auto top = r.removeFromTop (44);
    releaseBtn.setBounds (top.removeFromRight (90).reduced (0, 6));
    latchBtn.setBounds (top.removeFromRight (80));
    chordLabel.setBounds (top);

    r.removeFromTop (6);
    auto row = r.removeFromTop (38);
    for (int i = 0; i < 12; ++i) rootBtns[i].setBounds (row.removeFromLeft (row.getWidth() / (12 - i)).reduced (2));

    r.removeFromTop (6);
    row = r.removeFromTop (38);
    for (int i = 0; i < gc::kNumChords; ++i) qualBtns[i].setBounds (row.removeFromLeft (row.getWidth() / (gc::kNumChords - i)).reduced (2));

    r.removeFromTop (14);
    auto rowA = r.removeFromTop (r.getHeight() / 2);
    auto rowB = r;
    const int w = rowA.getWidth() / 5;

    auto place = [] (Knob& k, Rectangle<int> cell)
    {
        k.l.setBounds (cell.removeFromTop (18));
        k.s.setBounds (cell);
    };
    for (int i = 0; i < 5; ++i) place (knobs[(size_t) i], rowA.removeFromLeft (w));
    for (int i = 5; i < 8; ++i) place (knobs[(size_t) i], rowB.removeFromLeft (w));
    auto c = rowB.removeFromLeft (w);
    waveLabel.setBounds (c.removeFromTop (18));
    waveBox.setBounds (c.removeFromTop (28).reduced (10, 0));
}
