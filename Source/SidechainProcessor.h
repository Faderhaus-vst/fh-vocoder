#pragma once

// Gemeinsamer Rahmen der FH-Stimmeffekte: pb::Processor mit zweitem Eingang (Sidechain, Träger) und MIDI-Eingang.
// Das Kit legt nur Haupt-Ein/Ausgang an; Sidechain und MIDI werden hier gemerkt und der DSP mitgegeben
// (gleiches Vorgehen wie FH Kick Duck). In beiden Repos gleich (Source/SidechainProcessor.h).

#include "PbPlugin.h"

namespace vox
{
    class SidechainProcessor : public pb::Processor
    {
    public:
        explicit SidechainProcessor (pb::Layout layout) : pb::Processor (std::move (layout))
        {
            addingSidechain = true;
            addBus (true);
            addingSidechain = false;
        }

        bool acceptsMidi() const override   { return true; }
        bool showsLatency() const override  { return false; }

        bool isBusesLayoutSupported (const BusesLayout& layouts) const override
        {
            const auto& out = layouts.getMainOutputChannelSet();
            if (! (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
                || layouts.getMainInputChannelSet() != out)
                return false;
            if (layouts.inputBuses.size() > 1)
            {
                const auto& sc = layouts.inputBuses.getReference (1);
                if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo()))
                    return false;
            }
            return true;
        }

        bool canAddBus (bool isInput) const override    { return isInput && addingSidechain; }
        bool canRemoveBus (bool) const override         { return false; }

        bool canApplyBusCountChange (bool isInput, bool isAdding, BusProperties& props) override
        {
            if (! (isInput && isAdding && addingSidechain))
                return false;
            props.busName = "Sidechain";
            props.defaultLayout = juce::AudioChannelSet::stereo();
            props.isActivatedByDefault = true;
            return true;
        }

        void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
        {
            const int n = buffer.getNumSamples();
            sidechain = nullptr;
            if (getBusCount (true) > 1)
                if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
                {
                    const int first = bus->getChannelIndexInProcessBlockBuffer (0);
                    const int count = juce::jmin (2, bus->getNumberOfChannels(), buffer.getNumChannels() - first);
                    if (count > 0)
                    {
                        sidechainView.setDataToReferTo (buffer.getArrayOfWritePointers() + first, count, n);
                        sidechain = &sidechainView;
                    }
                }

            midiIn = &midi;
            const int mainChannels = juce::jmax (getMainBusNumInputChannels(), getMainBusNumOutputChannels());
            juce::AudioBuffer<float> main (buffer.getArrayOfWritePointers(), juce::jmin (mainChannels, buffer.getNumChannels()), n);
            pb::Processor::processBlock (main, midi);
            sidechain = nullptr;
            midiIn = nullptr;
            midi.clear();   // Effekt: keine Noten weitergeben
        }
        using pb::Processor::processBlock;

        /** Hat der Host einen Sidechain verbunden (Kanäle aktiv)? Für die Anzeige. */
        bool hasSidechainSignal() const noexcept { return sidechainActive.load(); }

    protected:
        const juce::AudioBuffer<float>* sidechain = nullptr;
        const juce::MidiBuffer* midiIn = nullptr;

        void noteSidechain()
        {
            float pk = 0.0f;
            if (sidechain != nullptr)
                for (int c = 0; c < sidechain->getNumChannels(); ++c)
                    pk = juce::jmax (pk, sidechain->getMagnitude (c, 0, sidechain->getNumSamples()));
            sidechainActive.store (pk > 1.0e-4f);
        }

    private:
        bool addingSidechain = false;
        juce::AudioBuffer<float> sidechainView;
        std::atomic<bool> sidechainActive { false };
    };
}
