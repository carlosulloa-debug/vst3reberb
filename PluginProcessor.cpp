#include "PluginProcessor.h"
#include "PluginEditor.h"

VerbProcessor::VerbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout VerbProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto flt = [&] (const char* id, const char* name, float lo, float hi, float def, float step, float skew = 1.f)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (lo, hi, step, skew), def));
    };

    flt ("preDelay",  "Pre-delay", 0.f, 200.f, 20.f, 1.f);
    flt ("size",      "Size",      0.f, 10.f, 5.f, 0.1f);
    flt ("decay",     "Decay",     0.3f, 12.f, 2.4f, 0.01f, 0.5f);
    flt ("diffusion", "Diffusion", 0.f, 10.f, 7.f, 0.1f);
    flt ("damp",      "Damping",   0.f, 10.f, 5.f, 0.1f);
    flt ("lowCut",    "Low Cut",   20.f, 600.f, 90.f, 1.f, 0.4f);
    flt ("highCut",   "High Cut",  2000.f, 20000.f, 9000.f, 1.f, 0.4f);
    flt ("width",     "Width",     0.f, 1.5f, 1.f, 0.01f);
    flt ("mod",       "Mod",       0.f, 10.f, 3.f, 0.1f);
    flt ("drive",     "Drive",     0.f, 1.f, 0.25f, 0.01f);
    flt ("mix",       "Mix",       0.f, 1.f, 0.30f, 0.01f);
    flt ("output",    "Output",   -12.f, 12.f, 0.f, 0.1f);

    return l;
}

VerbParams VerbProcessor::readVerb() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    VerbParams p;
    p.preMs     = v ("preDelay");
    p.size      = v ("size");
    p.decay     = v ("decay");
    p.damp      = v ("damp");
    p.mod       = v ("mod");
    p.diffusion = v ("diffusion");
    return p;
}

void VerbProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;

    core.prepare (sr);
    core.setParams (readVerb());
    core.snapToTargets();

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) samplesPerBlock, 2 };
    wetHP.prepare (spec);
    wetLP.prepare (spec);
    wetHP.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    wetLP.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    wetHP.reset();
    wetLP.reset();

    smMix  .reset (sr, 0.03);
    smDrive.reset (sr, 0.03);
    smWidth.reset (sr, 0.03);
    smOut  .reset (sr, 0.03);
    smMix  .setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
    smDrive.setCurrentAndTargetValue (apvts.getRawParameterValue ("drive")->load());
    smWidth.setCurrentAndTargetValue (apvts.getRawParameterValue ("width")->load());
    smOut  .setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

bool VerbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void VerbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n   = buffer.getNumSamples();
    const int nCh = juce::jmin (buffer.getNumChannels(), 2);

    for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, n);

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    core.setParams (readVerb());
    wetHP.setCutoffFrequency (get ("lowCut"));
    wetLP.setCutoffFrequency (juce::jmin (get ("highCut"), (float) (0.45 * sampleRate)));

    smMix  .setTargetValue (get ("mix"));
    smDrive.setTargetValue (get ("drive"));
    smWidth.setTargetValue (get ("width"));
    smOut  .setTargetValue (juce::Decibels::decibelsToGain (get ("output")));

    float* l = buffer.getWritePointer (0);
    float* r = nCh > 1 ? buffer.getWritePointer (1) : nullptr;

    float peak = 0.f;
    Shaper sh;

    for (int s = 0; s < n; ++s)
    {
        const float mix   = smMix.getNextValue();
        const float drive = smDrive.getNextValue();
        const float width = smWidth.getNextValue();
        const float outG  = smOut.getNextValue();

        const float dl = l[s];
        const float dr = r != nullptr ? r[s] : dl;

        float oL = 0.f, oR = 0.f;
        core.process (dl, dr, drive, oL, oR);

        // ancho estéreo (mid/side)
        const float m  = 0.5f * (oL + oR);
        const float sd = 0.5f * (oL - oR);
        oL = (m + sd * width) * wetBoost;
        oR = (m - sd * width) * wetBoost;
        peak = juce::jmax (peak, std::abs (oL), std::abs (oR));

        // saturación analógica suave sobre la cola
        sh.set (drive);
        oL = sh (oL) / wetBoost;
        oR = sh (oR) / wetBoost;

        // limpiar graves y suavizar agudos de la cola
        oL = wetLP.processSample (0, wetHP.processSample (0, oL));
        oR = wetLP.processSample (1, wetHP.processSample (1, oR));

        const float a = mix * juce::MathConstants<float>::halfPi;
        const float dryG = std::cos (a), wetG = std::sin (a);

        if (r != nullptr)
        {
            l[s] = (dl * dryG + oL * wetG) * outG;
            r[s] = (dr * dryG + oR * wetG) * outG;
        }
        else
        {
            l[s] = (dl * dryG + 0.5f * (oL + oR) * wetG) * outG;
        }
    }

    wetPeak.store (peak);
}

juce::AudioProcessorEditor* VerbProcessor::createEditor() { return new VerbEditor (*this); }

void VerbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VerbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VerbProcessor(); }
