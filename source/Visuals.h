#pragma once
// Included after the processor headers in Suite.cpp.
namespace pwvis {
inline const juce::Colour bg    { 0xff101419 };
inline const juce::Colour white { 0xffeef3f7 };
inline const juce::Colour muted { 0xffa2b0be };
inline const juce::Colour grid  { 0xff2a343e };

inline void label(juce::Graphics& g, const juce::String& text, int x, int y, int w, int h,
                  juce::Colour colour, float size=13.f, int align=juce::Justification::centredLeft,
                  bool bold=false)
{
    if (w<=0 || h<=0 || text.isEmpty()) return;
    g.setColour(colour);
    g.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
    g.drawFittedText(text,x,y,w,h,juce::Justification(align),1,.75f);
}
inline void line(juce::Graphics& g, float x1, float y1, float x2, float y2,
                 juce::Colour colour, float thickness=1.f)
{
    g.setColour(colour);
    g.drawLine(x1,y1,x2,y2,thickness);
}
inline void dot(juce::Graphics& g, float x, float y, float radius, juce::Colour colour)
{
    g.setColour(colour);
    g.fillEllipse(x-radius,y-radius,2.f*radius,2.f*radius);
}

inline void ember(juce::Graphics& g, const Engine& e, juce::Colour accent)
{
    using J=juce::Justification;
    using Str=juce::String;
    const double drive=e.p(0)*.01, fuzz=e.p(1)*.01, width=e.p(2),
                 hz=e.p(3), mix=e.p(4)*.01;
    const double gain=1.+10.*drive*drive, amount=std::min(1.,3.*drive);
    // Static shaper at a unit peak. Display the mix law in the same reference
    // frame, before interpolation, DC removal and stereo delay.
    auto transfer=[=](double u) {
        return (1.-.18*drive)*((1.-fuzz)*((1.-amount)*u+amount*std::tanh(gain*u))
               +fuzz*(std::tanh(6.*u+.15*fuzz)-std::tanh(.15*fuzz)));  // mirrors Ember.h process()
    };
    label(g,"SHAPER TRANSFER",18,9,150,18,white,13,J::centredLeft,true);
    line(g,192,18,211,18,muted);
    label(g,"Dry",217,9,34,18,muted);
    line(g,256,18,275,18,white);
    label(g,"Wet",281,9,36,18,white);
    line(g,322,18,341,18,accent,2.5f);
    label(g,"Mix  "+Str(100.*mix,1)+"%",347,9,90,18,accent,13,J::centredLeft,true);
    constexpr float x0=46.5f, x1=424.5f, midY=104.5f, plotH=64.f;
    const float limit=std::max(1.f,float(std::ceil(-10.*transfer(-1.))*.1));
    const float scaleY=plotH/limit;
    for(int i=0;i<=8;++i) {
        const float x=x0+(x1-x0)*i/8.f, y=midY+(i-4)*plotH/4.f;
        const auto ink=i==4 ? muted.withAlpha(.4f) : grid;
        line(g,x,midY-plotH,x,midY+plotH,ink);
        line(g,x0,y,x1,y,ink);
    }
    for (int k=-1;k<=1;++k) {
        const Str value=k>0 ? Str("+1") : Str(k);
        label(g,k && limit>1.f ? Str(limit*k,1) : value,4,96-64*k,34,17,muted,12,J::centredRight);
        label(g,value,220+189*k,175,31,17,muted,12,J::centred);
    }
    label(g,"Input",270,175,96,17,muted,12);
    juce::Path wet,blend;
    for(int i=0;i<=504;++i) {
        const double u=i/252.-1., v=transfer(u);
        const float x=x0+.75f*i, y1=midY-scaleY*float(v),
                    y2=midY-scaleY*float(u+mix*(v-u));
        if(i==0) { wet.startNewSubPath(x,y1); blend.startNewSubPath(x,y2); }
        else { wet.lineTo(x,y1); blend.lineTo(x,y2); }
    }
    // The shaded lobes show departure from a linear transfer.
    auto lobes=blend;
    lobes.lineTo(x1,midY-scaleY);
    lobes.lineTo(x0,midY+scaleY);
    lobes.closeSubPath();
    g.setColour(accent.withAlpha(.16f));
    g.fillPath(lobes);
    line(g,x0,midY+scaleY,x1,midY-scaleY,muted);
    g.setColour(white.withAlpha(.72f));
    g.strokePath(wet,juce::PathStrokeType(1.2f));
    g.setColour(accent);
    g.strokePath(blend,juce::PathStrokeType(2.4f,juce::PathStrokeType::curved));
    dot(g,235.5f,midY-scaleY*float(mix*transfer(0.)),4.6f,bg);
    dot(g,235.5f,midY-scaleY*float(mix*transfer(0.)),3.f,accent);

    line(g,449.5f,14,449.5f,188,grid);
    // Color pre-emphasis: the processor's own fit (pw::Ember::color), net gain
    // trim*|H| in dB, 0 dB at the middle grid line, +-12 dB full scale.
    label(g,"COLOR EMPHASIS",470,9,120,18,white,13,J::centredLeft,true);
    constexpr double rate=48000.;
    const auto fit=pw::Ember::color(hz);
    const bool coloured=fit.db>0;
    const auto eq=pw::Coeff::make(1,fit.hz*fit.ratio,fit.q,fit.db,rate);
    auto net=[&](double f){
        return coloured ? 20.*std::log10(fit.trim*std::abs(eq.eval(std::polar(1.,-pw::tau*f/rate)))) : 0.; };
    constexpr float left=481.5f, right=709.5f, zeroY=62.5f, pxPerDb=26.f/12.f;
    double peakDb=-100.;
    for(int i=0;i<=228;++i) peakDb=std::max(peakDb,net(20.*std::pow(10.,i/76.)));
    label(g,Str(hz,1)+" Hz   "+(coloured ? (peakDb>=0?"+":"")+Str(peakDb,1)+" dB peak" : Str("bypass")),
          582,9,140,18,accent,13,J::centredRight,true);
    for(int i=0;i<4;++i) {
        const auto x=left+76*i;
        line(g,x,34,x,90,grid);
        const char* ticks[]={"20","200","2k","20k"};
        label(g,ticks[i],int(x)-16,92,33,16,muted,12,J::centred);
    }
    for(int i=-1;i<=1;++i) line(g,left,zeroY-i*26,right,zeroY-i*26,i? grid : muted.withAlpha(.4f));
    juce::Path response;
    for(int i=0;i<=228;++i) {
        const float y=zeroY-float(juce::jlimit(-13.,13.,net(20.*std::pow(10.,i/76.)))*pxPerDb);
        if(i==0) response.startNewSubPath(left,y);
        else response.lineTo(left+i,y);
    }
    auto area=response;
    area.lineTo(right,zeroY);
    area.lineTo(left,zeroY);
    area.closeSubPath();
    g.setColour(accent.withAlpha(.18f));
    g.fillPath(area);
    g.setColour(accent);
    g.strokePath(response,juce::PathStrokeType(1.8f));
    const auto cx=left+float(76.*std::log10(hz/20.)), cy=zeroY-float(juce::jlimit(-13.,13.,net(hz))*pxPerDb);
    line(g,cx,cy,cx,zeroY,accent.withAlpha(.6f));
    dot(g,cx,cy,4.f,bg);
    dot(g,cx,cy,2.8f,white);

    line(g,470,116.5f,722,116.5f,grid);
    label(g,"WET DELAY",470,124,110,18,white,13,J::centredLeft,true);
    label(g,width==0. ? Str("Aligned") : Str(width>0 ? "L +":"R +")+Str(std::abs(width)*.1,2)+" ms",
          590,124,132,18,accent,13,J::centredRight,true);
    for(int ch=0;ch<2;++ch) {
        const float y=156.5f+23*ch, start=495.5f;
        const float x=start+float(2.2*std::max(0.,ch ? -width:width));
        label(g,ch ? "R":"L",470,int(y)-8,18,17,muted,12,J::centredLeft,true);
        line(g,start,y,start+220,y,grid,2);
        for(int i=0;i<=10;++i) {
            const float tick=start+i*22;
            line(g,tick,y-3,tick,y+3,muted.withAlpha(.45f));
        }
        if(x>start) line(g,start,y,x,y,accent,2);
        dot(g,x,y,4.f,accent);
    }
}
}

#include "VisualTables.h"
#include "VisualRack.h"
#include "VisualOrbit.h"

inline void drawVisual(juce::Graphics& g, juce::Rectangle<int> bounds, int id,
                       const Engine& e, juce::Colour accent, int page)
{
    const juce::Graphics::ScopedSaveState saved(g);
    if(!g.reduceClipRegion(bounds)) return;
    g.setOrigin(bounds.getPosition());
    g.fillAll(pwvis::bg);
    switch(id) {
        case 1: case 4: case 7: pwvis::tables(g,id,e,accent,page); break;
        case 3: pwvis::ember(g,e,accent); break;
        case 5: case 9: pwvis::rack(g,id,e,accent,page); break;
        case 6: pwvis::orbit(g,id,e,accent,page); break;
        default: break;
    }
}
