#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout GlideChordProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto ms = [] (float lo, float hi, float skew) { return NormalisableRange<float> (lo, hi, 0.0f, skew); };

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "wave", 1 }, "Wave", StringArray { "Saw", "Square", "Triangle", "Sine" }, 0));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "glide", 1 }, "Glide", ms (0.f, 3000.f, 0.4f), 250.f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "attack", 1 }, "Attack", ms (1.f, 2000.f, 0.4f), 15.f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "release", 1 }, "Release", ms (5.f, 5000.f, 0.4f), 400.f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "cutoff", 1 }, "Cutoff", ms (80.f, 18000.f, 0.3f), 6000.f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "detune", 1 }, "Detune", ms (0.f, 50.f, 1.f), 8.f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "spread", 1 }, "Spread", ms (0.f, 1.f, 1.f), 0.6f));
    l.add (std::make_unique<AudioParameterInt>    (ParameterID { "low", 1 }, "Low Note", 24, 72, 48));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "gain", 1 }, "Gain", ms (-24.f, 6.f, 1.f), -3.f));

    StringArray q;
    for (int i = 0; i < gc::kNumChords; ++i) q.add (gc::chordDefs()[i].name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Chord Type", q, 0));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "latch", 1 }, "Latch", true));
    return l;
}

GlideChordProcessor::GlideChordProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

void GlideChordProcessor::prepareToPlay (double sr, int) { engine.prepare (sr); active = false; lastRoot = -1; held = 0; curRoot = -1; }

bool GlideChordProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void GlideChordProcessor::pushCommand (int type, int root)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) cmds[s1] = { type, root };
    else if (n2 > 0) cmds[s2] = { type, root };
    fifo.finishedWrite (n1 + n2);
}

void GlideChordProcessor::handle (int type, int root)
{
    const int q = (int) apvts.getRawParameterValue ("quality")->load();
    const int low = (int) apvts.getRawParameterValue ("low")->load();

    if (type == 0)
    {
        if (active && root == lastRoot && q == lastQuality) return;
        engine.setChord (root, q, low);
        lastRoot = root; lastQuality = q; active = true;
    }
    else if (type == 1)
    {
        engine.release(); active = false; lastRoot = -1;
    }
    else if (type == 2 && active && q != lastQuality)
    {
        engine.setChord (lastRoot, q, low);
        lastQuality = q;
    }
    curRoot = active ? lastRoot : -1;
}

void GlideChordProcessor::processBlock (AudioBuffer<float>& buf, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    buf.clear();
    if (buf.getNumChannels() < 2) return;

    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) handle (cmds[s1 + i].type, cmds[s1 + i].root);
        for (int i = 0; i < n2; ++i) handle (cmds[s2 + i].type, cmds[s2 + i].root);
        fifo.finishedRead (n1 + n2);
    }

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    gc::RenderParams rp;
    rp.wave = (int) get ("wave");
    rp.glideMs = get ("glide");
    rp.attackMs = get ("attack");
    rp.releaseMs = get ("release");
    rp.cutoff = get ("cutoff");
    rp.detuneCents = get ("detune");
    rp.spread = get ("spread");
    rp.gain = Decibels::decibelsToGain (get ("gain"));

    const int ns = buf.getNumSamples();
    float* L = buf.getWritePointer (0);
    float* R = buf.getWritePointer (1);

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int p = jlimit (0, ns, meta.samplePosition);
        if (p > pos) { engine.render (L + pos, R + pos, p - pos, rp); pos = p; }

        if (m.isNoteOn())       { ++held; handle (0, m.getNoteNumber() % 12); }
        else if (m.isNoteOff()) { held = jmax (0, held - 1); if (held == 0) handle (1, 0); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { held = 0; handle (1, 0); }
    }
    if (pos < ns) engine.render (L + pos, R + pos, ns - pos, rp);
}

AudioProcessorEditor* GlideChordProcessor::createEditor() { return new GlideChordEditor (*this); }

void GlideChordProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void GlideChordProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GlideChordProcessor(); }
