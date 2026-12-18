#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <memory>
#include <cmath>
#include <vector>
#include <atomic>
#include <algorithm>
struct Engine {
    using S = juce::String;
    struct Control {
        S group, label, unit;
        float lo,hi,initial,step,centre;
        juce::StringArray options;
        juce::RangedAudioParameter* parameter=nullptr;
        std::atomic<float>* raw=nullptr;
    };
    std::vector<Control> controls;
    int add(S group,S label,float lo,float hi,float initial,float step=0.001f,S unit="",float centre=0) {
        controls.push_back({group,label,unit,lo,hi,initial,step,centre,{}});
        return int(controls.size())-1;
    }
    int choice(S group,S label,juce::StringArray items,int index=0) {
        int i=add(group,label,0,float(items.size()-1),float(index),1);
        controls[i].options=items;
        return i;
    }
    float p(int i) const noexcept { const auto& c=controls[size_t(i)]; return c.raw ? c.raw->load(std::memory_order_relaxed):c.initial; }
    virtual ~Engine()=default;
    virtual void prepare(double rate,int maxBlock)=0;
    virtual void process(juce::AudioBuffer<float>& stereo,juce::MidiBuffer& midi,double bpm)=0;
    virtual int latency() const { return 0; }
    virtual void loadFile(juce::File) {}
};
