#pragma once
#include "Engine.h"
#include "HostText.h"
#include "OrbitStep.h"
#include "OrbitDsp.h"
#include "OrbitGen.h"
#define PW_ORBIT_DSP1 1
#include <array>
#include <cmath>
#include <algorithm>

// Orbit: up to 32 independently ordered generators per voice, delayed cross-modulation,
// three stereo buses. Parameters are sampled once at each block boundary.
struct Orbit final : Engine
{
    using Str = juce::String;
    static constexpr int poly = 64, stacks = orbitdsp::Unison::maxVoices, routes = 12, slots = 64;
    static constexpr float tau = 6.283185307179586f;
    static constexpr int generators=32, controlsMax=1024, midiRows=4;
    int groupId[generators]{};
    int groupOf(int i)const{return juce::jlimit(0,generators,juce::roundToInt(p(groupId[i])));}
    int rank[generators]{}, extraSource[3]{}, ccBase=0;
    int playing[generators]{}, playingCount=0, lastType[generators]{};
    // IDs stay with the physical slot. Sorting the rank controls leaves the
    // patch IDs, automation bindings and modulation links attached to it.
    struct Order {
        std::array<int,generators> ids{};
        int count=0;
        int index(int k)const { for(int i=0;i<count;++i)if(ids[i]==k)return i; return -1; }
    };
    template<class Read> Order ordered(Read value) const {
        Order list;
        for(int i=0;i<generators;++i){
            if(value(osc[i])<.5f)continue;
            int j=list.count++;
            while(j>0 && value(rank[list.ids[j-1]])>value(rank[i])){
                list.ids[j]=list.ids[j-1];--j;
            }
            list.ids[j]=i;
        }
        return list;
    }
    Order displayOrder()const{return ordered([this](int i){return p(i);});}
    int osc[generators], xmod, env, lfo, voice, sample, lane[3], macro, matrix, wheels, switches, automation;
    // Host surface (Phase Plant order) and the remaining named controls.
    int bypassId, laneGain[3], laneMix[3], pitchWheel, modWheel, masterPitch, polyphony, monoMode,
        glideOn, glideMode, glideTime, masterGain, mute[3], solo[3], bendRange, velocitySens;
    bool noRamp[controlsMax]{};
    int loopStart=0, tablePhase=0, tableLimit=0, polyLanes=0, unison[generators]{}, shapeEnv[2]{}, tone[3]{};
    struct Routing {
        int perVoice=3, output[3]{3,3,3};
        bool input[4]{true,true,true,true}, run[3]{true,true,true};
    } routing;
    // Sends are strictly forward. Trace each solo back to its sources, then
    // follow its output through later lanes without admitting unrelated inputs.
    template<class Read> Routing laneRouting(Read read) const {
        Routing r;
        r.perVoice=juce::jlimit(0,3,juce::roundToInt(read(polyLanes)));
        const bool any=read(solo[0])>.5f||read(solo[1])>.5f||read(solo[2])>.5f;
        r.input[3]=!any;
        for(int i=2;i>=0;--i){
            const int send=juce::roundToInt(read(lane[i]+8));
            const int dst=r.output[i]=send?i+send:3;
            const bool enabled=read(mute[i])<.5f && i+send<3;
            r.input[i]=enabled && (!any || read(solo[i])>.5f || (dst<3 && r.input[dst]));
            r.run[i]=enabled;
        }
        bool through[3]{};
        for(int i=0;i<3;++i){
            r.run[i]=r.run[i] && (r.input[i] || through[i]);
            if(r.run[i] && r.output[i]<3)through[r.output[i]]=true;
        }
        return r;
    }
    float val[controlsMax]{}, goal[controlsMax]{}, ramp[controlsMax]{};
    int remaining[controlsMax]{};
    bool firstBlock=true;
    float sr = 48000, rootHz = 261.6256f;
    static float clip(float a, float l=0.f, float h=1.f) { return std::clamp(a,l,h); }
    static float frac(float a) { return a-std::floor(a); }
    // Note to Hz in float, anchored at 6.875 Hz (note -3). Matches the reference's
    // measured oscillator increments to the last bit at 20 of 21 notes tested.
    static float hz(float n) { return orbitgen::noteHz(n); }
    // Glide time from the normalised host value, in float as the reference
    // computes it (matches its text at all 2001 measured points).
    static float glideTimeMs(float norm) { return 50.f*(std::exp(norm*std::log(101.f))-1.f); }

    Orbit()
    {
        using namespace hosttext;
        // 1. Host parameters, kept independent of the generator bank.
        bypassId=flag(*this,"Voice","Bypass","Bypass","Off","On");
        at(bypassId).bypass=true;
        at(bypassId).normText=[](double v,int){ return S(v>.5?"On":"Off"); };
        for (int i=0;i<3;++i) {
            const S g="Lane "+S(i+1), h="Lane "+S(i+1)+" > ";
            laneGain[i]=raw(*this,g,"Gain",h+"Gain",gainUnity,gainText);
            laneMix[i]=raw(*this,g,"Mix",h+"Mix",1.f,percentText);
        }
        for (int i=0;i<8;++i) {
            auto k=raw(*this,"Macros","Macro "+S(i+1),"Macro "+S(i+1),0.f,macroText);
            if (!i) macro=k;
        }
        pitchWheel=raw(*this,"Voice","Pitch wheel","Pitch Wheel",.5f,bipolarText);
        modWheel=raw(*this,"Voice","Mod wheel","Mod Wheel",0.f,percentText);
        wheels=pitchWheel;
        masterPitch=raw(*this,"Voice","Master pitch","Master Pitch",.5f,pitchText);
        polyphony=integer(*this,"Voice","Polyphony","Polyphony Voices",1,poly,8);
        at(polyphony).hostSteps=poly;
        at(polyphony).normText=[](double v,int){ return S(1+hosttext::index(float(v),poly)); };
        voice=polyphony;
        monoMode=pick(*this,"Voice","Mono","Monophonic Mode",{"Legato","Retrig"},1);
        glideOn=flag(*this,"Voice","Glide","Glide Enabled","Off","On");
        glideMode=pick(*this,"Voice","Glide mode","Glide Mode",{"Always","Legato"},0);
        at(monoMode).hostSteps=at(glideMode).hostSteps=2;
        glideTime=raw(*this,"Voice","Glide time","Glide Time",0.23804629f,[](double v){ return msText(double(glideTimeMs(float(v)))); });
        masterGain=raw(*this,"Voice","Master gain","Master Gain",gainUnity,gainText);
        for (int i=0;i<3;++i) {
            mute[i]=flag(*this,"Mixer","Mute "+S(i+1),"Lane "+S(i+1)+" > Mute","false","true");
            solo[i]=flag(*this,"Mixer","Solo "+S(i+1),"Lane "+S(i+1)+" > Solo","false","true");
        }
        switches=mute[0];
        automation=addSlots(*this,1,slots);
        const int hostEnd=int(controls.size());

        // 2. Instrument controls that the reference keeps in its preset state:
        //    hidden from the host, saved in our state, editable in the editor.
        auto generator=[&](int i){
            Str g = Str("Generator ")+Str(i+1);
            // Silent by default, like the reference's empty patch.
            osc[i]=choice(g,"Source",{"Off","Sine","Triangle","Saw","Pulse","Morph","Wavetable","Noise","Steps","Sample","Granular"},0);
            add(g,"Level",0,2,1);
            add(g,"Shape",0,1,.5f,0);
            choice(g,"Output",{"Lane 1","Lane 2","Lane 3","Master","Mod only"},i<3?i:0);
            add(g,"Pitch",-48,48,0,1,"st");
            add(g,"Fine",-100,100,0,.1f,"ct");
            add(g,"Harmonic",0,16,1);
            add(g,"Shift",-500,500,0,.1f,"Hz");
            add(g,"Unison",1,stacks,1,1);
            add(g,"Detune",0,200,10,.1f,"ct");
            add(g,"Spread",0,1,.7f);
            add(g,"Pan",-1,1,0);
        };
        for(int i=0;i<3;++i)generator(i);
        juce::StringArray genNames{"None"};
        for(int j=0;j<generators;++j)genNames.add("Gen "+Str(j+1));
        for (int i=0; i<generators; ++i) {
            const Str group=i<3?Str("Cross mod"):"Generator "+Str(i+1);
            auto tag=i<3?Str(i+1)+" ":Str("Mod ");
            // Preserve the normalised scale of the three legacy From choices.
            auto first=choice(group,tag+"From",i<3?juce::StringArray{"None","Gen 1","Gen 2","Gen 3"}:genNames);
            if (!i) xmod=first;
            choice(group,tag+"Mode",{"Phase","Linear FM","Exp FM","Ring","Shape"});
            add(group,tag+"Amount",-1,1,0);
            add(group,tag+"Phase rnd",0,1,0);
        }
        for (int i=0; i<2; ++i) {
            Str t=i?"Mod ":"Amp ";
            auto first=add("Envelopes",t+"attack",.1f,10000,10,.1f,"ms",150);
            if (!i) env=first;
            add("Envelopes",t+"decay",1,10000,100,.1f,"ms",250);
            add("Envelopes",t+"sustain",0,1,1);
            add("Envelopes",t+"release",1,10000,100,.1f,"ms",300);
        }
        bendRange=add("Voice","Bend range",0,48,2,1,"st");
        velocitySens=add("Voice","Velocity",0,1,0);
        sample=add("Sample","Root",0,127,60,1);
        add("Sample","Start",0,1,0,0);
        add("Sample","Length",.001f,1,1);
        choice("Sample","Loop",{"Off","Infinite","Sustain","Ping pong","Reverse"},1);
        add("Sample","Grain size",5,500,90,.1f,"ms");
        add("Sample","Density",1,8,4,1);
        add("Sample","Spray",0,1,.08f);
        add("Sample","Pitch rnd",0,12,0,.01f,"st");
        add("Sample","Pan rnd",0,1,.6f);
        add("Sample","Reverse rnd",0,1,0);
        choice("Sample","Frame size",{"256","512","1024","2048","4096"},3);
        for (int i=0;i<3;++i) {
            auto g=Str("Lane ")+Str(i+1);
            lane[i]=choice(g,"Filter",{"Off","Low pass","High pass","Band pass","Notch","All pass","LP 24","HP 24","Peak","Low shelf","High shelf"});
            add(g,"Cutoff",20,20480,2500,.1f,"Hz",1000);
            add(g,"Q",.1f,12,.707f,.001f,"",2);
            add(g,"Key track",-1,1,0);
            choice(g,"Drive type",{"Off","Soft","Clip","Sine","Fold"});
            add(g,"Drive",0,36,6,.01f,"dB");
            add(g,"Bias",-1,1,0);
            choice(g,"Order",{"Drive first","Filter first"});
            if (i==0) choice(g,"Send",{"Master","Lane 2","Lane 3","Mute"});
            if (i==1) choice(g,"Send",{"Master","Lane 3","Mute"});
            if (i==2) choice(g,"Send",{"Master","Mute"});
        }
        for (int i=0;i<2;++i) {
            Str t=Str(i+1)+" ";
            auto first=choice("LFOs",t+"Wave",{"Sine","Triangle","Saw","Pulse","Hold"});
            if (!i) lfo=first;
            add("LFOs",t+"Speed",.01f,100,1,.01f,"Hz",2);
            choice("LFOs",t+"Sync",{"Free","8 beats","4 beats","2 beats","1 beat","1/2 beat","1/4 beat","1/8 beat"});
            add("LFOs",t+"Phase",0,1,0);
        }
        juce::StringArray sources={"Off","Amp env","Mod env","LFO 1","LFO 2","Velocity","Key","Wheel","Pressure","Random",
             "Macro 1","Macro 2","Macro 3","Macro 4","Macro 5","Macro 6","Macro 7","Macro 8"};
        for(int i=0;i<slots;++i) sources.add("Slot "+Str(i+1));
        for (int i=0;i<routes;++i) {
            Str g="Matrix "+Str(1+i/4), t=Str(i+1)+" ";
            auto idx=choice(g,t+"From",sources);
            if (!i) matrix=idx;
            choice(g,t+"To",{"Pitch","Gain","Pan","1 Pitch","1 Level","1 Pan","1 Shape","1 Xmod",
               "2 Pitch","2 Level","2 Pan","2 Shape","2 Xmod","3 Pitch","3 Level","3 Pan","3 Shape","3 Xmod",
               "1 Cutoff","1 Q","1 Drive","2 Cutoff","2 Q","2 Drive","3 Cutoff","3 Q","3 Drive"});
            add(g,t+"Depth",-1,1,0);
        }
        // The editor hides the order and extension fields. They use the same
        // stable, named patch storage as all other unexposed parameters.
        for(int i=3;i<generators;++i)generator(i);
        for(int i=0;i<generators;++i){
            const auto group="Generator "+Str(i+1);
            rank[i]=add(group,"Position",1,generators,float(i+1),1);
            if(i<3)extraSource[i]=choice(group,"Extended source",genNames);
        }
        juce::StringArray destinations{"None","Pitch","Gain","Pan"};
        for(int i=0;i<generators;++i)for(auto name:{" Pitch"," Level"," Pan"," Shape"," Xmod"})
            destinations.add("Gen "+Str(i+1)+name);
        for(int i=0;i<midiRows;++i){
            const auto prefix=Str(i+1)+" ";
            auto k=add("MIDI CC",prefix+"Value",0,1,0,0);
            if(!i)ccBase=k;
            choice("MIDI CC",prefix+"Target",destinations);
            add("MIDI CC",prefix+"Depth",-1,1,0);
        }
        // A single prefix length rules out invalid, non-contiguous poly chains.
        polyLanes=choice("Mixer","Poly lanes",{"None","Lane 1","Lanes 1-2","All three"},3);
        for(int i=0;i<generators;++i){
            const auto g="Generator "+Str(i+1);
            unison[i]=add(g,"Blend",0,1,1);
            choice(g,"Mode",{"Balanced","Even","Harmonic","Octaves"});
            add(g,"Param",-1,1,0);
        }
        for(int i=0;i<2;++i){
            const Str prefix=i?"Mod ":"Amp ";
            shapeEnv[i]=add("Env curves",prefix+"delay",0,1000,0,.1f,"ms",100);
            add("Env curves",prefix+"hold",0,1000,0,.1f,"ms",100);
            for(auto s:{"A curve","D curve","R curve"})add("Env curves",prefix+s,-1,1,0);
        }
        for(int i=0;i<3;++i){
            const auto g="Lane "+Str(i+1);
            tone[i]=choice(g,"Slope",{"Default","12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct","60 dB/oct","72 dB/oct"});
            add(g,"Filter gain",-12,12,0,.01f,"dB");
        }
        loopStart=add("Sample","Loop start",0,1,0,0);
        add("Sample","Loop length",0,1,1,0);
        add("Sample","Crossfade",0,1,0,0);
        tablePhase=add("Sample","WT phase",-.5f,.5f,0,0);
        tableLimit=add("Sample","WT limit",2000,48000,22050,0,"Hz");
        // Editor membership is independent of signal order and modulation IDs.
        for(int i=0;i<generators;++i)
            groupId[i]=add("Generator "+Str(i+1),"Group",0,generators,0,1);
        for(int k=hostEnd;k<int(controls.size());++k){
            auto& c=at(k);
            // Preserve every continuous value in presets. Readout precision is
            // independent of the interval used for snapping the parameter.
            if(c.step==.001f)c.step=0;
            hosttext::hidden(*this,k);
        }
        // Keep the original patch ID for Length, now used only for grains.
        at(sample+2).label="Grain span";
        // Values that jump at block boundaries instead of ramping.
        for (int k : {bypassId,pitchWheel,modWheel,masterPitch,polyphony,monoMode,glideOn,glideMode,glideTime,bendRange,velocitySens})
            noRamp[k]=true;
        for (int k=lfo;k<lfo+8;++k) noRamp[k]=true;
        jassert(controls.size() <= std::size(val));
    }

    // File presets do not own the instance bend range. Host state and Undo
    // bypass this helper and retain the value exactly as captured.
    void patchBend(juce::ValueTree tree,bool loading) const {
        if(!tree.isValid())return;
        auto h=tree.getChildWithName("HIDDEN");
        const auto& c=controls[size_t(bendRange)];
        if(loading&&!h.isValid()){h=juce::ValueTree("HIDDEN");tree.appendChild(h,nullptr);}
        if(!h.isValid())return;
        for(int i=h.getNumChildren();--i>=0;)
            if(h.getChild(i)["id"].toString()==c.id)h.removeChild(i,nullptr);
        if(loading)h.appendChild(juce::ValueTree("PARAM",{{"id",c.id},{"value",c.parameter->getValue()}}),nullptr);
    }
    // Hidden entries are normalised. Old snapshots predate Blend and stored
    // different ranges for these controls. Decode them with their old ranges.
    void upgradeHidden(juce::ValueTree h) const {
        if(!h.isValid())return;
        // Before separate loop controls, the loop was the Start/Length region.
        for(int j=0;j<2;++j){
            const auto& id=controls[size_t(loopStart+j)].id;
            if(h.getChildWithProperty("id",id).isValid())continue;
            const auto& src=controls[size_t(sample+1+j)];
            auto node=h.getChildWithProperty("id",src.id);
            if(!node.isValid())continue;
            const float x=float(node["value"]);
            if(std::isfinite(x)&&x>=0&&x<=1){
                const float raw=j==0?x*.999f:src.parameter->convertFrom0to1(x);
                if(j==0)node.setProperty("value",raw,nullptr);
                h.appendChild(juce::ValueTree("PARAM",{{"id",id},{"value",raw}}),nullptr);
            }
        }
        if(h.getChildWithProperty("id",controls[size_t(unison[0])].id).isValid())return;
        auto remap=[&](int k,float lo,float hi,float centre=0.f,bool logHz=false){
            const auto& c=controls[size_t(k)];
            auto node=h.getChildWithProperty("id",c.id);
            if(!node.isValid())return;
            const float x=float(node["value"]);
            if(!std::isfinite(x)||x<0||x>1)return;
            juce::NormalisableRange<float> old(lo,hi,c.step);
            if(centre)old.setSkewForCentre(centre);
            const float raw=logHz?lo*std::pow(hi/lo,x):old.convertFrom0to1(x);
            node.setProperty("value",c.parameter->convertTo0to1(clip(raw,c.lo,c.hi)),nullptr);
        };
        for(int i:osc){remap(i+8,1,7);remap(i+9,0,100);}
        for(int i:lane){remap(i,0,7);remap(i+1,20,20000,0,true);remap(i+2,.5f,15,2);}
        for(int i:{env,env+4}){
            remap(i,.1f,8000,150);remap(i+1,1,8000,250);remap(i+3,1,12000,300);
        }
    }
    // The editor holds only an immutable overview. A paint never locks the
    // sample bank, reads voice cursors or extends the lifetime of imported audio.
    static constexpr int maxSampleFrames=3000000;
    struct Overview {
        static constexpr int bins=512;
        float low[bins]{},high[bins]{};
        int frames=0;
        double rate=0;
        bool truncated=false;
        // Left channel at quarter resolution, used only for table previews.
        std::vector<float> tablePoints;
    };
    // Transient transport for the shared sample. Only the audio thread touches
    // readers. Seeking held notes leaves the saved offset and future notes alone.
    std::atomic<float> seekRequest{-1.f}, playCursor{-1.f};
    std::shared_ptr<const Overview> overview;
    std::shared_ptr<const Overview> sampleOverview()const{return std::atomic_load(&overview);}
    struct SampleData {
        orbitgen::SampleBank bank;
        orbitgen::WavetableBank wavetable;
        juce::AudioBuffer<float> wave;
        int count = 0;
        double rate = 0;
        float table(float phase,float frame,int width) const {
            if (count < 2) return 0;
            width=std::min(count,width);
            float pos=phase*width, row=frame*(count/width-1);
            int x=std::min(width-1,int(pos)), a=int(row), b=std::min(count/width-1,a+1);
            auto lookup=[&](int r) {
                auto data=wave.getReadPointer(0)+width*r;
                return data[x]+(pos-x)*(data[(x+1)%width]-data[x]);
            };
            return lookup(a)+(row-a)*(lookup(b)-lookup(a));
        }
    };
    juce::SpinLock waveLock;
    std::unique_ptr<SampleData> audio = std::make_unique<SampleData>();
    void loadFile(juce::File file) override {
        auto next=std::make_unique<SampleData>();
        std::shared_ptr<Overview> view;
        if (file.existsAsFile()) {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
            if (reader && reader->lengthInSamples>1 && reader->sampleRate>0) {
                next->count = int(std::min<juce::int64>(reader->lengthInSamples, maxSampleFrames));
                next->rate=reader->sampleRate;
                next->wave.setSize(2,next->count+1);
                next->wave.clear();
                if (!reader->read(&next->wave,0,next->count,0,true,true)) return;
                if (reader->numChannels==1) next->wave.copyFrom(1,0,next->wave,0,0,next->count);
                juce::FileInputStream input(file);
                juce::MemoryBlock metadata;
                if(input.openedOk())input.readIntoMemoryBlock(metadata,65536);
                const float fileLevel=orbitgen::fileGain(
                    static_cast<const unsigned char*>(metadata.getData()),metadata.getSize());
                for (int c=0;c<2;++c) {
                    auto data=next->wave.getWritePointer(c);
                    for(int j=0;j<next->count;++j)
                        data[j]=std::isfinite(data[j])?clip(data[j]*fileLevel,-4,4):0;
                }
                next->bank.build(next->wave.getArrayOfReadPointers(),2,next->count,next->rate);
                const auto* source=next->wave.getReadPointer(0);
                // The band-limited bank has a fixed 256 x 2048 layout. Keep
                // the selected frame width for arbitrary user imports.
                if(next->count==256*orbitgen::WavetableBank::frameSize)
                    next->wavetable.build(source,256);
                view=std::make_shared<Overview>();
                view->tablePoints.reserve(size_t(next->count+3)/4);
                for(int n=0;n<next->count;n+=4)view->tablePoints.push_back(source[n]);
                view->frames=next->count;view->rate=next->rate;
                view->truncated=reader->lengthInSamples>maxSampleFrames;
                for(int k=0;k<Overview::bins;++k){
                    const int a=k*next->count/Overview::bins;
                    const int b=std::max(a+1,(k+1)*next->count/Overview::bins);
                    for(int c=0;c<2;++c){
                        const auto range=next->wave.findMinMax(c,a,b-a);
                        view->low[k]=std::min(view->low[k],range.getStart());
                        view->high[k]=std::max(view->high[k],range.getEnd());
                    }
                }
            }
        }
        {
            juce::SpinLock::ScopedLockType lock(waveLock);
            next.swap(audio);
            seekRequest.store(-1.f);playCursor.store(-1.f);
        }
        std::atomic_store(&overview,std::shared_ptr<const Overview>(std::move(view)));
    }

    template<class Read> orbitdsp::Envelope::Settings envSettings(int i,Read read)const{
        const int a=env+4*i, b=shapeEnv[i];
        return {read(b)/1000.f,read(a)/1000.f,read(b+1)/1000.f,read(a+1)/1000.f,
                read(a+2),read(a+3)/1000.f,read(b+2),read(b+3),read(b+4)};
    }
    struct Filter {
        float ic1=0, ic2=0;
        float run(float in,float g,float k,int type) {
            float bp=(ic1+g*(in-ic2))/(1+g*(g+k));
            float lp=ic2+bp*g;
            ic1=2*bp-ic1; ic2=2*lp-ic2;
            switch (type) {
                case 2: case 7: return in-k*bp-lp;
                case 3: return bp;
                case 4: return in-k*bp;
                case 5: return in-2*k*bp;
                default: return lp;
            }
        }
    };
    struct Grain { double pos=0, speed=0; float phase=1, step=0, pan=0; };
    struct Generator {
        double travel[stacks]{}, origin[stacks]{}; // cycles since note start, start phase
        float previous=0, noise=0, oldNoise=0, timer=0;
        float seekStart=-1.f;
        orbitgen::SamplerVoice readers[stacks];
        orbitgen::WavetableVoice wave[stacks];
        Grain grains[8];
    };
    using Design=orbitdsp::Filter;
    static Design::Type filterType(int type){
        constexpr Design::Type kinds[]={Design::lowPass,Design::lowPass,Design::highPass,Design::bandPass,
            Design::notch,Design::lowPass,Design::lowPass,Design::highPass,Design::peak,Design::lowShelf,Design::highShelf};
        return kinds[type];
    }
    static int slopeFor(int type,int choice){return choice?choice:(type==6||type==7?2:1);}
    struct LaneState {
        Filter allPass[2];
        Design design;
        int type=0, slope=0;
        float hz=0,q=0,db=0;
        void configure(int mode,int order,float cutoff,float resonance,float decibels,float rate){
            if(mode==type&&order==slope&&cutoff==hz&&resonance==q&&decibels==db)return;
            if(mode!=type||order!=slope){design.reset();allPass[0]=allPass[1]=Filter{};}
            type=mode;slope=order;hz=cutoff;q=resonance;db=decibels;
            if(mode&&mode!=5)design.set(filterType(mode),order,hz,q,juce::Decibels::decibelsToGain(db),rate);
        }
    };
    LaneState sharedFX[3];
    struct Voice {
        int note=-1, chan=0;
        uint64_t id=0;
        bool down=false;
        float velocity=0, random=0, phase[2]{}, hold[2]{};
        orbitdsp::Envelope amp, mod;
        bool releasing=false;
        orbitdsp::Glide slide;
        float startHz=0,endHz=0;
        int segment=0,segmentLength=64;
        Generator gen[generators];
        LaneState fx[3];
    };
    std::vector<Voice> voices=std::vector<Voice>(poly);
    struct Channel {
        float bend=0,wheel=0,pressure=0;
        bool sustain=false;
        uint64_t order[128]{};
        float vel[128]{};
    } channels[16];
    uint64_t counter=0;
    using Stack=orbitdsp::Unison;
    using Layout=std::array<Stack::Voice,stacks>;
    struct StackSpec {
        int count=0,mode=0;
        float cents=0,spread=0,blend=1,param=0;
        bool matches(const StackSpec& other)const{
            return count==other.count&&mode==other.mode&&cents==other.cents&&spread==other.spread&&blend==other.blend&&param==other.param;
        }
        void calculate(Layout& layout)const{
            Stack::layout(layout,count,Stack::Mode(mode),cents,spread,blend,param);
        }
    };
    template<class Read> StackSpec stackSpec(int i,Read read) const {
        const int b=osc[i],u=unison[i],type=juce::roundToInt(read(b));
        const int n=type==7||type==8||type==10?1:juce::roundToInt(read(b+8));
        return {n,juce::roundToInt(read(u+1)),read(b+9),read(b+10),read(u),read(u+2)};
    }
    StackSpec specs[generators];
    Layout layouts[generators];
    float lastNote=-1, increment[2]{};
    void startStack(Generator& gen,int i,int first=0)const{
        if(first==0)gen.seekStart=-1.f;
        for(int j=first;j<specs[i].count;++j){
            const double phase=layouts[i][size_t(j)].phase;
            gen.travel[j]=gen.origin[j]=phase;
            gen.readers[j].start(phase);
            const double start=phase+val[tablePhase];
            const float signedPhase=float(start>.5?start-1.:start);
            gen.wave[j].start(signedPhase);
            if(int(val[osc[i]])==6)gen.travel[j]=gen.origin[j]=signedPhase;
        }
    }
    static float glideHz(Voice& v){
        if(v.slide.elapsed>=v.slide.length)return hz(v.slide.to);
        if(v.segment==0){
            v.startHz=hz(v.slide.pitch());
            v.segmentLength=std::min(64,v.slide.length-v.slide.elapsed);
            auto end=v.slide;end.advance(v.segmentLength);
            v.endHz=hz(end.pitch());
        }
        const float value=v.startHz+(v.endHz-v.startHz)*(float(v.segment)/v.segmentLength);
        v.slide.advance(1);v.segment=(v.segment+1)%v.segmentLength;
        return value;
    }
    uint32_t seed=27;
    float rnd() {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return float(seed>>8)*(1.f/8388608.f)-1.f;
    }
    bool legato() const { return hosttext::index(val[monoMode],2)==0; }
    bool glideAlways() const { return hosttext::index(val[glideMode],2)==0; }
    void trigger(int chan,int note,float vel) {
        int limit=int(val[polyphony]);
        auto pick=voices.data();
        bool overlapping=false;
        for (int i=0;i<limit;++i) {
            auto& v=voices[i];
            if (v.note<0) { pick=&v; continue; }
            overlapping |= v.down;
            if (pick->note>=0 && (v.down!=pick->down ? !v.down : v.id<pick->id)) pick=&v;
        }
        const bool connected=limit==1&&overlapping&&legato();
        const float origin=connected?pick->slide.pitch():lastNote;
        if (!connected) {
            *pick=Voice{};
            pick->amp.start();pick->mod.start();
            pick->random=rnd();
            pick->hold[0]=rnd(); pick->hold[1]=rnd();
            for (int i=0;i<generators;++i) {
                if(i>=3 && val[osc[i]]==0)continue;
                if (val[osc[i]]==8) {
                    pick->gen[i].noise=rnd();
                    pick->gen[i].oldNoise=rnd();
                }
                startStack(pick->gen[i],i);
            }
        }
        pick->segment=0;pick->releasing=false;
        if(val[glideOn]>.5f&&origin>=0&&(overlapping||glideAlways()))
            pick->slide.start(origin,float(note),glideTimeMs(val[glideTime])*.001f,sr);
        else pick->slide.jump(float(note));
        lastNote=float(note);
        pick->id=++counter;
        pick->note=note; pick->chan=chan; pick->velocity=vel; pick->down=true;
    }
    void event(const juce::MidiMessage& m) {
        int c=m.getChannel()-1;
        if (c<0 || c>=16) return;
        auto& channel=channels[c];
        if (m.isNoteOn()) {
            int n=m.getNoteNumber();
            channel.order[n]=counter+1;
            trigger(c,n,channel.vel[n]=m.getFloatVelocity());
        } else if (m.isNoteOff()) {
            int n=m.getNoteNumber();
            channel.order[n]=0;
            if (val[polyphony]==1 && voices[0].note==n && voices[0].chan==c) {
                int prev=int(std::max_element(channel.order,channel.order+128)-channel.order);
                if (channel.order[prev]) {trigger(c,prev,channel.vel[prev]); return;}
            }
            for (auto& v:voices) if(v.chan==c && v.note==n) v.down=false;
        } else if (m.isAllNotesOff() || m.isAllSoundOff()) {
            channel=Channel{};
            for (auto& v:voices) if (v.chan==c) {
                v.down=false;
                if (m.isAllSoundOff()) v.note=-1;
            }
        } else if (m.isPitchWheel()) channel.bend=(m.getPitchWheelValue()-8192)/8192.f;
        else if (m.isChannelPressure()) channel.pressure=m.getChannelPressureValue()/127.f;
        else if (m.isControllerOfType(1)) channel.wheel=m.getControllerValue()/127.f;
        else if (m.isControllerOfType(64)) channel.sustain=m.getControllerValue()>=64;
    }
    static float blep(float phase,float inc) {
        if (phase<inc) { float t=phase/inc-1; return -t*t; }
        if (phase>1-inc) { float t=(phase-1)/inc+1; return t*t; }
        return 0;
    }
    // Residual of every band-limited edge of height -1 at phase `edge` that the
    // oscillator has crossed since `origin` (up to 64 samples back), plus the one
    // it is about to cross within the next sample.
    static float edges(double travel,double origin,float dt,double edge) {
        const double turns=travel-edge;
        const double whole=std::floor(turns);
        const float ph=float(turns-whole), inv=1.f/dt;
        const int crossed=int(std::min(64.,whole-std::floor(origin-edge)));
        float sum=0;
        for(int k=0;k<crossed;++k) {
            const float u=(ph+float(k))*inv+1.f;
            if(u>=float(orbitstep::length)) break;
            sum+=1.f-orbitstep::at(u);
        }
        const float ahead=float(turns-whole-1.)*inv+1.f;
        if(ahead>0) sum-=orbitstep::at(ahead);
        return sum;
    }
    // Saw and pulse with the band-limited step of OrbitStep.h. Forward phase only.
    static float stepWave(int type,double travel,double origin,float dt,float shape) {
        if(type==3) {
            // The saw starts half way up its ramp, so its fundamental starts like a sine.
            const double t=travel+.5;
            float ph=float(t-std::floor(t));
            if(shape!=.5f) {
                const float pivot=.05f+.9f*shape;
                ph=ph<pivot?.5f*ph/pivot:.5f+.5f*(ph-pivot)/(1-pivot);
            }
            return 2*ph-1+2*(edges(travel,origin,dt,.5)-orbitstep::delay*dt);
        }
        const float width=float(.02+.96*shape), ph=float(travel-std::floor(travel));
        // Pulse without its DC component.
        return (ph<width?1.f:-1.f)-(2*width-1)+2*(edges(travel,origin,dt,width)-edges(travel,origin,dt,0));
    }
    static float shapeWave(int type,float t,float dt,float shape) {
        // Move the midpoint of the cycle without changing the cycle length.
        if(type<=3 && shape!=.5f) {
            const float pivot=.05f+.9f*shape;
            t=t<pivot?.5f*t/pivot:.5f+.5f*(t-pivot)/(1-pivot);
        }
        float tri=1-4*std::abs(t-.5f);
        if (type==2) return tri;
        if (type==1) return std::sin(tau*t);
        float saw=2*t-1-blep(t,dt);
        if(type==3) return saw;
        float width=type==4?float(.02+.96*shape):.5f;
        float pulse=(t<width?1.f:-1.f)+blep(t,dt)-blep(frac(t-width),dt);
        if (type==4) return pulse;
        float knots[]={std::sin(tau*t),tri,saw,pulse};
        int k=std::min(2,int(shape*3));
        return knots[k]+(shape*3-k)*(knots[k+1]-knots[k]);
    }

    struct Pair {
        float l=0,r=0;
        void add(Pair v) { l+=v.l; r+=v.r; }
        void pan(float gain,float balance) {
            balance=clip(balance,-1,1);
            l*=gain*std::sqrt(1-balance); r*=gain*std::sqrt(1+balance);
        }
    };
    Pair granulate(Generator& gen,double step,float shape) {
        auto a=val+sample;
        auto len=a[4]*.001f*sr;
        if ((gen.timer-=1)<=0) {
            for (auto& grain: gen.grains) if (grain.phase>=1) {
                grain.pos=clip(a[1]+a[2]*shape+rnd()*a[6])*double(audio->count-1);
                grain.speed=step*std::exp2(a[7]*rnd()/12.f)*((rnd()+1)*.5f<a[9]?-1:1);
                grain.pan=rnd()*a[8];
                grain.phase=0;
                grain.step=1.f/len;
                break;
            }
            gen.timer+=len/a[5];
        }
        Pair out;
        for (auto& grain:gen.grains) if (grain.phase<1) {
            Pair block;
            if(grain.pos>=0&&grain.pos<audio->count)
                audio->bank.read(grain.pos,std::abs(grain.speed),block.l,block.r);
            block.pan((1-std::cos(tau*grain.phase))*.5f/std::sqrt(a[5]),grain.pan);
            out.add(block);
            grain.pos+=grain.speed;
            grain.phase+=grain.step;
        }
        return out;
    }
    orbitgen::SamplerSettings samplerSettings()const{
        return {val[sample+1],val[loopStart],val[loopStart+1],val[loopStart+2],
                orbitgen::Loop(int(val[sample+3])),rootHz};
    }
    Pair renderGenerator(Voice& v,int i,float base,float note,const float* mod,bool held) {
        auto& gen=v.gen[i];
        auto a=val+osc[i];
        int type=int(a[0]);
        if (!type) return {};
        auto x=val+xmod+4*i;
        int from=int(x[0])-1;
        if(from<0&&i<3)from=int(val[extraSource[i]])-1;
        if(from>=generators || (from>=0&&val[osc[from]]==0))from=-1;
        float amount=from<0 ? 0.f : clip(x[2]+mod[4],-1,1);
        float cross=from<0 ? 0.f : clip(v.gen[from].previous,-1,1)*amount;
        int mode=int(x[1]);
        float shape=clip(a[2]+mod[3]+(mode==4?cross:0));
        const float offset=a[4]+a[5]*.01f+clip(mod[0],-2,2)*24;
        const float pitched=offset==0?base:v.slide.elapsed<v.slide.length?
            base*std::exp2(offset/12.f):orbitgen::noteHz(note+offset);
        float f=pitched*a[6]+a[7];
        if(mode==1) f*=1+4*cross;
        if(mode==2) f*=std::exp2(4*cross);
        f=clip(f,-.48f*sr,.48f*sr);
        int n=(type==7 || type==8 || type==10) ? 1 : int(a[8]);
        Pair sum;
        if(type==10) sum=granulate(gen,orbitgen::phaseStep(f,sr)*audio->rate/rootHz,shape);
        else if(type==9){
            auto settings=samplerSettings();
            if(gen.seekStart>=0)settings.start=gen.seekStart;
            for(int j=0;j<n;++j){
                const auto& layer=layouts[i][size_t(j)];
                const float step=orbitgen::phaseStep(float(f*layer.ratio),sr);
                Pair y;
                if(gen.readers[j].render(audio->bank,settings,step,held,y.l,y.r)){
                    sum.l+=y.l*layer.left;
                    sum.r+=y.r*layer.right;
                }
            }
        }
        else if(type==6 && audio->wavetable.frames && int(val[sample+10])==3){
            const auto& table=audio->wavetable;
            const float frame=shape*(table.frames-1);
            for(int j=0;j<n;++j){
                const auto& layer=layouts[i][size_t(j)];
                const float step=orbitgen::wavetableStep(float(f*layer.ratio),sr);
                const float value=gen.wave[j].render(table,frame,step,sr,val[tableLimit],mode==0?2.f*cross:0.f);
                sum.l+=value*layer.left;
                sum.r+=value*layer.right;
            }
        }
        else for (int j=0;j<n;++j) {
            const auto& layer=layouts[i][size_t(j)];
            float freq=float(f*layer.ratio);
            float dt=clip(orbitgen::wavetableStep(freq,sr),-.48f,.48f);
            const double place=gen.travel[j]+(mode==0?2*cross:0);
            const float phase=float(place-std::floor(place));
            const double before=std::floor(gen.travel[j]);
            gen.travel[j]+=dt;
            const bool turned=std::floor(gen.travel[j])!=before;
            Pair y;
            {
                float value=0;
                if (type==7) {
                    // White at zero, progressively darker with increasing shape.
                    float c=std::exp2(-shape*8.f);
                    gen.noise+=c*(rnd()-gen.noise);
                    value=gen.noise*std::sqrt((2-c)/c);
                } else if (type==8) {
                    const float t=shape>0?clip(phase/shape):1;
                    value=gen.oldNoise+(gen.noise-gen.oldNoise)*t*t*(3-2*t);
                    if (turned) { gen.oldNoise=gen.noise; gen.noise=rnd(); }
                } else if(type==6) value=audio->table(phase,shape,256<<int(val[sample+10]));
                else if(type==2 && std::abs(dt)>1.0e-6f) value=orbitstep::triangle(place+.25,dt,shape==.5f?.5:.05+.9*shape);
                else if((type==3 || type==4) && dt>1.0e-6f) value=stepWave(type,place,gen.origin[j],dt,shape);
                else value=shapeWave(type,type==3?frac(phase+.5f):type==2?frac(phase+.25f):phase,std::abs(dt),shape);
                y={value,value};
            }
            y.l*=layer.left;y.r*=layer.right;
            sum.add(y);
        }
        float level=clip(a[1]+mod[1],0,2);
        if(mode==3) level*=1-std::abs(amount)+cross;
        sum.pan(level,a[11]+mod[2]);
        return sum;
    }
    static float drive(float s,int type,float g,float bias) {
        if(!type) return s;
        auto distort=[&](float t) {
            if(type==1) return std::tanh(t);
            if(type==2) return clip(t,-1,1);
            if(type==3) return std::sin(t);
            return 1-4*std::abs(frac((t+1)*.25f)-.5f);
        };
        return distort(s*g+bias)-distort(bias);
    }
    Pair laneFX(LaneState& state,int note,int i,Pair in,const float* mod) const {
        auto a=val+lane[i];
        int filter=int(a[0]), sat=int(a[4]);
        float g=0,k=0,boost=1;
        if(filter||state.type){
            const float cutoff=a[1]*std::exp2(clip(mod[0]*7+(note-60)*a[3]/12,-12,12));
            const float q=clip(a[2]+mod[1]*10,.1f,12);
            state.configure(filter,slopeFor(filter,int(val[tone[i]])),cutoff,q,val[tone[i]+1],sr);
            if(filter==5){g=std::tan(tau*.5f*clip(cutoff/sr,.0001f,.46f));k=1/q;}
        }
        if(sat) boost=juce::Decibels::decibelsToGain(clip(a[5]+mod[2]*36,0,48));
        const float gain=hosttext::gainAmp(val[laneGain[i]]), mix=val[laneMix[i]];
        auto channel=[&](float dry,int ch) {
            float wet=dry;
            if (a[7]==0) wet=drive(wet,sat,boost,a[6]);
            if(filter==5)wet=state.allPass[ch].run(wet,g,k,5);
            else if(filter)wet=state.design.tick(wet,ch);
            if (a[7]!=0) wet=drive(wet,sat,boost,a[6]);
            return gain*(dry+mix*(wet-dry));
        };
        return { channel(in.l,0),channel(in.r,1) };
    }
    float lfoTick(Voice& v,int i) {
        auto a=val+lfo+4*i;
        float t=frac(v.phase[i]+a[3]);
        v.phase[i]+=increment[i];
        if (v.phase[i]>=1) { v.phase[i]-=1; v.hold[i]=rnd(); }
        switch(int(a[0])) {
            case 1:return 1-4*std::abs(t-.5f);
            case 2:return 2*t-1;
            case 3:return t<.5f?1.f:-1.f;
            case 4:return v.hold[i];
            default:return std::sin(t*tau);
        }
    }
    struct Frame {
        Pair sum[4];
        uint64_t newest=0;
        int note=60;
        float mods[9]{};
    };
    void routeVoice(Voice& v,Pair (&buses)[4],const float* laneMods,float gain,float pan,Frame& frame) {
        for(int i=0;i<routing.perVoice;++i)if(routing.run[i])
            buses[routing.output[i]].add(laneFX(v.fx[i],v.note,i,buses[i],laneMods+3*i));
        // The envelope applies exactly once, where each voice enters the mix.
        for(int i=routing.perVoice;i<4;++i){
            buses[i].pan(gain,pan);
            frame.sum[i].add(buses[i]);
        }
        // Shared effects have one modulation context. Use the newest active voice.
        if(routing.perVoice<3 && v.id>=frame.newest){
            frame.newest=v.id; frame.note=v.note;
            std::copy_n(laneMods,9,frame.mods);
        }
    }
    Pair mixLanes(Frame& frame) {
        for(int i=routing.perVoice;i<3;++i)if(routing.run[i])
            frame.sum[routing.output[i]].add(laneFX(sharedFX[i],frame.note,i,frame.sum[i],frame.mods+3*i));
        return frame.sum[3];
    }
    void updateRouting() {
        const auto next=laneRouting([this](int k){return val[k];});
        for(int i=0;i<3;++i){
            if((i<routing.perVoice)!=(i<next.perVoice) || routing.run[i]!=next.run[i] ||
               routing.input[i]!=next.input[i]){
                sharedFX[i]=LaneState{};
                for(auto& v:voices)v.fx[i]=LaneState{};
            }
        }
        routing=next;
    }
    void renderVoice(Voice& v,Frame& frame) {
        auto& chan=channels[v.chan];
        if(!v.down&&!chan.sustain)v.releasing=true;
        const bool held=!v.releasing;
        const auto read=[this](int i){return val[i];};
        const float amp=v.amp.tick(envSettings(0,read),sr,held);
        if(!v.amp.active){v.note=-1;return;}
        const float sources[]={0,amp,v.mod.tick(envSettings(1,read),sr,held),lfoTick(v,0),
            lfoTick(v,1),v.velocity,(v.note-60)/60.f,clip(chan.wheel+val[modWheel]),chan.pressure,v.random};
        float mods[3+5*generators+9]{};
        for (int i=0;i<routes;++i) {
            auto route=val+matrix+3*i;
            int src=int(route[0]);
            if (src>0) {
                float input=src<10?sources[src]:val[src<18?macro+src-10:automation+src-18];
                const int to=int(route[1]);
                mods[to<18?to:3+5*generators+(to-18)]+=route[2]*input;
            }
        }
        for(int j=0;j<midiRows;++j){
            auto a=val+ccBase+3*j;
            if(a[1]>=1)mods[int(a[1])-1]+=a[0]*a[2];
        }
        float bend=clip(chan.bend+2*(val[pitchWheel]-.5f),-1,1);
        const float offset=120*(val[masterPitch]-.5f)+bend*val[bendRange]+24*clip(mods[0],-2,2);
        float base=v.slide.elapsed<v.slide.length?glideHz(v)*std::exp2(offset/12.f):hz(v.note+offset);
        Pair buses[4]{};
        float previous[generators];
        for(int j=0;j<playingCount;++j){
            const int i=playing[j];
            const auto y=renderGenerator(v,i,base,v.note+offset,mods+3+5*i,held);
            previous[j]=.5f*(y.l+y.r);
            int send=int(val[osc[i]+3]);
            if (send<4 && routing.input[send]) buses[send].add(y);
        }
        // Publish only after all generators render, keeping feedback one sample late.
        for(int j=0;j<playingCount;++j)v.gen[playing[j]].previous=previous[j];
        routeVoice(v,buses,mods+3+5*generators,
                   amp*(1-val[velocitySens]*(1-v.velocity))*clip(1+mods[1],0,2),mods[2],frame);
    }
    // Show the main read head of the newest held voice, once per block.
    // During crossfades this tracks the main leg, not the blended second read.
    float cursorPosition(int slot)const{
        const Voice* newest=nullptr;
        for(const auto& v:voices)if(v.note>=0&&!v.releasing&&(!newest||v.id>newest->id))newest=&v;
        if(!newest||!audio->count)return -1;
        const auto& gen=newest->gen[slot];
        const auto s=samplerSettings();
        const double perCycle=audio->rate/(double(rootHz)*audio->count);
        double pos=(gen.seekStart>=0?gen.seekStart:s.start)+gen.readers[0].cycles*perCycle;
        const double a=s.loopStart,n=std::min(1.-a,std::max(perCycle,double(s.loopLength)));
        using Loop=orbitgen::Loop;
        if(s.loop!=Loop::off&&n*audio->count>=1&&pos>=a+n){
            const double past=pos-a-n;
            if(s.loop==Loop::pingPong)pos=a+std::abs(n-std::fmod(past,2*n));
            else if(s.loop==Loop::reverse){
                const double fade=std::min(n*s.crossfade,1.-a-n),since=past-(n-.5*fade);
                pos=since<0?a+n-past:a+n+fade-std::fmod(since,n);
            }
            else pos=a+std::fmod(past,n);
        }
        return s.loop==Loop::off&&pos>=1?-1.f:clip(float(pos));
    }
    void prepare(double rate,int) override {
        seekRequest.store(-1.f);playCursor.store(-1.f);
        sr=float(rate); counter=0; lastNote=-1; seed=27; firstBlock=true;
        for(auto& v:voices) v=Voice{};
        for(auto& channel:channels) channel=Channel{};
        for(auto& fx:sharedFX)fx=LaneState{};
    }
    void process(juce::AudioBuffer<float>& stereo,juce::MidiBuffer& midi,double bpm) override {
        stereo.clear();
        // Ramp continuous performance controls for 5 ms, carrying ramps across
        // small host buffers. Choices and stepped values always jump together.
        int active[controlsMax], count=0;
        for(int i=0;i<int(controls.size());++i) {
            const auto& c=controls[size_t(i)];
            const float input=p(i);
            float target=std::isfinite(input)?clip(input,c.lo,c.hi):c.initial;
            if(c.step==1) target=std::round(target);
            if(firstBlock || c.step==1 || noRamp[i]) {
                val[i]=goal[i]=target; remaining[i]=0;
            } else if(target!=goal[i]) {
                goal[i]=target;
                remaining[i]=std::max(1,int(.005f*sr));
                ramp[i]=(target-val[i])/remaining[i];
            }
            if(remaining[i]) active[count++]=i;
        }
        firstBlock=false;
        juce::SpinLock::ScopedTryLockType lock(waveLock);
        if (!lock.isLocked()) {
            for(auto evt:midi) if (evt.numBytes<=3) event(evt.getMessage());
            return;
        }
        for(int i=int(val[polyphony]);i<poly;++i) if(voices[i].note>=0) voices[i]=Voice{};
        updateRouting();
        rootHz=orbitgen::noteHz(val[sample]);
        for(int i=0;i<2;++i) {
            auto a=val+lfo+4*i;
            increment[i]=(a[2]>0 ? float(bpm/60.)*std::exp2(a[2]-4) : a[1])/sr;
        }
        auto orderedSlots=ordered([this](int k){return val[k];});
        playingCount=orderedSlots.count;
        for(int i=0;i<generators;++i){
            const int type=int(val[osc[i]]);
            if(!type){lastType[i]=0;continue;}
            auto next=stackSpec(i,[this](int k){return goal[k];});
            const bool changed=type!=lastType[i];
            const int prev=specs[i].count;
            if(!specs[i].matches(next)){
                specs[i]=next;
                next.calculate(layouts[i]);
            }
            if(changed||next.count>prev){
                for(auto& v:voices)if(v.note>=0){
                    if(changed)v.gen[i]=Generator{};
                    startStack(v.gen[i],i,changed?0:prev);
                }
            }
            lastType[i]=type;
        }
        const float seek=seekRequest.exchange(-1.f,std::memory_order_relaxed);
        int sampler=-1;
        for(int slot=0;slot<playingCount;++slot){
            const int i=playing[slot]=orderedSlots.ids[slot];
            if(int(val[osc[i]])!=9)continue;
            if(sampler<0)sampler=i;
            if(seek>=0&&audio->count)for(auto& v:voices)if(v.note>=0&&!v.releasing){
                auto& gen=v.gen[i];
                gen.seekStart=clip(seek);
                for(int j=0;j<specs[i].count;++j)gen.readers[j].start(layouts[i][size_t(j)].phase);
            }
        }
        // Each note plays at a quarter of full scale at unity gain, like the
        // reference's default output module. No output limiting, also like it.
        float gain=.25f*hosttext::gainAmp(val[masterGain]);
        auto l=stereo.getWritePointer(0), r=stereo.getWritePointer(1);
        auto iter=midi.begin();
        for(int frame=0;frame<stereo.getNumSamples();++frame) {
            for(int j=count-1;j>=0;--j) {
                const int i=active[j];
                if(--remaining[i]) val[i]+=ramp[i];
                else { val[i]=goal[i]; active[j]=active[--count]; }
            }
            while(iter!=midi.end() && (*iter).samplePosition<=frame) {
                if ((*iter).numBytes<=3) event((*iter).getMessage());
                ++iter;
            }
            Frame mix;
            for(int i=0;i<int(val[polyphony]);++i) if(voices[i].note>=0)renderVoice(voices[i],mix);
            const Pair out=mixLanes(mix);
            l[frame]=out.l*gain;
            r[frame]=out.r*gain;
        }
        playCursor.store(sampler>=0?cursorPosition(sampler):-1.f,std::memory_order_relaxed);
    }
};
