#pragma once
namespace pwvis {
namespace tableview {
using S = juce::String;
constexpr int mid = juce::Justification::centred;
constexpr int right = juce::Justification::centredRight;

inline void trace(juce::Graphics& g, juce::Path p, juce::Colour colour, float baseline) {
    g.setColour(colour);
    g.strokePath(p,juce::PathStrokeType(2.f,juce::PathStrokeType::curved));
    p.lineTo(498.f,baseline);
    p.lineTo(44.f,baseline);
    p.closeSubPath();
    g.setGradientFill(juce::ColourGradient(colour.withAlpha(.23f),0,40,colour.withAlpha(.025f),0,166,false));
    g.fillPath(p);
}

inline void imprint(juce::Graphics& g, const Convolver& c, juce::Colour ac, int page) {
    auto value = [&](int i){return c.p(i);};
    auto option = [&](int i){return c.controls[size_t(i)].options[int(value(i))];};
    auto pct = [&](int i){return S(value(i),1)+"%";};
    const S source=option(c.model);
    if (page==0) {
        label(g,"CONVOLUTION PATH",18,9,240,18,white,13,juce::Justification::centredLeft,true);
        const float wet=value(c.wet)*.01f, fb=value(c.fb);
        const auto dryInk=white.withAlpha(.2f+.55f*(1-wet));
        const auto wetInk=ac.withAlpha(.32f+.68f*wet);
        label(g,S((1-wet)*100,1)+"% DRY",285,34,160,16,dryInk,12,mid);
        label(g,pct(c.wet)+" WET",544,9,178,18,ac,13,right,true);
        line(g,32,103,32,55,dryInk);
        line(g,32,55,683,55,dryInk);
        line(g,683,55,683,103,dryInk);
        line(g,18,103,683,103,wetInk,1.7f);
        line(g,683,103,722,103,white,1.7f);
        dot(g,32,103,3,white);
        dot(g,683,103,6,white);
        dot(g,683,103,3,bg);
        auto arrow=[&](float x,float y,float dir,juce::Colour ink) {
            line(g,x-dir*5,y-4,x,y,ink,1.5f);
            line(g,x-dir*5,y+4,x,y,ink,1.5f);
        };
        arrow(721,103,1,white);
        arrow(657,55,1,dryInk);
        const auto loop=ac.withAlpha(.3f+.7f*std::abs(fb)*.01f);
        line(g,505,103,505,168,loop,1.5f);
        line(g,505,168,55,168,loop,1.5f);
        line(g,55,168,55,103,loop,1.5f);
        arrow(162,168,-1,loop);
        dot(g,55,103,2.5f,loop);
        dot(g,505,103,2.5f,loop);
        g.setColour(bg); g.fillRect(183,156,195,24);
        label(g,"FEEDBACK   "+S(fb,1)+"%",183,156,195,24,fb==0?muted:ac,13,mid,true);
        auto stage=[&](int x,const S& title,const S& v) {
            g.setColour(bg); g.fillRoundedRectangle(float(x),77,123,52,6);
            g.setColour(wetInk.withMultipliedAlpha(.075f)); g.fillRoundedRectangle(float(x),77,123,52,6);
            g.setColour(wetInk.withMultipliedAlpha(.5f)); g.drawRoundedRectangle(float(x),77,123,52,6,1);
            label(g,title,x,82,123,16,muted,12,mid,true);
            label(g,v,x,99,123,24,white,16,mid,true);
            arrow(float(x)-7,103,1,wetInk);
        };
        stage(80,"PRE-DELAY",value(c.sync)>.5f ? S(int(value(c.steps)))+" x 1/"+option(c.denom) : S(value(c.delay),1)+" ms");
        stage(228,"IMPULSE",source);
        stage(375,"TONE",pct(c.tone));
        stage(524,"OUTPUT",S(value(c.trim),1)+" dB");
        return;
    }
    const float start=value(c.start)*.01f, end=std::max(start,value(c.end)*.01f);
    const float rise=value(c.fadeIn)*.01f,fall=value(c.fadeOut)*.01f;
    bool rev=value(c.reverse)>.5f;
    label(g,"SOURCE WINDOW",18,9,178,18,white,13,juce::Justification::centredLeft,true);
    label(g,source+"    /    "+(rev?"Reverse":"Forward"),211,9,287,18,ac,13,right,true);
    float x0=44+454*start, x1=44+454*end;
    for(int i=0;i<=4;++i) {
        int x=44+454*i/4;
        line(g,float(x),42,float(x),165,grid);
        label(g,S(i*25)+"%",x-22,173,44,17,muted,12,mid);
    }
    for(int i=0;i<3;++i) line(g,44,43+61.f*i,498,43+61.f*i,grid);
    juce::Path envelope;
    envelope.startNewSubPath(x0,165);
    for(int i=0;i<=454;++i) {
        float t=i/454.f;
        float a=(rise>0?std::min(1.f,t/rise):1.f)*(fall>0?std::min(1.f,(1-t)/fall):1.f);
        envelope.lineTo(x0+t*(x1-x0),165-122*a);
    }
    envelope.lineTo(x1,165);
    g.setColour(ac.withAlpha(.18f)); g.fillPath(envelope);
    g.setColour(ac); g.strokePath(envelope,juce::PathStrokeType(2));
    for(float x:{x0,x1}) { line(g,x,42,x,165,ac); dot(g,x,42,3,ac); }
    line(g,526,15,526,187,grid);
    auto row=[&](int y,const S& name,int key) {
        label(g,name,546,y,80,20,muted);
        label(g,pct(key),627,y,95,20,white,14,right,true);
    };
    row(14,"Start",c.start); row(49,"End",c.end); row(84,"Fade in",c.fadeIn);
    row(119,"Fade out",c.fadeOut); row(154,"Stretch",c.stretch);
}

// Show the selected bank, with the active interpolated frame in the foreground.
inline void bankView(juce::Graphics& g,const tablefx::Bank& bank,float scan,bool shape,juce::Colour ac) {
    line(g,526,15,526,187,grid);
    label(g,"FRAME",545,9,82,18,white,13,juce::Justification::centredLeft,true);
    label(g,S(juce::roundToInt(scan*255)+1)+" / 256",620,9,102,18,ac,13,right,true);
    auto drawFrame=[&](float f,bool selected) {
        float pos=f*float(bank.size()-1);
        auto& a=bank[size_t(pos)];
        auto& b=bank[std::min(size_t(pos)+1,bank.size()-1)];
        juce::Path p;
        for(int i=0;i<=144;++i) {
            float x=546+i+30*f;
            float j=i*(tablefx::N-1)/144.f;
            float z=shape ? tablefx::mix(a.point(j),b.point(j),pos-int(pos)) :
                tablefx::mix(std::abs(a.bins[1+i/3]),std::abs(b.bins[1+i/3]),pos-int(pos));
            float y=149-79*f-(shape?21*std::clamp(z,-1.f,1.f):33*std::clamp(z,0.f,1.f)-10);
            if(i==0) p.startNewSubPath(x,y); else p.lineTo(x,y);
        }
        g.setColour(selected?ac:muted.withAlpha(.32f));
        g.strokePath(p,juce::PathStrokeType(selected?2.f:1.f));
    };
    for(int i=0;i<=12;++i) drawFrame(i/12.f,false);
    drawFrame(scan,true);
    line(g,546,183,721,183,grid,2);
    line(g,546,183,546+175*scan,183,ac,2);
    dot(g,546+175*scan,183,3.5f,ac);
}

inline void curves(juce::Graphics& g,const tablefx::Tables& e,bool shape,juce::Colour ac) {
    const int key=int(e.p(e.table));
    // Hold one immutable snapshot across both plots, including any concurrent file change.
    const auto snapshot=e.importedBank();
    const bool useFile=key==0 && bool(snapshot) && !snapshot->empty();
    const auto& bank=useFile ? *snapshot : e.built[key%3];
    const S name=useFile ? S("Custom WAV") : key==0 ? S(shape?"Silk":"Vowels") : e.controls[size_t(e.table)].options[key];
    const int frame=shape?static_cast<const ShaperTable&>(e).frame:static_cast<const FilterTable&>(e).frame;
    const float scan=std::clamp((e.p(frame)-1)/255.f,0.f,1.f);
    bankView(g,bank,scan,shape,ac);
    const float pos=scan*float(bank.size()-1), frac=pos-int(pos);
    auto& a=bank[size_t(pos)];
    auto& b=bank[std::min(size_t(pos)+1,bank.size()-1)];
    auto title=[&](const S& heading,const S& detail){
        label(g,heading,18,9,180,18,white,13,juce::Justification::centredLeft,true);
        label(g,name+"    /    "+detail,198,9,300,18,ac,13,right,true);
    };
    auto tick=[&](float x,const S& s) {
        line(g,x,40,x,166,grid);
        label(g,s,juce::roundToInt(x)-20,173,40,17,muted,12,mid);
    };
    auto level=[&](float y,const S& s) {
        line(g,44,y,498,y,grid);
        label(g,s,4,juce::roundToInt(y)-9,32,18,muted,12,right);
    };
    juce::Path p;
    if(shape) {
        const auto& sh=static_cast<const ShaperTable&>(e);
        const int mode=int(e.p(sh.edge));
        title("TRANSFER CURVE",e.controls[size_t(sh.edge)].options[mode]+"    /    "+S(e.p(sh.drive),1)+" dB");
        const float gain=juce::Decibels::decibelsToGain(e.p(sh.drive)),off=e.p(sh.bias)*.01f;
        const float shift=e.p(sh.phase)/360.f, blur=e.p(sh.smooth)*tablefx::N*.005f;
        for(int i=0;i<=4;++i) tick(44+113.5f*i,S(.5f*i-1.f,1));
        level(42,"+1"); level(103,"0"); level(164,"-1");
        line(g,44,164,498,42,muted.withAlpha(.45f));
        for(int i=0;i<=908;++i) {
            float u=.5f*(1+off+gain*(i/454.f-1));
            if(mode==0) u=std::clamp(u,0.f,1.f);
            if(mode==2) u-=std::floor(u);
            if(mode==1) u=1-std::abs(1-(u-2*std::floor(.5f*u)));
            u+=shift;
            if(u>1 || u<0) u-=std::floor(u);
            float j=std::clamp(u,0.f,1.f)*(tablefx::N-1);
            float z=std::clamp(tablefx::mix(a.lookup(j,blur),b.lookup(j,blur),frac),-1.f,1.f);
            if(i==0) p.startNewSubPath(44,103-61*z); else p.lineTo(44+.5f*i,103-61*z);
        }
        trace(g,p,ac,103);
        return;
    }
    const auto& ft=static_cast<const FilterTable&>(e);
    const int mode=int(e.p(ft.mode));
    const float fc=e.p(ft.cutoff),amount=e.p(ft.resonance)*.01f;
    const S hz=S(fc,1)+" Hz";
    if(mode==3) {
        title("RAW TAPS AT 48 kHz",hz);
        tick(44,"-256"); tick(271,"0"); tick(498,"256");
        level(42,"+1"); level(103,"0"); level(164,"-1");
        float taps[513]{}, peak=.00001f;
        for(int j=0;j<=512;++j) {
            float x=(j-256)*tablefx::N*fc/(24*48000.f);
            if(std::abs(x)>=tablefx::N*.5f) continue;
            if(x<0) x+=tablefx::N;
            x=std::min(x,float(tablefx::N-1));
            taps[j]=tablefx::mix(a.point(x),b.point(x),frac);
            peak=std::max(peak,std::abs(taps[j]));
        }
        for(int j=0;j<=512;++j) {
            float y=103-61*taps[j]/peak;
            if(!j) p.startNewSubPath(44,y); else p.lineTo(44+454.f*j/512,y);
        }
        trace(g,p,ac,103);
        return;
    }
    title("TARGET MAGNITUDE",e.controls[size_t(ft.mode)].options[mode]+"    /    "+hz);
    auto axis=[](float f){return 44+454*std::log(f/20.f)/std::log(1025.f);};
    for(int f:{20,50,100,200,500,1000,2000,5000,10000,20000})
        tick(axis(float(f)),f<1000?S(f):S(f/1000)+"k");
    for(int d:{10,0,-10,-20,-30,-40,-50}) level(61.f-2*d,d==10?S("+10"):S(d));
    auto ordinate=[&](float f) {
        float h=f*24/fc;
        auto sample=[&](const tablefx::Frame& fr) {
            if(h>=tablefx::N/2) return 0.f;
            int k=int(h);
            return std::abs(fr.bins[k]+(h-k)*(fr.bins[k+1]-fr.bins[k]));
        };
        float mag=tablefx::mix(sample(a),sample(b),frac);
        float v=std::clamp(std::pow(std::max(.006f,1.65f*mag),amount),.001f,3.f);
        return std::min(166.f,61-40*std::log10(v));
    };
    p.startNewSubPath(44,ordinate(20));
    for(int i=1;i<=908;++i) p.lineTo(44+.5f*i,ordinate(20*std::pow(1025.f,i/908.f)));
    trace(g,p,ac,166);
    line(g,axis(fc),39,axis(fc),166,white.withAlpha(.6f));
    dot(g,axis(fc),ordinate(fc),4,white);
}
} // namespace tableview

inline void tables(juce::Graphics& g,int id,const Engine& e,juce::Colour accent,int page) {
    if(id==1) tableview::imprint(g,static_cast<const Convolver&>(e),accent,page);
    if(id==4 || id==7) tableview::curves(g,static_cast<const tablefx::Tables&>(e),id==7,accent);
}
} // namespace pwvis
