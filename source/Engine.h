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
#include <functional>
struct Engine {
    using S = juce::String;
    struct Control {
        S group, label, unit;
        float lo,hi,initial,step,centre;
        juce::StringArray options;
        // Optional host identity overrides. Unset = the original behaviour:
        // host name "group / label", ID "p<index>", float/choice parameter,
        // linear range (skewed by centre, or log for wide Hz ranges), JUCE text.
        S hostName;                                    // verbatim host name
        S id;                                          // explicit parameter ID string
        bool boolean=false;                            // AudioParameterBool (lo 0, hi 1); options = {off text, on text}
        bool hidden=false;                             // not a host parameter: internal state, saved in the
                                                       // plugin state, editable in our editor, not automatable
        std::function<float(float)> toNorm,fromNorm;   // plain -> 0..1 and 0..1 -> plain; set both or neither
        std::function<S(float,int)> toText;            // (plain value, max length) -> display text
        std::function<float(const S&)> fromText;       // display text -> plain value
        juce::RangedAudioParameter* parameter=nullptr; // set by the processor, host or hidden
        std::atomic<float>* raw=nullptr;               // plain value, read with p()
    };
    std::vector<Control> controls;
    Control& at(int i) { return controls[size_t(i)]; }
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
    // Sample rate of the last prepare(); safe to read from the editor (paint) thread.
    std::atomic<double> viewRate{48000.};
    virtual ~Engine()=default;
    virtual void prepare(double rate,int maxBlock)=0;
    virtual void process(juce::AudioBuffer<float>& stereo,juce::MidiBuffer& midi,double bpm)=0;
    virtual int latency() const { return 0; }
    virtual void loadFile(juce::File) {}
};
// Display text for control k, used by the editor knobs and by every visual readout,
// so the two can never disagree. Uses the control's toText when set (the same
// function the host sees), else the suite's default rounding, then the unit.
inline juce::String controlText(const Engine& e,int k){
    const auto& c=e.controls[size_t(k)];
    const float v=e.p(k);
    juce::String val;
    if(c.toText)val=c.toText(v,64);
    else if(c.boolean)val=c.options.size()==2?c.options[v>=.5f?1:0]:juce::String(v>=.5f?"On":"Off");
    else if(!c.options.isEmpty())return c.options[juce::jlimit(0,c.options.size()-1,int(v))];
    else val=juce::String(v,c.step>=1?0:c.step>=.1f||std::abs(v)>=100?1:std::abs(v)<1?3:2);
    return val+(c.unit.isEmpty()?juce::String():" "+c.unit);
}
