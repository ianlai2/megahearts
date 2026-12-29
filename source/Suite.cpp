#include "Filters.h"
#include "Ember.h"
#include "Orbit.h"
#include "Tables.h"
#include "Rack.h"
#include "Visuals.h"

namespace pw {
using namespace juce;
using S=String;
using State=AudioProcessorValueTreeState;
const char* names[]={"Contour","Imprint","Drift","Ember","Prism","Divide","Orbit","Fold","Vertex","Relay"};
const char* descriptions[]={"31-BAND GRAPHIC EQ","STEREO CONVOLUTION","PHASE DISPERSION","DYNAMIC SATURATION","WAVETABLE FILTER","MULTIBAND RACK","POLYPHONIC SYNTH","WAVETABLE SHAPER","PARAMETRIC EQ","SERIAL / PARALLEL RACK"};
const uint32 inks[]={0xff53dfc0,0xff92baff,0xffb39bff,0xffff9467,0xffbeef75,0xff51d9ed,0xffffac73,0xffff82ad,0xff6cbaff,0xffe3d379};
std::unique_ptr<Engine> makeDevice(int i){
    switch(i){
    case 0:return std::make_unique<Equalizer>(true);
    case 1:return std::make_unique<Convolver>();
    case 2:return std::make_unique<Drift>();
    case 3:return std::make_unique<Ember>();
    case 4:return std::make_unique<FilterTable>();
    case 5:return std::make_unique<Rack>(true);
    case 6:return std::make_unique<Orbit>();
    case 7:return std::make_unique<ShaperTable>();
    case 8:return std::make_unique<Equalizer>(false);
    default:return std::make_unique<Rack>(false);
    }
}
// A parameter whose host text is computed from the normalised value.
template<class P> struct NormText final : P {
    std::function<S(double,int)> text;
    template<class... A> explicit NormText(std::function<S(double,int)> t,A&&... a):P(std::forward<A>(a)...),text(std::move(t)){}
    String getText(float v,int n)const override{return text(double(v),n);}
    // A name given by the user (macros) replaces the built-in host name.
    S title;
    CriticalSection titleLock;
    void rename(S t){const ScopedLock guard(titleLock);title=t;}
    S custom()const{const ScopedLock guard(titleLock);return title;}
    String getName(int n)const override{auto t=custom();return t.isEmpty()?P::getName(n):t.substring(0,n);}
};
// A float parameter that reports a fixed number of discrete steps to the host
// while keeping its own curve and text.
template<class P> struct Stepped final : P {
    int steps;
    std::function<S(double,int)> text;
    template<class... A> explicit Stepped(int n,std::function<S(double,int)> t,A&&... a):P(std::forward<A>(a)...),steps(n),text(std::move(t)){}
    bool isDiscrete()const override{return true;}
    int getNumSteps()const override{return steps;}
    String getText(float v,int n)const override{return text?text(double(v),n):S(this->convertFrom0to1(v),2);}
};
S paramID(const Engine::Control& c,int i){return c.id.isNotEmpty()?c.id:"p"+S(i);}
std::unique_ptr<RangedAudioParameter> makeParameter(const Engine::Control& c,int i){
    ParameterID id{paramID(c,i),1};
    auto name=c.hostName.isNotEmpty()?c.hostName:c.group+" / "+c.label;
    auto toText=c.toText;auto fromText=c.fromText;
    if(c.boolean){
        auto labels=c.options.size()==2?c.options:StringArray{"Off","On"};
        auto attrs=AudioParameterBoolAttributes().withLabel(c.unit)
            .withStringFromValueFunction([toText,labels](bool b,int n){return toText?toText(b?1.f:0.f,n):labels[b?1:0];})
            .withValueFromStringFunction([fromText,labels](const S& t){return fromText?fromText(t)>=.5f:t.trim().equalsIgnoreCase(labels[1]);});
        if(c.normText&&!fromText)attrs=attrs.withValueFromStringFunction([show=c.normText](const S& t){return pwtext::invert(show,t)>=.5;});
        if(c.normText)return std::make_unique<NormText<AudioParameterBool>>(c.normText,id,name,c.initial>=.5f,attrs);
        return std::make_unique<AudioParameterBool>(id,name,c.initial>=.5f,attrs);
    }
    if(c.options.size()){
        auto attrs=AudioParameterChoiceAttributes().withLabel(c.unit);
        if(toText)attrs=attrs.withStringFromValueFunction([toText](int v,int n){return toText(float(v),n);});
        if(fromText)attrs=attrs.withValueFromStringFunction([fromText](const S& t){return int(std::lround(fromText(t)));});
        return std::make_unique<AudioParameterChoice>(id,name,c.options,int(c.initial),attrs);
    }
    NormalisableRange<float> range(c.lo,c.hi,c.step);
    if(c.toNorm&&c.fromNorm){
        auto to=c.toNorm,from=c.fromNorm;
        range=NormalisableRange<float>(c.lo,c.hi,[from](float,float,float t){return from(t);},[to](float,float,float x){return to(x);});
        range.interval=c.step;
    }else{
        if(c.centre!=0 && c.centre>c.lo && c.centre<c.hi)range.setSkewForCentre(c.centre);
        if(c.unit=="Hz"&&c.lo>=20&&c.hi>=1000){
            range=NormalisableRange<float>(c.lo,c.hi,
                [](float a,float b,float t){return a*std::pow(b/a,t);},
                [](float a,float b,float x){return std::log(x/a)/std::log(b/a);});
            range.interval=c.step;
        }
    }
    auto attrs=AudioParameterFloatAttributes().withLabel(c.unit);
    if(toText)attrs=attrs.withStringFromValueFunction([toText](float v,int n){return toText(v,n);});
    if(fromText)attrs=attrs.withValueFromStringFunction([fromText](const S& t){return fromText(t);});
    else if(c.normText)attrs=attrs.withValueFromStringFunction([show=c.normText,range,init=c.initial](const S& t){
        double n=pwtext::invert(show,t);return n<0?init:range.convertFrom0to1(float(n));});
    if(c.hostSteps>1)return std::make_unique<Stepped<AudioParameterFloat>>(c.hostSteps,c.normText,id,name,range,c.initial,attrs);
    if(c.normText)return std::make_unique<NormText<AudioParameterFloat>>(c.normText,id,name,range,c.initial,attrs);
    return std::make_unique<AudioParameterFloat>(id,name,range,c.initial,attrs);
}
State::ParameterLayout layout(Engine& e){
    State::ParameterLayout l;
    int i=0;
    bool ownBypass=false;
    for(auto& c:e.controls){
        if(!c.hidden)l.add(makeParameter(c,i));
        ownBypass|=c.bypass&&!c.hidden;
        ++i;
    }
    // Every reference device ends its host list with "Bypass" (unless placed earlier).
    // Their trailing "MIDI" entries are the VST3 wrapper's controller proxies, which
    // JUCE adds because every device has a MIDI input (see CMakeLists.txt).
    if(!ownBypass)l.add(std::make_unique<NormText<AudioParameterBool>>([](double v,int){return S(v>.5?"On":"Off");},ParameterID{"bypass",1},"Bypass",false));
    return l;
}
// A parameter that is not exposed to the host. Keeps p() working through a
// plain-value atomic that follows every setValueNotifyingHost call.
struct Hidden final : AudioProcessorParameter::Listener {
    std::unique_ptr<RangedAudioParameter> param;
    std::atomic<float> raw{0};
    std::function<void(float)> changed;
    std::function<void(bool)> gesture;
    explicit Hidden(std::unique_ptr<RangedAudioParameter> p):param(std::move(p)){
        raw.store(param->convertFrom0to1(param->getValue()));param->addListener(this);
    }
    ~Hidden()override{param->removeListener(this);}
    void parameterValueChanged(int,float v)override{raw.store(param->convertFrom0to1(v));if(changed)changed(v);}
    void parameterGestureChanged(int,bool on)override{if(gesture)gesture(on);}
};
// Keeps the 0..1 value of a host parameter exactly as it was set (see Engine::n).
struct HostValue final : AudioProcessorParameter::Listener {
    RangedAudioParameter& param;
    std::atomic<float> exact;
    explicit HostValue(RangedAudioParameter& p):param(p),exact(p.getValue()){param.addListener(this);}
    ~HostValue()override{param.removeListener(this);}
    void parameterValueChanged(int,float v)override{exact.store(v,std::memory_order_relaxed);}
    void parameterGestureChanged(int,bool)override{}
};
extern S pwDefaultPreset;
struct Processor final : AudioProcessor, AudioProcessorParameter::Listener {
    int id;
    std::unique_ptr<Engine> eng;
    State state;
    std::vector<std::unique_ptr<HostValue>> hostValues;   // after state: released before its parameters
    static constexpr int fftN=4096;
    std::array<std::atomic<float>,fftN> audio{};
    std::atomic<int> head{0};
    std::atomic<float> meter[4]{};
    std::atomic<double> rate{48000};
    CriticalSection fileLock;
    S wave;
    int page=-1;                      // editor page (group in creation order); -1 = first in the list
    std::atomic<float> uiScale{1.f};  // editor size relative to 1016x690, saved with the host session
    std::vector<std::unique_ptr<Hidden>> hidden;
    AudioProcessorParameter* bypassParam=nullptr;
    AudioBuffer<float> bypassDelay;
    int bypassPos=0;
    static BusesProperties io(int i){
        BusesProperties b;
        // Names, order, width and default state as measured on the references.
        const auto stereo=AudioChannelSet::stereo();
        if(i!=6)b.addBus(true,"In",stereo,true);
        if(hasSidechain(i))b.addBus(true,"Aux #1",stereo,true);
        b.addBus(false,"Out",stereo,true);
        if(i==5)for(int n=1;n<=5;n++)b.addBus(false,"Aux #"+S(n),stereo,true);
        return b;
    }
    static bool hasSidechain(int i){return i==0||i==5||i==8||i==9;}
    // Sidechain copy: the input channels may be the same memory as output channels.
    AudioBuffer<float> side,monoRight;
    std::array<std::atomic<float>,fftN> sideAudio{};
    std::atomic<int> sideHead{0};
    std::atomic<bool> sideActive{false};
    // MIDI CC bindings and automation slots, by engine control index.
    std::vector<std::atomic<int>> ccOf;               // controller number or -1
    std::atomic<int> learning{-1};
    std::array<RangedAudioParameter*,65> slotParam{}; // host parameters of slots 1-64
    std::array<std::atomic<int>,65> slotTarget;       // control or -1
    std::vector<int> slotAt;                          // host parameter index -> slot, 0 = none
    static bool& linking(){static thread_local bool on=false;return on;}
    static void link(RangedAudioParameter* p,float v){linking()=true;p->setValueNotifyingHost(v);linking()=false;}
    void parameterValueChanged(int index,float v)override{
        if(linking()||!isPositiveAndBelow(index,int(slotAt.size()))||!slotAt[size_t(index)])return;
        const int k=slotTarget[size_t(slotAt[size_t(index)])];
        if(k>=0)link(eng->controls[size_t(k)].parameter,v);
    }
    void parameterGestureChanged(int,bool)override{}
    bool valid(int k)const{return isPositiveAndBelow(k,int(ccOf.size()));}
    int automationSlot(int k)const{
        if(k>=0)for(int n=1;n<=64;n++)if(slotTarget[size_t(n)]==k)return n;
        return 0;
    }
    // Slots drive controls that are not host parameters themselves. Assigning sets the
    // slot to the control's value, so nothing jumps; afterwards both move together.
    bool setAutomationSlot(int k,int slot){
        if(!valid(k)||slot<0||slot>64)return false;
        auto& c=eng->controls[size_t(k)];
        if(slot){
            const int owner=slotTarget[size_t(slot)];
            if(!c.hidden||!slotParam[size_t(slot)]||(owner>=0&&owner!=k))return false;
        }
        if(int old=automationSlot(k))slotTarget[size_t(old)]=-1;
        if(slot){link(slotParam[size_t(slot)],c.parameter->getValue());slotTarget[size_t(slot)]=k;}
        return true;
    }
    // Macros 1-8 of Divide, Orbit and Relay can be renamed. The name is the host
    // parameter's title and is saved with the state.
    using Macro=NormText<AudioParameterFloat>;
    Macro* macro(int k)const{
        if(!valid(k)||eng->controls[size_t(k)].group!="Macros")return nullptr;
        return dynamic_cast<Macro*>(eng->controls[size_t(k)].parameter);
    }
    S controlName(int k)const{if(auto* m=macro(k))if(auto t=m->custom();t.isNotEmpty())return t;return eng->controls[size_t(k)].label;}
    void renameMacro(int k,S name){
        if(auto* m=macro(k)){m->rename(cleanName(name));updateHostDisplay(ChangeDetails().withParameterInfoChanged(true));}
    }
    static S cleanName(const S& t){return t.removeCharacters("\r\n\t").trim().substring(0,32);}
    MidiKeyboardState keys;                           // Orbit's on-screen keyboard
    int midiCC(int k)const{return valid(k)?ccOf[size_t(k)].load():-1;}
    int learningControl()const{return learning;}
    void learnMidi(int k){learning=valid(k)?k:-1;}
    void clearMidi(int k){if(valid(k))ccOf[size_t(k)]=-1;}
    void controllers(const MidiBuffer& midi){
        for(const auto event:midi){
            if(event.numBytes!=3||(event.data[0]&0xf0)!=0xb0)continue;
            const int cc=event.data[1];
            const int want=learning.exchange(-1);
            if(valid(want))ccOf[size_t(want)]=cc;
            for(size_t k=0;k<ccOf.size();k++)if(ccOf[k]==cc)eng->controls[k].parameter->setValueNotifyingHost(event.data[2]/127.f);
        }
    }
    Processor(int i):AudioProcessor(io(i)),id(i),eng(makeDevice(id)),state(*this,nullptr,Identifier(names[id]),layout(*eng)),ccOf(eng->controls.size()){
        for(auto& c:ccOf)c=-1;
        for(auto& t:slotTarget)t=-1;
        for(auto& v:sideAudio)v.store(0);
        slotAt.resize(size_t(getParameters().size()),0);
        int k=0;
        for(auto& c:eng->controls){
            if(c.hidden){
                hidden.push_back(std::make_unique<Hidden>(makeParameter(c,k)));
                c.parameter=hidden.back()->param.get();c.raw=&hidden.back()->raw;
                hidden.back()->changed=[this,k](float v){if(!linking())if(int n=automationSlot(k))link(slotParam[size_t(n)],v);};
                hidden.back()->gesture=[this,k](bool on){if(int n=automationSlot(k)){if(on)slotParam[size_t(n)]->beginChangeGesture();else slotParam[size_t(n)]->endChangeGesture();}};
            }else{c.parameter=state.getParameter(paramID(c,k));c.raw=state.getRawParameterValue(paramID(c,k));if(c.parameter){hostValues.push_back(std::make_unique<HostValue>(*c.parameter));c.exact=&hostValues.back()->exact;}}
            if(c.bypass&&!c.hidden)bypassParam=c.parameter;
            if(c.hostName.startsWith("Automation slot "))if(int n=c.hostName.substring(16).getIntValue();n>=1&&n<=64){
                slotParam[size_t(n)]=c.parameter;slotAt[size_t(c.parameter->getParameterIndex())]=n;c.parameter->addListener(this);
            }
            ++k;
        }
        if(!bypassParam)bypassParam=state.getParameter("bypass");
        for(auto& sample:audio)sample.store(0);
        for(auto& m:meter)m.store(0);
        // A preset set as the default applies to new instances, before host recall.
        File start=pwDefaultPreset.isNotEmpty()?File(File::isAbsolutePath(pwDefaultPreset)?pwDefaultPreset:S())
            :File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Prism Works").getChildFile(names[id]).getChildFile("Default.pwp");
        if(start.existsAsFile()&&start.getSize()<=4000000)apply(presetTree(ValueTree::fromXml(start.loadFileAsString()),true));
    }
    ~Processor()override{for(auto* p:slotParam)if(p)p->removeListener(this);}
    bool supportsFile()const{return id==1||id==4||id==6||id==7;}
    S fileName(){ScopedLock guard(fileLock);return wave;}
    void setFile(S path){
        if(!supportsFile())return;
        ScopedLock guard(fileLock);
        wave=path;
        File f;
        if(File::isAbsolutePath(path)&&(path.endsWithIgnoreCase(".wav")||path.endsWithIgnoreCase(".flac")))f=File(path);
        eng->loadFile(f.existsAsFile()?f:File());
    }
    const S getName() const override{return S("PW ")+names[id];}
    bool acceptsMidi()const override{return true;}
    bool producesMidi()const override{return false;}
    double getTailLengthSeconds()const override{return id==1?30.:id==5||id==9||id==6?15.:2.;}
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int)override{}
    const S getProgramName(int)override{return "Current";}
    void changeProgramName(int,const S&)override{}
    void prepareToPlay(double sr,int n)override{
        eng->offline=isNonRealtime();
        rate=sr;eng->viewRate.store(sr);eng->prepare(sr,std::max(n,1));setLatencySamples(eng->latency());
        // Room for a latency that changes while playing: Vertex's Oversample, Prism's Phase.
        delayRoom=std::max(std::max(64,eng->latency()+1),id==4?tablefx::Designer::half(sr)+1:0);
        bypassDelay.setSize(2,delayRoom);
        bypassDelay.setSize(2,eng->latency()+1,false,false,true);bypassDelay.clear();bypassPos=0;
        firstBlock=true;maxBlock=std::max(n,1);headMidi.ensureSize(4096);
        side.setSize(2,std::max(n,1));monoRight.setSize(1,std::max(n,1));sideActive=false;
    }
    AudioProcessorParameter* getBypassParameter()const override{return bypassParam;}
    // Stereo view of the main bus. The references accept mono: a mono input feeds both
    // sides, and a mono output is the left channel (measured on Snap Heap).
    // Copies the sidechain out first, then clears every channel beyond the main output.
    Buffer mainBus(Buffer& b){
        const int n=b.getNumSamples(),total=b.getNumChannels();
        const int in=getMainBusNumInputChannels(),out=getMainBusNumOutputChannels();
        eng->sidechain={};eng->auxOut={};
        const int extra=hasSidechain(id)?getChannelCountOfBus(true,1):0;
        bool fed=extra>0&&total>=in+extra;
        if(fed){
            side.setSize(2,n,false,false,true);
            for(int c=0;c<2;c++)side.copyFrom(c,0,b,in+std::min(c,extra-1),0,n);
            eng->sidechain={side.getReadPointer(0),side.getReadPointer(1)};
            int w=sideHead.load();
            for(int j=0;j<n;j++){sideAudio[size_t(w)].store(.5f*(side.getSample(0,j)+side.getSample(1,j)),std::memory_order_relaxed);w=(w+1)%fftN;}
            sideHead.store(w);
        }
        sideActive=fed;
        float* ch[2]{b.getWritePointer(0),nullptr};
        if(out<2||total<2){monoRight.setSize(1,n,false,false,true);ch[1]=monoRight.getWritePointer(0);
            if(in==2&&total>1)monoRight.copyFrom(0,0,b,1,0,n);}
        else ch[1]=b.getWritePointer(1);
        if(in==1||total<2)FloatVectorOperations::copy(ch[1],ch[0],n);
        for(int c=std::max(1,out);c<total;c++)b.clear(c,0,n);
        if(id==5)for(int bus=1,c=out;bus<=5;bus++){
            const int width=getChannelCountOfBus(false,bus);
            if(width==2&&c+1<total){eng->auxOut[size_t(2*bus-2)]=b.getWritePointer(c);eng->auxOut[size_t(2*bus-1)]=b.getWritePointer(c+1);}
            c+=width;
        }
        return Buffer(ch,2,n);
    }
    // Bypass as measured on the references (Carve EQ, Disperser, Faturator, Multipass,
    // Shaper Table, Slice EQ, Snap Heap):
    // - On above 0.5; exactly 0.5 is off.
    // - Switching on: the first of the block's ceil(n/64) segments is still processed, then
    //   the output is the input at the reported latency. There is no crossfade, and the
    //   delay starts empty, so `latency` samples of silence come first.
    // - Switching off: processed from the first sample, by an engine that starts from reset.
    bool bypassed=false,firstBlock=true;
    int maxBlock=1,delayRoom=1;
    MidiBuffer headMidi;
    void dry(Buffer b){
        const int size=bypassDelay.getNumSamples();
        if(size<=1)return;   // no latency: the input already is the dry signal
        for(int i=0;i<b.getNumSamples();i++){
            const int next=(bypassPos+1)%size;
            for(int c=0;c<2;c++){
                bypassDelay.setSample(c,bypassPos,b.getSample(c,i));
                b.setSample(c,i,bypassDelay.getSample(c,next));
            }
            bypassPos=next;
        }
    }
    void render(Buffer& b,MidiBuffer& midi,double bpm,bool bypass){
        const int n=b.getNumSamples();
        if(firstBlock)bypassed=bypass;
        firstBlock=false;
        if(!bypass){
            if(bypassed&&!eng->reset())eng->prepare(rate.load(),maxBlock);
            bypassed=false;eng->process(b,midi,bpm);return;
        }
        int head=0;
        if(!bypassed){
            head=n/((n+63)/64);
            headMidi.clear();headMidi.addEvents(midi,0,head,0);
            Buffer part(b.getArrayOfWritePointers(),2,head);
            eng->hostBlock=n;
            eng->process(part,headMidi,bpm);
            eng->hostBlock=0;
            bypassDelay.clear();bypassPos=0;bypassed=true;
        }else eng->bypassedBlock();
        if(head<n&&id!=6)dry(Buffer(b.getArrayOfWritePointers(),2,head,n-head)); // Orbit: already silent
    }
    // JUCE calls processBlockBypassed only for plugins without their own bypass parameter.
    void processBlockBypassed(Buffer& whole,MidiBuffer& midi)override{run(whole,midi,true);}
    void processBlock(Buffer& whole,MidiBuffer& midi)override{run(whole,midi,bypassParam->getValue()>.5f);}
    // Main buses: mono or stereo, aux buses: mono, stereo or not connected.
    bool isBusesLayoutSupported(const BusesLayout& b)const override{
        auto ok=[](const AudioChannelSet& c){return c==AudioChannelSet::mono()||c==AudioChannelSet::stereo();};
        if(!ok(b.getMainOutputChannelSet())||(id!=6&&!ok(b.getMainInputChannelSet())))return false;
        for(auto* list:{&b.inputBuses,&b.outputBuses})for(int i=1;i<list->size();i++)if(!list->getReference(i).isDisabled()&&!ok(list->getReference(i)))return false;
        return true;
    }
    void releaseResources()override{}
    void run(Buffer& whole,MidiBuffer& midi,bool bypass){
        eng->offline=isNonRealtime();
        ScopedNoDenormals guard;
        controllers(midi);
        int n=whole.getNumSamples();
        if(!n||!whole.getNumChannels()){whole.clear();return;}
        auto b=mainBus(whole);
        double bpm=120;
        if(auto* ph=getPlayHead())if(auto pos=ph->getPosition())if(auto tempo=pos->getBpm())bpm=std::clamp(*tempo,10.,999.);
        if(id==6){b.clear();keys.processNextMidiBuffer(midi,0,n,true);}
        auto peak=[&](int slot,float v){
            meter[slot].store(std::max(v,float(meter[slot].load()*exp(-n*4./rate.load()))));
        };
        for(int c=0;c<2;c++)peak(c,b.getMagnitude(c,0,n));
        // Vertex's Oversample and Prism's Phase change the latency while running, as on the
        // references. Tell the host, and restart the Bypass delay at the new length.
        if(const int now=eng->latency();now!=getLatencySamples()&&now<delayRoom){
            bypassDelay.setSize(2,now+1,false,false,true);bypassDelay.clear();bypassPos=0;setLatencySamples(now);
        }
        render(b,midi,bpm,bypass);
        midi.clear();
        for(int c=0;c<2;c++){
            auto* samples=b.getWritePointer(c);
            for(int i=0;i<n;i++)if(!std::isfinite(samples[i]))samples[i]=0;
            peak(2+c,b.getMagnitude(c,0,n));
        }
        for(auto* aux:eng->auxOut)if(aux)for(int i=0;i<n;i++)if(!std::isfinite(aux[i]))aux[i]=0;
        int w=head.load();
        for(int j=0;j<n;j++){
            audio[w].store(.5f*(b.getSample(0,j)+b.getSample(1,j)),std::memory_order_relaxed);
            w=(w+1)%fftN;
        }
        head.store(w);
    }
    bool hasEditor()const override{return true;}
    AudioProcessorEditor* createEditor()override;
    ValueTree snapshot(){
        auto v=state.copyState();
        v.setProperty("sourceWav",fileName(),nullptr);
        if(id==0)v.setProperty("bandRange",eng->controls[size_t(Equalizer::cell(0,0))].hi,nullptr);
        if(!hidden.empty()){
            ValueTree h("HIDDEN");int k=0;
            for(auto& c:eng->controls){
                if(c.hidden)h.appendChild(ValueTree("PARAM",{{"id",paramID(c,k)},{"value",c.parameter->getValue()}}),nullptr);
                ++k;
            }
            v.appendChild(h,nullptr);
        }
        ValueTree maps("MAPPINGS");
        for(int k=0;k<int(eng->controls.size());k++){
            const int slot=automationSlot(k),cc=midiCC(k);
            if(!slot&&cc<0)continue;
            ValueTree m("MAP",{{"id",paramID(eng->controls[size_t(k)],k)}});
            if(slot)m.setProperty("slot",slot,nullptr);
            if(cc>=0)m.setProperty("cc",cc,nullptr);
            maps.appendChild(m,nullptr);
        }
        if(maps.getNumChildren())v.appendChild(maps,nullptr);
        ValueTree titles("MACROS");
        for(int k=0;k<int(eng->controls.size());k++)if(auto* m=macro(k))if(auto t=m->custom();t.isNotEmpty())
            titles.appendChild(ValueTree("MACRO",{{"id",paramID(eng->controls[size_t(k)],k)},{"name",t}}),nullptr);
        if(titles.getNumChildren())v.appendChild(titles,nullptr);
        if(auto extra=eng->extraState();extra.hasType("EXTRA"))v.appendChild(extra,nullptr);
        return v;
    }
    // Preset files only, not host sessions or undo steps: Orbit handles Bend Range itself when a
    // preset is read (loading) or written. Every other plugin gets its tree back untouched.
    ValueTree presetTree(ValueTree v,[[maybe_unused]] bool loading)const{
#if defined(PW_ORBIT_DSP1)
        if(id==6&&v.hasType(state.state.getType()))static_cast<const Orbit&>(*eng).patchBend(v,loading);
#endif
        return v;
    }
    bool apply(ValueTree v){
        if(!v.isValid()||!v.hasType(state.state.getType()))return false;
        auto copy=v.createCopy();
        auto h=copy.getChildWithName("HIDDEN");
        if(h.isValid())copy.removeChild(h,nullptr);
        auto maps=copy.getChildWithName("MAPPINGS");
        if(maps.isValid())copy.removeChild(maps,nullptr);
        auto titles=copy.getChildWithName("MACROS");
        if(titles.isValid())copy.removeChild(titles,nullptr);
        auto extra=copy.getChildWithName("EXTRA");
        if(extra.isValid())copy.removeChild(extra,nullptr);
        // Patches from before the "MIDI" stand-in parameter was removed still list it.
        auto old=copy.getChildWithProperty("id","midi");
        if(old.isValid())copy.removeChild(old,nullptr);
        // Match saved parameters by ID, not position: the state tree may list them in
        // any order. Reject a state with a duplicate, missing, unknown or non-finite entry.
        StringArray hostIDs;int k=0;
        for(auto* param:getParameters())if(auto* w=dynamic_cast<AudioProcessorParameterWithID*>(param))hostIDs.add(w->paramID);
        if(copy.getNumChildren()!=hostIDs.size())return false;
        StringArray seen;
        for(int i=0;i<copy.getNumChildren();i++){
            auto a=copy.getChild(i);
            auto pid=a["id"].toString();
            if(!a.hasProperty("value")||!std::isfinite(float(a["value"]))||!hostIDs.contains(pid)||seen.contains(pid))return false;
            seen.add(pid);
        }
#if defined(PW_ORBIT_DSP1)
        // Older Orbit states: move hidden values to the new control ranges. h is our own copy.
        if(id==6&&h.isValid())static_cast<const Orbit&>(*eng).upgradeHidden(h);
#endif
        learning=-1;
        for(auto& t:slotTarget)t=-1;
        for(auto& c:ccOf)c=-1;
        eng->stateLoading();   // nothing below returns before stateLoaded()
        state.replaceState(copy);
        k=0;
        // Contour's band gains are saved as 0..1 over +/-bandRange dB. Patches without that
        // property are from when the range was +/-30 dB: keep their gains in dB.
        const float oldRange=float(v.getProperty("bandRange",30.f));
        for(auto& c:eng->controls){
            if(c.hidden){
                auto saved=h.getChildWithProperty("id",paramID(c,k));
                float norm=saved.isValid()?float(saved["value"]):c.parameter->getDefaultValue();
                if(id==0&&k>=Equalizer::cell(0,0)&&k<=Equalizer::cell(1,30))norm=.5f+(norm-.5f)*(oldRange/c.hi);
                c.parameter->setValueNotifyingHost(std::isfinite(norm)?jlimit(0.f,1.f,norm):c.parameter->getDefaultValue());
            }
            ++k;
        }
        for(auto m:maps)for(int j=0;j<int(eng->controls.size());j++)if(m["id"].toString()==paramID(eng->controls[size_t(j)],j)){
            if(int slot=int(m.getProperty("slot",0));slot>0)setAutomationSlot(j,slot);
            if(int cc=int(m.getProperty("cc",-1));cc>=0&&cc<=127)ccOf[size_t(j)]=cc;
            break;
        }
        bool renamed=false;
        for(int j=0;j<int(eng->controls.size());j++)if(auto* m=macro(j)){
            auto t=cleanName(titles.getChildWithProperty("id",paramID(eng->controls[size_t(j)],j))["name"].toString());
            if(t!=m->custom()){m->rename(t);renamed=true;}
        }
        if(renamed)updateHostDisplay(ChangeDetails().withParameterInfoChanged(true));
        setFile(v["sourceWav"].toString());
        eng->loadExtraState(extra);
        eng->stateLoaded();
        return true;
    }
    void getStateInformation(MemoryBlock& m)override{
        auto v=snapshot();v.setProperty("uiScale",uiScale.load(),nullptr);
        MemoryOutputStream os(m,false);v.writeToStream(os);
    }
    void setStateInformation(const void* d,int n)override{
        if(n<=0)return;
        auto v=ValueTree::readFromData(d,size_t(n));
        if(apply(v)){float k=float(v.getProperty("uiScale",1.f));if(std::isfinite(k))uiScale=jlimit(.6f,2.5f,k);}
    }
};
// Test hook: "" = the user's default preset, "-" = none, or the path of another file.
S pwDefaultPreset;
// Test hook: folder of the user reference profiles (Contour, Vertex); "" = the user's own.
S pwProfileFolder;
#define PW_MAPPING_API 1
// Test hook (work/visrender): when set, editor menus return this item id at once.
std::function<int(const PopupMenu&)> pwMenuHook;
#include "Editor.h"
}
juce::AudioProcessor* buildDevice(int i){return new pw::Processor(i);}
// Test hooks for offline tools (work/visrender). Not used by the plugins.
const char* pwDeviceName(int i){return i>=0&&i<10?pw::names[i]:nullptr;}
void pwSetPage(juce::AudioProcessor* p,int page){if(auto* d=dynamic_cast<pw::Processor*>(p))d->page=page;}
void pwSetMenuHook(std::function<int(const juce::PopupMenu&)> hook){pw::pwMenuHook=std::move(hook);}
void pwSetFile(juce::AudioProcessor* p,const juce::String& path){if(auto* d=dynamic_cast<pw::Processor*>(p))d->setFile(path);}
void pwSetDefaultPreset(const juce::String& path){pw::pwDefaultPreset=path;}
void pwSetProfileFolder(const juce::String& path){pw::pwProfileFolder=path;}
// Orbit: frames of the loaded sample or wavetable, 0 = none.
int pwOrbitFrames(juce::AudioProcessor* p){
    auto* d=dynamic_cast<pw::Processor*>(p);auto* o=d?dynamic_cast<const Orbit*>(d->eng.get()):nullptr;
    auto v=o?o->sampleOverview():nullptr;return v?v->frames:0;
}
// op: "slot" reads, "assign" sets (value = slot), "cc" reads, "learn" arms, "find" gives
// the index of the first control that is (value 1) or isn't (value 0) hidden.
int pwMapping(juce::AudioProcessor* p,const juce::String& op,int k,int value){
    auto* d=dynamic_cast<pw::Processor*>(p);if(!d)return -2;
    if(op=="slot")return d->automationSlot(k);
    if(op=="assign")return d->setAutomationSlot(k,value)?1:0;
    if(op=="cc")return d->midiCC(k);
    if(op=="learn"){d->learnMidi(k);return d->learningControl();}
    if(op=="find")for(int i=k;i<int(d->eng->controls.size());i++)if(d->eng->controls[size_t(i)].hidden==(value!=0))return i;
    return -1;
}
float pwControl(juce::AudioProcessor* p,int k,float set){
    auto* d=dynamic_cast<pw::Processor*>(p);if(!d)return -1;
    auto* q=d->eng->controls[size_t(k)].parameter;
    if(set>=0)q->setValueNotifyingHost(set);
    return q->getValue();
}
// Any control, hidden ones included: "group/label", its ID in saved states, and its plain value.
juce::String pwControlName(juce::AudioProcessor* p,int k){
    auto* d=dynamic_cast<pw::Processor*>(p);if(!d||!juce::isPositiveAndBelow(k,int(d->eng->controls.size())))return {};
    auto& c=d->eng->controls[size_t(k)];return c.group+"/"+c.label;
}
juce::String pwControlID(juce::AudioProcessor* p,int k){
    auto* d=dynamic_cast<pw::Processor*>(p);if(!d||!juce::isPositiveAndBelow(k,int(d->eng->controls.size())))return {};
    return pw::paramID(d->eng->controls[size_t(k)],k);
}
// Divide and Relay: adds two slots to the first lane and groups them when `name` is given.
// Returns the name of that lane's first group, "-" when there is none.
juce::String pwRackGroup(juce::AudioProcessor* p,const juce::String& name){
    auto* d=dynamic_cast<pw::Processor*>(p);auto* r=d?dynamic_cast<Rack*>(d->eng.get()):nullptr;if(!r)return "-";
    if(name.isNotEmpty()){r->insertSlot(0,0,1);r->insertSlot(0,1,1);r->makeGroup(0,0,2,name);}
    const auto g=r->groups(0);return g.empty()?juce::String("-"):g[0].name;
}
float pwControlPlain(juce::AudioProcessor* p,int k){
    auto* d=dynamic_cast<pw::Processor*>(p);return d&&juce::isPositiveAndBelow(k,int(d->eng->controls.size()))?d->eng->p(k):-1.f;
}
void pwRenameMacro(juce::AudioProcessor* p,int k,const juce::String& name){if(auto* d=dynamic_cast<pw::Processor*>(p))d->renameMacro(k,name);}
