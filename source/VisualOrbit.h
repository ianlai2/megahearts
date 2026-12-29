#pragma once

namespace pwvis
{
// Orbit (id 6). Paint reads only parameter atomics (Engine::p), the control
// metadata, atomic view rate and play head, and the immutable wave overview.
// Editor pages are the control groups in order of first appearance (as in
// Editor.h). Map the page's group name to this visual's layout, so a change in
// control order cannot show the wrong panel.
inline int orbitLayout(const Engine& e, int page)
{
    static const juce::StringArray layouts { "Generator 1","Generator 2","Generator 3","Cross mod","Envelopes","Voice",
        "Sample","Lane 1","Lane 2","Lane 3","LFOs","Macros","Matrix 1","Matrix 2","Matrix 3","Mixer",
        "Automation 1","Automation 2","Automation 3","Automation 4","Automation 5","Automation 6","Automation 7","Automation 8" };
    int seen=0;
    for (size_t k=0;k<e.controls.size();++k) {
        const auto& group=e.controls[k].group;
        bool first=true;
        for (size_t j=0;j<k && first;++j) first=e.controls[j].group!=group;
        if (!first) continue;
        if(seen++==page){
            if(group=="MIDI CC")return 24;
            if(group=="Env curves")return 25;
            if(group.startsWith("Generator ")){
                const int i=group.getTrailingIntValue()-1;
                if(i>=3&&i<Orbit::generators)return 30+i;
            }
            return layouts.indexOf(group);
        }
    }
    return -1;
}
inline int orbitGenerator(int page){
    if(page>=0&&page<=2)return page;
    return page>=33&&page<30+Orbit::generators?page-30:-1;
}
inline int orbitTop(const Orbit::Order& list,int selected){
    return juce::jlimit(0,std::max(0,list.count-4),list.index(selected)-1);
}
inline int orbitFrom(const Orbit& o,int i){
    int source=juce::roundToInt(o.p(o.xmod+4*i));
    if(source==0&&i<3)source=juce::roundToInt(o.p(o.extraSource[i]));
    return source-1;
}
// Time coordinates in milliseconds shared by the plot and its mouse handles.
// A positive falloff follows x' = -(3 k x + 1 - k) over the nominal time.
// Use the discrete recurrence from Envelope::tick for that case.
struct OrbitEnvelopeView {
    orbitdsp::Envelope::Settings s;
    float rate, start, peak, held, sustain, off, end, scale;
    static float duration(float ms,float curve,float sr) {
        if(curve<=0)return ms;
        const double k=.99*curve, n=ms*sr*.001;
        if(n<=3*k)return 1000.f/sr;
        return float(1000./sr*std::log((1-k)/(1+2*k))/std::log1p(-3*k/n));
    }
    static float fall(float ms,float curve,float sr,float time){
        if(curve==0)return Orbit::clip(1-time/ms);
        if(curve<0)return std::pow(Orbit::clip(1-time/ms),std::exp(curve));
        const double k=.99*curve, q=(1-k)/(3*k);
        const double factor=std::max(0.,1-3*k/(ms*sr*.001));
        return Orbit::clip(float((1+q)*std::pow(factor,double(time)*sr*.001)-q));
    }
    OrbitEnvelopeView(const Orbit& o,int i,float sr):s(o.envSettings(i,[&](int k){return o.p(k);})),rate(sr){
        start=s.delay*1000;peak=start+s.attack*1000;held=peak+s.hold*1000;
        sustain=held+(s.sustain>=1?0:duration(s.decay*1000,.99f*s.decayFalloff,sr));
        off=sustain+250;end=off+duration(s.release*1000,s.releaseFalloff,sr);
        scale=338/end;
    }
    float value(float t)const{
        if(t<start)return 0;
        if(t<peak)return std::pow((t-start)/(peak-start),std::exp(-s.attackCurve));
        if(t<held)return 1;
        if(t<sustain)return s.sustain+(1-s.sustain)*fall(1000*s.decay,.99f*s.decayFalloff,rate,t-held);
        if(t<off)return s.sustain;
        return s.sustain*fall(1000*s.release,s.releaseFalloff,rate,t-off);
    }
    juce::Point<float> curve(int x,int i)const{
        const float t=.5f*(i==0?start+peak:i==1?held+sustain:off+end);
        return {x+scale*t,161-120*value(t)};
    }
    bool visibleCurve(int x,int i)const{
        const auto mid=curve(x,i);
        for(int k=0;k<3;++k)
            if(mid.getDistanceFrom(point(x,k))<10 || (k<i&&mid.getDistanceFrom(curve(x,k))<10))return false;
        return true;
    }
    juce::Point<float> point(int x,int i)const{
        return {x+scale*(i==0?peak:i==1?sustain:off),i==0?41.f:161-120*s.sustain};
    }
};
// Magnitude of the same pre-warped Butterworth sections used by OrbitDsp.h.
// The peak and notch designs transform a low-pass prototype into a band.
inline double orbitMagnitude(int type,int n,double q,double gain,double r){
    using F=orbitdsp::Filter;
    const auto mode=Orbit::filterType(type);
    const double r2=r*r;
    if(mode==F::notch||mode==F::peak){
        const double width=n==1?1/q:2/std::log(2.)*std::asinh(1/(2*orbitdsp::root2*q));
        const double x=std::pow(std::abs(1-r2)/(width*r),2*n);
        return mode==F::notch?std::sqrt(x/(x+1)):std::sqrt((x+gain)/(x+1/gain));
    }
    const double a=std::pow(gain,.25/n),aa=a*a;
    double power=1;
    for(int j=0;j<n;++j){
        double damp=2*std::sin(orbitdsp::pi*(2*j+1)/(4*n));
        if(!j)damp/=orbitdsp::root2*q;
        const double b=r2*damp*damp,den=(1-r2)*(1-r2)+b;
        if(mode==F::lowShelf)power*=((aa-r2)*(aa-r2)+b*aa)/((1/aa-r2)*(1/aa-r2)+b/aa);
        else if(mode==F::highShelf)power*=((aa-aa*aa*r2)*(aa-aa*aa*r2)+b*aa*aa*aa)/((aa-r2)*(aa-r2)+b*aa);
        else power*=(mode==F::highPass?r2*r2:mode==F::bandPass?r2:1)/den;
    }
    return std::sqrt(power);
}
inline void orbit(juce::Graphics& g, int, const Engine& e, juce::Colour accent, int editorPage)
{
    const int page=orbitLayout(e,editorPage);
    using S = juce::String;
    constexpr int right = juce::Justification::centredRight;
    constexpr int centre = juce::Justification::centred;
    // Only constructor-assigned control indices are read from the instrument.
    const auto& o = static_cast<const Orbit&>(e);
    auto p = [&](int index) { return e.p(index); };
    // The DSP rounds stepped and choice controls; do the same here.
    auto ip = [&](int index) { return int(std::lround(p(index))); };
    // Readouts use the knob's own display text so the two never disagree.
    auto txt = [&](int index) { return controlText(e, index); };
    auto opt = [&](int index) {
        const auto& c = e.controls[size_t(index)];
        return c.options[juce::jlimit(0, c.options.size() - 1, ip(index))];
    };
    auto pct = [](float f) { return S(100.f*f, 1) + "%"; };
    auto timeText = [](float ms) { return ms < 1000 ? S(ms,ms < 10 ? 1 : 0)+" ms" : S(ms*.001f,2)+" s"; };
    auto hzText = [](float f) { return std::abs(f) < 1000 ? S(f,2)+" Hz" : S(f*.001f,2)+" kHz"; };
    double rate = e.viewRate.load(std::memory_order_relaxed);
    if (!(rate >= 8000 && rate <= 768000)) rate = 48000;
    const float sr = float(rate);

    auto title = [&](int x,int w,S name,S detail) {
        label(g,name,x,9,w*3/5,18,white,13.f,juce::Justification::centredLeft,true);
        label(g,detail,x+w*3/5,9,w-w*3/5,18,accent,13.f,right);
    };
    auto foot = [&](int x,int w,S l,S r) {
        label(g,l,x,172,w/2,20,muted,12.f);
        label(g,r,x+w/2,172,w-w/2,20,muted,12.f,right);
    };
    auto graph = [&](int x,int w) {
        for(int k=0;k<=8;++k) {
            float a=x+w*k/8.f;
            line(g,a,39,a,163,grid);
        }
        for(int k=0;k<=4;++k) line(g,float(x),39.f+31*k,float(x+w),39.f+31*k,k==2?muted.withAlpha(.32f):grid);
    };
    // y = 101 - 60 * value. Values are clamped to `limit`; pass a limit above 1
    // together with a clip region to let a curve leave the frame instead of
    // running flat along its edge.
    auto trace = [&](int x,int w,auto value,juce::Colour ink,float stroke=1.8f,float limit=1.f) {
        juce::Path path;
        path.preallocateSpace(3*(2*w+2));
        for(int k=0;k<=2*w;++k) {
            float v=value(float(k)/(2*w));
            if(!std::isfinite(v)) v=0;
            float y=101-60*Orbit::clip(v,-limit,limit);
            if(!k) path.startNewSubPath(float(x),y);
            else path.lineTo(x+k*.5f,y);
        }
        g.setColour(ink.withMultipliedAlpha(.11f));
        g.strokePath(path,juce::PathStrokeType(stroke+4,juce::PathStrokeType::beveled));
        g.setColour(ink);
        g.strokePath(path,juce::PathStrokeType(stroke,juce::PathStrokeType::beveled));
    };
    auto envelope = [&](int x,int idx,S name) {
        const OrbitEnvelopeView view(o,idx==o.env?0:1,sr);
        title(x,338,name,"Sustain  "+txt(idx+2));
        graph(x,338);
        juce::Path path;
        path.startNewSubPath(float(x),161.f);
        auto point=[&](float ms){path.lineTo(x+ms*view.scale,161-120*view.value(ms));};
        // Trace each stage separately so a short attack still reaches its peak.
        float from=0;
        for(float to:{view.start,view.peak,view.held,view.sustain,view.off,view.end}){
            const int count=1+int((to-from)*view.scale*2);
            for(int j=1;j<=count;++j)point(j==count?to:from+(to-from)*j/count);
            from=to;
        }
        g.setColour(accent);
        g.strokePath(path,juce::PathStrokeType(1.9f,juce::PathStrokeType::curved));
        path.closeSubPath();
        g.setGradientFill(juce::ColourGradient(accent.withAlpha(.32f),0,41,accent.withAlpha(.025f),0,161,false));
        g.fillPath(path);
        for(int j=0;j<3;++j){
            const auto pos=view.point(x,j);
            line(g,pos.x,pos.y,pos.x,162,accent.withAlpha(.35f));
            dot(g,pos.x,pos.y,3,white);
        }
        // Keep a second target in the footer when stages flatten or coincide.
        for(int j=0;j<3;++j){
            auto mark=[&](juce::Point<float> c){
                dot(g,c.x,c.y,4.5f,accent);
                dot(g,c.x,c.y,2.7f,bg);
            };
            const auto mid=view.curve(x,j);
            if(view.visibleCurve(x,j))mark(mid);
            const int left=x+114*j;
            mark({float(left+5),182.f});
            label(g,S(j==0?"A   ":j==1?"D   ":"R   ")+txt(idx+(j==2?3:j)),left+16,172,94,20,muted,12.f);
        }
    };
    auto region = [&](int x,int w,int k,S name) {
        const int b=o.sample;
        float start=p(b+1), stop=std::min(1.f,start+p(b+2));
        const bool table=k>=0 && ip(k)==6;
        const bool grains=k>=0 && ip(k)==10;
        if(table){
            const auto view=o.sampleOverview();
            const int width=256<<ip(b+10);
            title(x,w,name,opt(b+10)+" samples / frame");
            graph(x,w);
            if(!view||view->tablePoints.empty()){
                label(g,"Open a wavetable to preview frames",x,87,w,25,muted,14,centre);
                foot(x,w,"Drag to select a frame","No file");
                return;
            }
            const int span=std::min(view->frames,width);
            const int count=view->frames/span;
            const float position=Orbit::clip(p(k+2));
            const int row=juce::roundToInt(position*(count-1));
            auto drawFrame=[&](int index,juce::Colour ink,float weight){
                if(index<0||index>=count)return;
                const int first=index*span/4,num=std::max(1,span/4);
                trace(x,w,[&](float t){
                    const float coord=t*num;
                    const int n=int(coord),a=n%num;
                    const float v=view->tablePoints[size_t(first+a)];
                    const float u=view->tablePoints[size_t(first+(a+1)%num)];
                    return .89f*(v+(u-v)*(coord-n));
                },ink,weight);
            };
            const int stride=std::max(1,count/16);
            drawFrame(row-stride,white.withAlpha(.19f),1.f);
            drawFrame(row+stride,white.withAlpha(.19f),1.f);
            drawFrame(row,accent,1.9f);
            line(g,float(x),161.f,float(x+w),161.f,grid,3.f);
            line(g,float(x),161.f,x+w*position,161.f,accent,2.f);
            dot(g,x+w*position,161,4,white);
            foot(x,w,"Frame  "+S(row+1)+" / "+S(count),"Drag to scan");
            return;
        }
        title(x,w,name,grains?"Grain  "+txt(b+4):opt(b+3));
        graph(x,w);
        if(!grains){
            const auto view=o.sampleOverview();
            const float loop=Orbit::clip(p(o.loopStart));
            const float cycle=view?float(view->rate/(view->frames*double(orbitgen::noteHz(p(b))))):0.f;
            const float end=std::min(1.f,loop+std::max(cycle,p(o.loopStart+1)));
            const float left=x+w*loop,rightEdge=x+w*end,cursor=x+w*start;
            const bool enabled=ip(b+3)!=0;
            if(enabled){
                g.setColour(accent.withAlpha(.13f));g.fillRect(left,39.f,std::max(1.f,rightEdge-left),124.f);
                const float fade=(rightEdge-left)*p(o.loopStart+2);
                if(fade>0){
                    g.setColour(accent.withAlpha(.13f));g.fillRect(rightEdge-fade,39.f,fade,124.f);
                    line(g,rightEdge-fade,161,rightEdge,40,accent.withAlpha(.65f));
                }
            }
            if(view){
                g.setColour(white.withAlpha(.75f));
                for(int j=0;j<w;++j){
                    float lo=0,hi=0;
                    const int first=j*Orbit::Overview::bins/w,last=(j+1)*Orbit::Overview::bins/w;
                    for(int n=first;n<last;++n){lo=std::min(lo,view->low[n]);hi=std::max(hi,view->high[n]);}
                    g.drawVerticalLine(x+j,101-48*std::min(1.f,hi),102-48*std::max(-1.f,lo));
                }
            }else label(g,"Open a WAV or FLAC to see the sample",x,88,w,24,muted,14,centre);
            if(enabled){
                for(float edge:{left,rightEdge}){
                    line(g,edge,40,edge,159,accent,1.5f);
                    dot(g,edge,157,4,accent);
                }
            }
            line(g,cursor,40,cursor,162,white,1.5f);
            dot(g,cursor,44,4,white);
            const float head=o.playCursor.load(std::memory_order_relaxed);
            if(view&&head>=0){
                const float at=x+w*head;
                line(g,at,56,at,144,bg,4);
                line(g,at,56,at,144,accent,2);
                dot(g,at,101,6,bg);dot(g,at,101,4,accent);
            }
            const S info=view?(view->truncated?"First 3M frames":S(view->frames/view->rate,2)+" s"):"No file";
            foot(x,w,"Start   "+S(100*start,1)+"%",info);
            if(enabled)label(g,"Loop  "+S(100*loop,1)+" - "+S(100*end,1)+"%",x+94,172,w-193,20,accent,12,centre);
            return;
        }
        float lo=x+w*start,hi=x+w*stop;
        g.setColour(accent.withAlpha(.16f));
        g.fillRect(lo,39.f,std::max(1.f,hi-lo),124.f);
        line(g,lo,39,lo,163,accent,2);
        line(g,hi,39,hi,163,accent,2);
        const float mid=x+w*Orbit::clip(start+p(b+2)*p(k+2));
        const float reach=w*p(b+6);
        line(g,std::max(float(x),mid-reach),101,std::min(float(x+w),mid+reach),101,accent,5);
        line(g,mid,39,mid,163,white,2);
        dot(g,mid,101,4,white);
        g.setColour(bg.withAlpha(.88f));
        g.fillRoundedRectangle(x+w*.5f-66,45.f,132.f,20.f,4.f);
        label(g,"Spray   "+txt(b+6),x,45,w,20,white,13,centre);
        foot(x,w,"Start   "+txt(b+1),"Grain span   "+txt(b+2));
    };
    const int selected=orbitGenerator(page);
    if(selected>=0){
        const int b=o.osc[selected], type=ip(b);
        const float shape=p(b+2);
        const S head="GEN "+S(selected+1)+"   /   "+opt(b).toUpperCase();
        // Generator frequency for a held MIDI 60, before modulation; the DSP
        // limits it to +/-0.48 of the sample rate.
        const float f=Orbit::clip(Orbit::hz(60+120*(p(o.masterPitch)-.5f)+Orbit::clip(2*(p(o.pitchWheel)-.5f),-1,1)*p(o.bendRange)
                                            +p(b+4)+p(b+5)*.01f)*p(b+6)+p(b+7),-.48f*sr,.48f*sr);
        if(type==6 || type>=9) region(18,442,b,head);
        else {
            title(18,442,head,type?"Shape   "+txt(b+2):S());
            graph(18,442);
            if(type>=1 && type<=5) {
                const auto spec=o.stackSpec(selected,p);
                const int n=spec.count;
                Orbit::Layout layout{};
                spec.calculate(layout);
                for(int j=n-1;j>=0;--j){
                    const auto& layer=layout[size_t(j)];
                    const float level=std::max(layer.left,layer.right);
                    if(level<=0)continue;
                    trace(18,442,[&](float t) {
                        const float u=float(2*t*layer.ratio+layer.phase);
                        return .94f*Orbit::shapeWave(type,Orbit::frac(u+(type==3?.5f:type==2?.25f:0.f)),.002f,shape);
                    },j==0?accent:accent.withAlpha(.25f+.4f*level),j==0?2.f:1.f);
                }
                foot(18,442,"MIDI 60   "+hzText(f),S(n)+"x unison   /   "+txt(b+9));
            } else if(type==7 || type==8) {
                // Fixed example noise, independent of the instrument's random generator.
                uint32_t seed=27;
                auto rnd=[&] { seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; return float(seed>>8)/8388608.f-1; };
                float v=0,prev=0,target=0;
                int step=-1;
                const float c=std::exp2(-shape*8);
                // Settle the one-pole so the preview starts at its running level.
                if(type==7) for(int j=0;j<1024;++j) v+=c*(rnd()-v);
                trace(18,442,[&](float t) {
                    if(type==7) {v+=c*(rnd()-v);return .65f*v*std::sqrt((2-c)/c);}
                    // Thirteen cycles, a new random target at each cycle start.
                    const float cycles=t*13;
                    const int now=std::min(12,int(cycles));
                    if(now!=step) {step=now;prev=target;target=rnd();}
                    const float phase=cycles-now;
                    float u=shape>0?Orbit::clip(phase/shape):1;
                    return .94f*(prev+(target-prev)*u*u*(3-2*u));
                },accent,1.35f);
                foot(18,442,"Example sequence",type==7?(shape<.01f?"White":"Low-passed noise"):"Step smoothing");
            } else label(g,"Select a source to enable this generator",18,65,442,24,muted,14,centre);
        }
        line(g,479,15,479,187,grid);
        auto order=o.displayOrder();
        const int top=orbitTop(order,selected);
        label(g,"GENERATORS   "+S(order.count)+" / 32",495,7,144,23,white,13,juce::Justification::centredLeft,true);
        g.setColour(accent.withAlpha(.14f));g.fillRoundedRectangle(650,7,72,23,4);
        label(g,"+ ADD",650,7,72,23,order.count<32?accent:muted,13,centre,true);
        const bool noFile=!o.sampleOverview();
        if(!order.count)label(g,"Add a generator to begin",492,56,230,25,muted,14,centre);
        for(int j=0;j<4&&top+j<order.count;++j){
            int i=order.ids[top+j],idx=o.osc[i],y=34+25*j;
            auto ink=i==selected?accent:white;
            g.setColour(i==selected?accent.withAlpha(.16f):grid.withAlpha(.55f));
            g.fillRoundedRectangle(494.f,float(y),228,23,3);
            int source=orbitFrom(o,i),kind=ip(idx),group=o.groupOf(i);
            const bool missing=(source>=0&&(source>=Orbit::generators||!ip(o.osc[source])))||
                               (noFile&&(kind==6||kind==9||kind==10));
            if(missing){
                const juce::Colour red(0xffff6266);
                line(g,497,y+11.f,508,y+11.f,red,2);
                line(g,503,y+6.f,508,y+11.f,red,2);
                line(g,503,y+16.f,508,y+11.f,red,2);
            }
            label(g,S(i+1)+"  "+opt(idx),512,y,88,23,ink,13);
            if(group){
                g.setColour(accent.withAlpha(.18f));g.fillRoundedRectangle(601.f,y+3.f,30,17,4);
                label(g,"G"+S(group),601,y,30,23,accent,12,centre,true);
            }
            label(g,opt(idx+3),632,y,60,23,muted,12,right);
            label(g,"x",695,y,26,23,ink,14,centre,true);
        }
        const int m=o.xmod+4*selected,from=orbitFrom(o,selected);
        const bool linked=from>=0&&from<Orbit::generators;
        const bool missing=linked&&!ip(o.osc[from]);
        const S mod=missing?"Missing Gen "+S(from+1):linked?"Gen "+S(from+1)+"  /  "+opt(m+1):S("+ AUDIO MOD");
        label(g,mod,495,137,157,22,missing?juce::Colour(0xffff6266):accent,13,juce::Justification::centredLeft,true);
        label(g,linked?S(p(m+2)*100,1)+"%":S(),650,137,72,22,white,12,right);
        line(g,498,169,718,169,grid,4);line(g,608,163,608,175,muted);
        if(linked){
            float x=608+110*p(m+2);
            line(g,608,169,x,169,accent,3);dot(g,x,169,3,white);
        }
        label(g,"Ctrl-drag copies   /   Right-click groups",493,179,230,18,muted,12,centre);
    } else if(page==24){
        title(18,704,"MIDI CC MODULATORS","Click Learn, then move a controller");
        for(int i=0;i<Orbit::midiRows;++i){
            int k=o.ccBase+3*i, y=53+i*39;
            label(g,S(i+1),18,y-11,26,22,muted);
            g.setColour(accent.withAlpha(.16f));g.fillRoundedRectangle(48,float(y-12),84,24,4);
            label(g,"LEARN",48,y-12,84,24,accent,13,centre,true);
            line(g,150,float(y),270,float(y),grid,4);
            line(g,150,float(y),150+120*p(k),float(y),accent,4);
            label(g,opt(k+1),289,y-11,163,22,white,14);
            line(g,463,float(y),649,float(y),grid,4);
            line(g,556,y-7.f,556,y+7.f,muted);
            line(g,556,float(y),556+93*p(k+2),float(y),accent,4);
            label(g,pct(p(k+2)),654,y-11,68,22,accent,13,right);
        }
    } else if(page==4 || page==25) {
        envelope(18,o.env,"AMPLITUDE");
        envelope(384,o.env+4,"MODULATION");
    } else if(page==5) {
        const int b=o.voice;
        title(18,338,"VOICE LIMIT",txt(b)+" / "+S(Orbit::poly));
        for(int i=0;i<Orbit::poly;++i) {
            g.setColour(i<ip(b)?accent:grid);
            g.fillRoundedRectangle(18.f+21.3f*(i%16),37.f+14*(i/16),18.f,11.f,2.f);
        }
        // Voice gain = 1 - Velocity * (1 - note velocity).
        const float vel=p(o.velocitySens);
        line(g,18,161,356,161,grid);
        line(g,18,105,356,105,grid);
        line(g,18,161-56*(1-vel),356,105,accent,2);
        label(g,"Velocity sensitivity   "+txt(o.velocitySens),18,108,338,18,white,12.f);
        foot(18,338,"Note velocity  0","127");
        envelope(384,o.env,"AMPLITUDE");
    } else if(page==6) {
        region(18,338,-1,"SAMPLE REGION");
        int n=std::max(1,ip(o.sample+5));
        title(384,338,"GRAIN OVERLAP",txt(o.sample+4));
        graph(384,338);
        for(int j=0;j<n;++j)
            trace(384,338,[&](float t) {return -1.f+.96f*(1-std::cos(Orbit::tau*Orbit::clip(t*(2-1.f/n)-float(j)/n)));},
                  j==0?accent:white.withAlpha(.48f),j==0?2.f:1.2f);
        foot(384,338,S(n)+"x density","Interval   "+timeText(p(o.sample+4)/n));
    } else if(page>=7 && page<=9) {
        const int b=o.lane[page-7],filter=ip(b),drive=ip(b+4);
        const float cutoff=p(b+1), q=Orbit::clip(p(b+2),.1f,12), boost=juce::Decibels::decibelsToGain(Orbit::clip(p(b+5),0,48)), bias=p(b+6);
        title(18,338,(ip(b+7)?S("1"):S("2"))+"   /   "+(filter?opt(b).toUpperCase():S("+ FILTER")),filter?txt(b+1):S());
        // Frequency grid: decades, 20 Hz to 20 kHz. Level grid: 0, +/-12, +/-24, +/-36 dB.
        auto fx=[](float hz) { return 18+338*std::log10(hz/20)/3; };
        for(float hz:{20.f,50.f,100.f,200.f,500.f,1000.f,2000.f,5000.f,10000.f,20000.f}) {
            bool decade=hz==100 || hz==1000 || hz==10000;
            line(g,fx(hz),39,fx(hz),163,decade?muted.withAlpha(.32f):grid);
        }
        for(int k=-3;k<=3;++k) line(g,18,101-20.f*k,356,101-20.f*k,k==0?muted.withAlpha(.32f):grid);
        if(filter!=5) {
            label(g,"+24 dB",20,53,50,14,muted.withAlpha(.8f),10.f);
            label(g,"-24 dB",20,133,50,14,muted.withAlpha(.8f),10.f);
        }
        // Small-signal response of the lane SVF at MIDI 60 (no key tracking),
        // at the host sample rate, with the DSP's cutoff and Q limits.
        const int tone=o.tone[page-7], order=Orbit::slopeFor(filter,ip(tone));
        const double gain=juce::Decibels::decibelsToGain(double(p(tone+1)));
        const double fc=std::tan(orbitdsp::pi*std::min(double(cutoff)/sr,filter==5?.46:.499));
        const float k=1/q;
        if(filter==5) {
            // All pass: flat magnitude; show its phase, 0 to -360 degrees.
            trace(18,338,[](float) {return 0.f;},muted,1.2f);
            trace(18,338,[&](float t){
                float hz=20*std::pow(1000.f,t);
                float r=std::tan(Orbit::tau*.5f*Orbit::clip(hz/sr,0.f,.4999f))/fc;
                float phase=-2*std::atan2(k*r,1-r*r);
                return 1+2*phase/Orbit::tau;
            },accent);
            label(g,"Phase   0 to -360 deg",196,42,156,16,accent,11.f,right);
        } else {
            juce::Graphics::ScopedSaveState keep(g);
            g.reduceClipRegion(18,39,339,125);
            trace(18,338,[&](float t){
                if(!filter) return 0.f;
                const double hz=20*std::pow(1000.,t);
                const double r=std::tan(orbitdsp::pi*std::min(hz/sr,.4999))/fc;
                return float(20*std::log10(std::max(1e-6,orbitMagnitude(filter,order,q,gain,r)))/36);
            },filter?accent:muted,1.8f,1.2f);
        }
        if(filter) {
            float x=fx(Orbit::clip(cutoff,20,20000));
            line(g,x,39,x,163,white.withAlpha(.45f));
        }
        label(g,"100",int(fx(100))-20,172,40,20,muted,12.f,centre);
        label(g,"1k",int(fx(1000))-20,172,40,20,muted,12.f,centre);
        label(g,"10k",int(fx(10000))-20,172,40,20,muted,12.f,centre);
        label(g,"Hz",18,172,40,20,muted,12.f);
        label(g,"20k",316,172,40,20,muted,12.f,right);
        title(384,338,(ip(b+7)?S("2"):S("1"))+"   /   "+(drive?opt(b+4).toUpperCase():S("+ DRIVE")),drive?txt(b+5):S());
        graph(384,338);
        line(g,384,131,722,71,muted.withAlpha(.6f));
        trace(384,338,[&](float t){ return .5f*Orbit::drive(2*t-1,drive,boost,bias); },drive?accent:muted);
        foot(384,338,opt(b+7)+"   /   Bias  "+txt(b+6),"Send   "+opt(b+8));
    } else if(page==10) {
        for(int j=0;j<2;++j) {
            int x=18+366*j, b=o.lfo+j*4, wave=ip(b);
            float phase=p(b+3);
            title(x,338,"LFO "+S(j+1)+"   /   "+opt(b).toUpperCase(),ip(b+2)>0?opt(b+2):txt(b+1));
            graph(x,338);
            trace(x,338,[&](float t) {
                float u=Orbit::frac(t*(wave==4?8:2)+phase);
                constexpr float levels[]={.6f,-.3f,.4f,-.9f,.8f,-.55f,.1f,-.21f};
                if(wave==4) return levels[std::min(7,int(t*8))];
                return .94f*Orbit::shapeWave(wave+1,u,0,.5f);
            },j?white:accent);
            foot(x,338,wave==4?"Example sequence":"2 cycles",wave==4?S():"Phase   "+txt(b+3));
        }
    } else if(page==15) {
        const auto route=o.laneRouting(p);
        title(18,704,"LANE MIXER","Gain   /   Send");
        label(g,"Click a mode to set the poly lanes",215,6,310,24,muted,13,centre);
        for(int i=0;i<3;++i) {
            int y=57+49*i, idx=o.lane[i];
            bool solo=p(o.solo[i])>.5f, mute=p(o.mute[i])>.5f || opt(idx+8)=="Mute";
            const bool poly=i<route.perVoice;
            const auto ink=route.run[i]?accent:muted;
            label(g,"LANE "+S(i+1),18,y-10,59,20,white);
            g.setColour(poly?accent.withAlpha(.18f):grid);
            g.fillRoundedRectangle(82.f,float(y-13),84.f,26.f,4.f);
            label(g,poly?"POLY":"SHARED",82,y-12,84,24,poly?accent:white,13,centre);
            label(g,mute?"MUTED":solo?"SOLO":!route.run[i]?"OFF":!route.input[i]?"THRU":"ON",
                  176,y-10,61,20,ink,13,centre);
            const float amp=hosttext::gainAmp(p(o.laneGain[i]));
            float db=amp>0?Orbit::clip(20*std::log10(amp),-96,10):-96.f;
            line(g,248,float(y),531,float(y),grid,6);
            if(db>-96)line(g,248,float(y),248+(db+96)*283/106,float(y),ink,5);
            line(g,504,y-8.f,504,y+8.f,white);
            label(g,txt(o.laneGain[i]),536,y-10,80,20,ink,13,right);
            label(g,opt(idx+8),625,y-10,97,20,white,13,right);
        }
    } else if(page==11 || (page>=16 && page<24)) {
        const bool macros=page==11;
        const int offset=macros?0:8*(page-16);
        int routes[8]={};
        for(int i=0;i<Orbit::routes;++i) {
            if(p(o.matrix+3*i+2)==0) continue;
            int source=ip(o.matrix+3*i)-(macros?10:18+offset);
            if(source>=0 && source<8) ++routes[source];
        }
        title(18,704,macros?"MACROS":"AUTOMATION SLOTS","Routes with nonzero depth");
        for(int i=0;i<8;++i) {
            const int idx=(macros?o.macro:o.automation+offset)+i;
            float f=Orbit::clip(p(idx));
            int x=18+i*89;
            label(g,S(macros?"Macro ":"Slot ")+S(i+1+offset),x,34,81,18,routes[i]?white:muted,13,centre);
            g.setColour(grid);
            g.fillRect(x+21,61,39,77);
            g.setColour(accent.withAlpha(routes[i]?.6f:.3f));
            g.fillRect(x+21.f,138-77*f,39.f,77*f);
            line(g,x+21.f,138-77*f,x+60.f,138-77*f,accent,2);
            label(g,txt(idx),x,144,81,18,accent,13,centre);
            label(g,S(routes[i])+(routes[i]==1?" route":" routes"),x,171,81,18,routes[i]?white:muted,12,centre);
        }
    } else if(page==3 || (page>=12 && page<=14)) {
        bool cross=page==3;
        int first=cross?0:4*(page-12);
        title(18,704,cross?"CROSS MODULATION":"MODULATION MATRIX","Signed depth");
        for(int j=0;j<(cross?3:4);++j) {
            int b=cross?o.xmod+4*j:o.matrix+(first+j)*3;
            int y=cross?61+51*j:55+38*j;
            float depth=Orbit::clip(p(b+2),-1,1);
            auto ink=ip(b)>0?accent:muted;
            label(g,S(first+j+1),18,y-11,30,22,muted);
            const int ext=cross?orbitFrom(o,j):-1;
            label(g,ext>=0?"Gen "+S(ext+1):opt(b),55,y-11,90,22,ext>=0?accent:ink,14);
            line(g,148,float(y),198,float(y),ink);
            line(g,193,y-4.f,198,float(y),ink);
            line(g,193,y+4.f,198,float(y),ink);
            label(g,cross?"Gen "+S(j+1)+"   /   "+opt(b+1):opt(b+1),218,y-11,151,22,white,14);
            line(g,381,float(y),645,float(y),grid,5);
            line(g,513,y-8.f,513,y+8.f,muted);
            line(g,513,float(y),513+132*depth,float(y),ink,4);
            dot(g,513+132*depth,float(y),3,ink);
            label(g,txt(b+2),649,y-11,73,22,ink,13,right);
        }
    }
}

// Panel delegates only plot events. The engine remains independent of the editor.
#define PW_ORBIT_INPUT 1
struct OrbitMouse {
    using S=juce::String;
    int moving=-1, depth=-1, depthStart=0;
    bool copy=false;
    int laneDrag=-1, tableDrag=-1;
    int curveDrag=-1, curveY=0;
    float curveStart=0;
    int sampleDrag=-1, sampleWidth=0;
    float loopEnd=0, loopX=0, loopMinimum=0;
    int sampleX=0;
    bool seeking=false;
    static S group(int i){return "Generator "+S(i+1);}
    template<class P> void filter(P& p){
        const auto& o=static_cast<const Orbit&>(p.e);
        // The sidebar indexes generator IDs. Dragging on the plot changes the
        // signal order without moving the page a user selected in the sidebar.
        auto key=[&](int index){
            const auto& name=p.pages.getReference(index);
            return name.startsWith("Generator ")?name.getTrailingIntValue():Orbit::generators+1;
        };
        std::stable_sort(p.order.begin(),p.order.end(),[&](int a,int b){return key(a)<key(b);});
        p.nav.repaint();
        int i=orbitGenerator(orbitLayout(o,p.dev.page));
        if(i<0){
            if(orbitLayout(o,p.dev.page)==3){
                p.current.clear();
                for(int j=0;j<3;++j)for(int k=0;k<3;++k)p.current.push_back(o.xmod+4*j+k);
            }
            return;
        }
        p.current.clear();
        for(int j=0;j<12;++j)p.current.push_back(o.osc[i]+j);
        for(int j=0;j<3;++j)p.current.push_back(o.unison[i]+j);
    }
    template<class P> static void select(P& p,int i){
        auto n=p.pages.indexOf(group(i));
        if(n>=0)p.choose(n);
    }
    template<class P> static void route(P& p,const Orbit& o,int to,int source){
        if(to<3)p.set(o.extraSource[to],source>=3?float(source+1):0.f);
        p.set(o.xmod+4*to,(to<3&&source>=3)?0.f:float(source+1));
    }
    template<class P> static void rank(P& p,const Orbit& o,const Orbit::Order& list){
        for(int j=0;j<list.count;++j){
            int k=o.rank[list.ids[j]];
            if(o.p(k)!=j+1)p.set(k,float(j+1));
        }
    }
    template<class P> static void remove(P& p,const Orbit& o,int i){
        if(i<0||o.p(o.osc[i])==0)return;
        p.remember();
        auto reset=[&](int k){
            if(p.dev.automationSlot(k))p.dev.setAutomationSlot(k,0);
            if(p.dev.learningControl()==k)p.dev.learnMidi(-1);
            p.dev.clearMidi(k);
            p.set(k,o.controls[size_t(k)].initial);
        };
        for(int j=0;j<12;++j)reset(o.osc[i]+j);
        for(int j=0;j<3;++j)reset(o.unison[i]+j);
        for(int j=0;j<4;++j)reset(o.xmod+i*4+j);
        if(i<3)reset(o.extraSource[i]);
        reset(o.groupId[i]);
        for(int j=0;j<Orbit::generators;++j){
            if(orbitFrom(o,j)==i)route(p,o,j,-1);
            if(j<3&&int(o.p(o.extraSource[j]))==i+1)p.set(o.extraSource[j],0);
        }
        for(int j=0;j<Orbit::midiRows;++j){
            int k=o.ccBase+3*j+1, to=int(o.p(k))-4;
            if(to>=0&&to/5==i)p.set(k,0);
        }
        if(i<3)for(int j=0;j<Orbit::routes;++j){
            int k=o.matrix+3*j,to=int(o.p(k+1))-3;
            if(to>=0&&to/5==i){p.set(k,0);p.set(k+1,0);p.set(k+2,0);}
        }
        auto list=o.displayOrder();rank(p,o,list);
        select(p,list.count?list.ids[0]:0);
        p.hint="Removed generator "+S(i+1);p.repaint();
    }
    template<class P> static void insert(P& p,const Orbit& o,int type,int src,int at,int preferred=-1){
        auto list=o.displayOrder();
        if(list.count>=Orbit::generators){p.hint="All 32 generators are in use";return;}
        int i=preferred>=0&&!o.p(o.osc[preferred])?preferred:0;
        while(i<Orbit::generators&&o.p(o.osc[i])!=0)++i;
        if(i>=Orbit::generators)return;
        p.remember();
        p.set(o.groupId[i],src>=0?float(o.groupOf(src)):0.f);
        int b=o.osc[i],m=o.xmod+i*4;
        for(int j=1;j<12;++j)p.set(b+j,src<0?o.controls[size_t(b+j)].initial:o.p(o.osc[src]+j));
        for(int j=0;j<3;++j)p.set(o.unison[i]+j,src<0?o.controls[size_t(o.unison[i]+j)].initial:o.p(o.unison[src]+j));
        for(int j=1;j<4;++j)p.set(m+j,src<0?o.controls[size_t(m+j)].initial:o.p(o.xmod+4*src+j));
        int link=src>=0?orbitFrom(o,src):-1;
        route(p,o,i,link==src&&src>=0?i:link);
        at=juce::jlimit(0,list.count,at);
        for(int j=list.count;j>at;--j)list.ids[j]=list.ids[j-1];
        list.ids[at]=i;++list.count;rank(p,o,list);
        p.set(b,float(type));select(p,i);
        p.hint=(src<0?"Added generator ":"Copied to generator ")+S(i+1);p.repaint();
    }
    template<class P> static void menu(P& p,const Orbit& o,int i,juce::Point<int> where){
        juce::PopupMenu menu;
        menu.addItem(1,"Copy generator",o.displayOrder().count<Orbit::generators);
        menu.addItem(2,"Remove generator");
        menu.addItem(3,"Move to first");menu.addItem(4,"Move to last");
        const int current=o.groupOf(i);
        auto order=o.displayOrder();
        bool used[Orbit::generators+1]{};
        for(int j=0;j<order.count;++j)used[o.groupOf(order.ids[j])]=true;
        juce::PopupMenu groups;
        for(int n=1;n<=Orbit::generators;++n)if(!used[n]){
            groups.addItem(100+n,"New group G"+S(n));break;
        }
        for(int n=1;n<=Orbit::generators;++n)if(used[n])
            groups.addItem(100+n,"Join G"+S(n),n!=current,n==current);
        if(current){
            groups.addSeparator();
            groups.addItem(100,"Leave G"+S(current));
            groups.addItem(201,"Move group to first");
            groups.addItem(202,"Move group to last");
            groups.addItem(203,"Ungroup all in G"+S(current));
            juce::PopupMenu outputs;
            const auto& options=o.controls[size_t(o.osc[i]+3)].options;
            for(int j=0;j<options.size();++j)outputs.addItem(210+j,options[j]);
            groups.addSubMenu("Route G"+S(current)+" to",outputs);
        }
        menu.addSubMenu("Generator group",groups);
        p.popup(menu,where,[&p,&o,i](int id){
            auto list=o.displayOrder();int pos=list.index(i);
            if(!id||pos<0)return;
            if(id>=100&&id<=100+Orbit::generators){
                p.remember();p.set(o.groupId[i],float(id-100));p.repaint();return;
            }
            if(id>=201&&id<=214){
                const int target=o.groupOf(i);
                if(!target)return;
                p.remember();
                if(id<=202){
                    std::stable_partition(list.ids.begin(),list.ids.begin()+list.count,
                        [&](int slot){return (o.groupOf(slot)==target)==(id==201);});
                    rank(p,o,list);select(p,i);
                }else for(int j=0;j<list.count;++j){
                    const int slot=list.ids[j];
                    if(o.groupOf(slot)!=target)continue;
                    if(id==203)p.set(o.groupId[slot],0);
                    else if(id>=210)p.set(o.osc[slot]+3,float(id-210));
                }
                p.repaint();return;
            }
            if(id==1)insert(p,o,int(o.p(o.osc[i])),i,pos+1);
            if(id==2)remove(p,o,i);
            if(id==3||id==4){
                p.remember();int dst=id==3?0:list.count-1;
                while(pos!=dst){int j=pos+(dst>pos?1:-1);std::swap(list.ids[pos],list.ids[j]);pos=j;}
                rank(p,o,list);select(p,i);
            }
        });
    }
    template<class P> static void modulation(P& p,const Orbit& o,int i,juce::Point<int> where){
        juce::PopupMenu menu;
        menu.addItem(1,"Disconnect",orbitFrom(o,i)>=0);
        auto list=o.displayOrder();
        for(int n=0;n<list.count;++n){
            auto j=list.ids[n];
            juce::PopupMenu modes;
            const auto& names=o.controls[size_t(o.xmod+4*i+1)].options;
            for(int k=0;k<names.size();++k)
                modes.addItem(100+5*j+k,names[k],true,orbitFrom(o,i)==j&&int(o.p(o.xmod+4*i+1))==k);
            menu.addSubMenu("Gen "+S(j+1)+"   "+controlText(o,o.osc[j]),modes);
        }
        p.popup(menu,where,[&p,&o,i](int id){
            if(!id)return;
            int k=o.xmod+4*i;
            if(id==1){p.remember();route(p,o,i,-1);p.set(k+2,0);p.repaint();return;}
            if(id<100||id>=100+5*Orbit::generators)return;
            int source=(id-100)/5;
            if(!o.p(o.osc[source])||!o.p(o.osc[i]))return;
            p.remember();route(p,o,i,source);p.set(k+1,float((id-100)%5));
            if(!o.p(k+2))p.set(k+2,.25f);
            p.hint="Drag the signed depth bar to adjust audio modulation";p.repaint();
        });
    }
    template<class P> static void module(P& p,const Orbit& o,int lane,int part,juce::Point<int> where){
        int k=o.lane[lane]+part;
        const auto& names=o.controls[size_t(k)].options;
        juce::PopupMenu menu;
        for(int j=1;j<names.size();++j)menu.addItem(j,names[j],true,int(o.p(k))==j);
        if(o.p(k)>0){
            menu.addSeparator();menu.addItem(20,"Remove module");
            menu.addItem(21,part==0?"Filter first":"Drive first");
            for(int dst=0;dst<3;++dst)if(dst!=lane){
                bool empty=o.p(o.lane[dst]+part)==0;
                menu.addItem(30+dst,"Copy to lane "+S(dst+1),empty);
                menu.addItem(40+dst,"Move to lane "+S(dst+1),empty);
            }
        }
        p.popup(menu,where,[&p,&o,k,lane,part](int id){
            if(!id)return;
            if(id>0&&id<o.controls[size_t(k)].options.size()){p.remember();p.set(k,float(id));}
            else if(id==21){p.remember();p.set(o.lane[lane]+7,part==0?1.f:0.f);}
            else if(id==20||(id>=30&&id<=32)||(id>=40&&id<=42)){
                int length=part==0?4:3;
                if(id>=30&&o.p(o.lane[id%10]+part)!=0)return;
                p.remember();
                if(part==0)for(int j=0;j<2;++j){
                    int t=o.tone[lane]+j;
                    if(id>=30)p.set(o.tone[id%10]+j,o.p(t));
                    if(id==20||id>=40)p.set(t,o.controls[size_t(t)].initial);
                }
                if(id>=30)for(int j=length-1;j>=0;--j)p.set(o.lane[id%10]+part+j,o.p(k+j));
                if(id==20||id>=40)for(int j=0;j<length;++j)p.set(k+j,o.controls[size_t(k+j)].initial);
            }
            p.repaint();
        });
    }
    template<class P> bool down(P& p,const juce::MouseEvent& ev){
        if(!p.plot.contains(ev.getPosition()))return false;
        const auto& o=static_cast<const Orbit&>(p.e);
        const int page=orbitLayout(o,p.dev.page),i=orbitGenerator(page);
        int x=ev.x-p.plot.getX(),y=ev.y-p.plot.getY();
        if(i>=0&&int(o.p(o.osc[i]))==6&&!ev.mods.isPopupMenu()&&x>=14&&x<=464&&y>=35&&y<=167){
            tableDrag=o.osc[i]+2;
            p.remember();p.drag=tableDrag;
            o.controls[size_t(tableDrag)].parameter->beginChangeGesture();
            return drag(p,ev);
        }
        if((page==6||(i>=0&&int(o.p(o.osc[i]))==9))&&!ev.mods.isPopupMenu()){
            const int width=page==6?338:442;
            if(x>=11&&x<=25+width&&y>=34&&y<=168){
                if(y>=68&&y<=134&&o.playCursor.load(std::memory_order_relaxed)>=0){
                    sampleWidth=width;seeking=true;
                    return drag(p,ev);
                }
                const float a=o.p(o.loopStart);
                const auto view=o.sampleOverview();
                const float cycle=view?float(view->rate/(view->frames*double(orbitgen::noteHz(o.p(o.sample))))):0.f;
                loopEnd=std::min(1.f,a+std::max(cycle,o.p(o.loopStart+1)));
                const float px=float(x-18);
                const bool looping=o.p(o.sample+3)>0;
                const float dl=std::abs(px-width*a),dr=std::abs(px-width*loopEnd);
                const bool edge=looping&&y>=60&&(y>=139||std::min(dl,dr)<=7);
                sampleDrag=edge?o.loopStart+int(dr<dl):o.sample+1;
                sampleWidth=width;sampleX=ev.x;loopMinimum=std::max(.00001f,cycle);
                loopX=edge?(sampleDrag==o.loopStart?a:loopEnd):o.p(sampleDrag);
                // Anchor on the handle for fine motion. Keep the anchor when
                // Shift changes mid-gesture instead of jumping to the pointer.
                if(!ev.mods.isShiftDown())loopX=Orbit::clip(px/width);
                p.remember();
                o.controls[size_t(sampleDrag)].parameter->beginChangeGesture();
                if(sampleDrag==o.loopStart)o.controls[size_t(o.loopStart+1)].parameter->beginChangeGesture();
                p.drag=sampleDrag;
                return drag(p,ev);
            }
        }
        if((page==4||page==5||page==25)&&!ev.mods.isPopupMenu()){
            float best=11.f;
            const float rate=std::max(1.f,float(o.viewRate.load()));
            for(int set=0;set<(page==5?1:2);++set){
                const OrbitEnvelopeView view(o,set,rate);
                const int origin=set||page==5?384:18;
                for(int j=0;j<3;++j){
                    const auto hit=view.point(set||page==5?384:18,j);
                    const float d=hit.getDistanceFrom({float(x),float(y)});
                    if(d>=best)continue;
                    best=d;p.envDrag=j;p.envSet=set;curveDrag=-1;
                    p.envStart=p.envValues(set);
                    const float stretch=j==2?(view.end-view.off)/p.envStart[3]:
                        (j==1&&view.s.sustain<1?(view.sustain-view.held)/p.envStart[1]:1.f);
                    p.envScale=view.scale*std::max(.001f,stretch);
                }
                for(int j=0;j<3;++j){
                    const auto mid=view.curve(origin,j);
                    const bool footer=y>=171&&y<195&&x>=origin+114*j&&x<origin+114*j+110;
                    if(!footer&&!view.visibleCurve(origin,j))continue;
                    const float d=footer?0.f:mid.getDistanceFrom({float(x),float(y)});
                    if(d>=best)continue;
                    best=d;p.envDrag=-1;curveDrag=o.shapeEnv[set]+2+j;
                }
            }
            if(curveDrag>=0){
                p.remember();
                if(ev.getNumberOfClicks()>1){p.set(curveDrag,0);curveDrag=-1;p.repaint();return true;}
                curveStart=o.p(curveDrag);curveY=ev.y;
                p.drag=curveDrag;o.controls[size_t(curveDrag)].parameter->beginChangeGesture();
                p.hint="Drag vertically for curvature   /   Shift for fine control   /   Double-click to reset";
                p.repaint();return true;
            }
            if(p.envDrag>=0){p.remember();p.downAt=ev.getPosition();}
            return true;
        }
        if(page==15&&x>=82&&x<166&&y>=44){
            const int row=(y-44)/49;
            if(row>=3||(y-44)%49>=26)return false;
            if(ev.mods.isPopupMenu())p.controlMenu(o.polyLanes,ev.getScreenPosition());
            else {
                p.remember();
                p.set(o.polyLanes,o.p(o.polyLanes)>row?float(row):float(row+1));
                p.hint="Poly lanes process each voice. Shared lanes process the sum.";
                p.repaint();
            }
            return true;
        }
        if(page>=7&&page<=9&&y>=5&&y<32){
            if(ev.mods.isPopupMenu())module(p,o,page-7,x<370?0:4,ev.getScreenPosition());
            else laneDrag=x<370?0:1;
            return true;
        }
        if(page==24&&x>=48&&x<132&&y>=41){
            int j=(y-41)/39;
            if(j>=Orbit::midiRows||(y-41)%39>=24)return false;
            int k=o.ccBase+3*j;
            if(ev.mods.isPopupMenu())p.controlMenu(k,ev.getScreenPosition());
            else p.handleMappingMenu(k,1101);
            return true;
        }
        if(i<0)return false;
        auto list=o.displayOrder();
        if((x>=650&&x<724&&y>=6&&y<=31)||(!o.p(o.osc[i])&&x<470)){
            if(list.count==Orbit::generators){p.hint="All 32 generators are in use";return true;}
            juce::PopupMenu m;
            const auto& options=o.controls[size_t(o.osc[i])].options;
            for(int j=1;j<options.size();++j)m.addItem(j,options[j]);
            p.popup(m,ev.getScreenPosition(),[&p,&o,i](int id){
                if(id>0&&id<o.controls[size_t(o.osc[i])].options.size())
                    insert(p,o,id,-1,o.displayOrder().count,i);
            });return true;
        }
        if(x<494||x>724)return false;
        if(y>=34&&y<134){
            int pos=orbitTop(list,i)+(y-34)/25;
            if(pos>=list.count)return false;
            int j=list.ids[pos];
            if(ev.mods.isPopupMenu()||(x>=601&&x<631&&o.groupOf(j)&&!ev.mods.isCommandDown()&&!ev.mods.isCtrlDown()))
                menu(p,o,j,ev.getScreenPosition());
            else if(x>=695)remove(p,o,j);
            else {moving=j;copy=ev.mods.isCommandDown()||ev.mods.isCtrlDown();}
            return true;
        }
        if(y>=136&&y<160&&o.p(o.osc[i])){
            modulation(p,o,i,ev.getScreenPosition());return true;
        }
        if(y>=160&&y<=180&&orbitFrom(o,i)>=0){
            depth=o.xmod+i*4+2;depthStart=p.plot.getX()+608;
            p.remember();p.drag=depth;o.controls[size_t(depth)].parameter->beginChangeGesture();
            return drag(p,ev);
        }
        return false;
    }
    template<class P> bool drag(P& p,const juce::MouseEvent& ev){
        if(seeking){
            auto& o=static_cast<Orbit&>(p.e);
            const float target=Orbit::clip(float(ev.x-p.plot.getX()-18)/sampleWidth);
            o.seekRequest.store(target,std::memory_order_relaxed);
            p.hint="Seek held notes   "+S(target*100,1)+" %   /   Drag top handle for offset";
            p.repaint();return true;
        }
        if(curveDrag>=0){
            const auto& o=static_cast<const Orbit&>(p.e);
            const bool attack=curveDrag==o.shapeEnv[0]+2||curveDrag==o.shapeEnv[1]+2;
            const float change=(curveY-ev.y)*(ev.mods.isShiftDown()?.001f:.01f);
            p.set(curveDrag,curveStart+(attack?change:-change));
            curveY=ev.y;curveStart=o.p(curveDrag);
            p.hint=o.controls[size_t(curveDrag)].label+"   "+S(curveStart,3);
            p.repaint();return true;
        }
        if(tableDrag>=0){
            p.set(tableDrag,Orbit::clip(float(ev.x-p.plot.getX()-18)/442.f));
            p.repaint();return true;
        }
        if(sampleDrag>=0){
            const auto& o=static_cast<const Orbit&>(p.e);
            const bool fine=ev.mods.isShiftDown();
            const float x=loopX=Orbit::clip(loopX+(fine?.1f:1.f)*(ev.x-sampleX)/sampleWidth);
            sampleX=ev.x;
            if(sampleDrag==o.loopStart){
                const float a=std::min(x,std::max(0.f,loopEnd-loopMinimum));
                p.set(o.loopStart,a);
                auto* length=o.controls[size_t(o.loopStart+1)].parameter;
                length->setValueNotifyingHost(length->convertTo0to1(loopEnd-a));
            }else if(sampleDrag==o.loopStart+1)p.set(sampleDrag,std::max(loopMinimum,x-o.p(o.loopStart)));
            else p.set(sampleDrag,x);
            p.hint="Top: offset   /   Bottom: loop bounds   /   Shift: fine adjustment";
            p.repaint();return true;
        }
        if(depth>=0){
            p.set(depth,juce::jlimit(-1.f,1.f,(ev.x-depthStart)/110.f));p.repaint();return true;
        }
        if(laneDrag>=0){p.hint="Drop over the other header to change processing order";return true;}
        if(moving<0)return false;
        p.hint=copy?"Drop on a generator to copy":"Drop on a generator to move";p.repaint();return true;
    }
    template<class P> bool up(P& p,const juce::MouseEvent& ev){
        if(seeking){seeking=false;p.hint={};p.repaint();return true;}
        if(curveDrag>=0){curveDrag=-1;p.finish();p.hint={};p.repaint();return true;}
        if(tableDrag>=0){tableDrag=-1;p.finish();return true;}
        if(sampleDrag>=0){
            const auto& o=static_cast<const Orbit&>(p.e);
            if(sampleDrag==o.loopStart)o.controls[size_t(o.loopStart+1)].parameter->endChangeGesture();
            sampleDrag=-1;p.finish();p.hint={};p.repaint();return true;
        }
        if(depth>=0){depth=-1;p.finish();return true;}
        if(laneDrag>=0){
            auto& o=static_cast<const Orbit&>(p.e);
            int lane=orbitLayout(o,p.dev.page)-7,part=laneDrag;
            laneDrag=-1;p.hint={};
            if(lane<0||lane>2)return true;
            if(!ev.mouseWasDraggedSinceMouseDown())module(p,o,lane,part*4,ev.getScreenPosition());
            else if(p.plot.contains(ev.getPosition())&&(ev.x-p.plot.getX()<370?0:1)!=part){
                int k=o.lane[lane]+7;p.remember();p.set(k,1-o.p(k));p.repaint();
            }
            return true;
        }
        if(moving<0)return false;
        const auto& o=static_cast<const Orbit&>(p.e);
        int i=moving;moving=-1;
        auto list=o.displayOrder();int start=list.index(i),j=orbitGenerator(orbitLayout(o,p.dev.page));
        p.hint={};
        if(start<0||j<0)return true;
        if(!ev.mouseWasDraggedSinceMouseDown()){select(p,i);return true;}
        int x=ev.x-p.plot.getX(),y=ev.y-p.plot.getY();
        if(x<490||x>725||y<32||y>136)return true;
        int dst=juce::jlimit(0,list.count-1,orbitTop(list,j)+std::max(0,y-34)/25);
        if(copy||ev.mods.isCommandDown()||ev.mods.isCtrlDown()){
            insert(p,o,int(o.p(o.osc[i])),i,dst+1);return true;
        }
        if(start!=dst){
            p.remember();
            while(start!=dst){int n=start+(dst>start?1:-1);std::swap(list.ids[start],list.ids[n]);start=n;}
            rank(p,o,list);
        }
        select(p,i);p.repaint();return true;
    }
};
} // namespace pwvis

