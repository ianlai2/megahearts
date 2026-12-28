// Include inside pw::Panel (Editor.h), after EditorSlots.h. Divide and Relay:
// free modulation routes (M2) and the modulator display (M3). Needs the engine's
// route list (PW_RACK_MODEL); without it every function is a no-op.
#if defined(PW_RACK_MODEL) && PW_RACK_MODEL
static constexpr int modChips=14;    // macros, LFOs, envelopes, followers; automation slots are in the menu
int modArmed=0;                      // source in target mode: dragging a control sets its depth
int modChipDrag=0,modTarget=-1,modRoute=-1;
float modStart=0;
bool modMoved=false;
Point<int> modAt;
Rectangle<int> modChip(int source)const{return {346+26*(source-1),328,24,19};}
S modShort(int s)const{return s<=8?"M"+S(s):s<=10?"L"+S(s-8):s<=12?"E"+S(s-10):"F"+S(s-12);}
int modFind(int source,int control)const{
    for(int r=0;r<Rack::maxRoutes;r++)if(rack().routeControl(r)==control&&int(e.p(rack().routeIds[r].source))==source)return r;
    return -1;
}
S modAmount(int route)const{float v=e.p(rack().routeIds[route].amount);return (v>0?"+":"")+S(v,std::abs(v)<10?1:0)+" %";}
bool modDown(const MouseEvent& ev){
    if(ev.mods.isPopupMenu())return false;
    auto p=ev.getPosition();
    for(int s=1;s<=modChips;s++)if(modChip(s).expanded(1,3).contains(p)){modChipDrag=s;modMoved=false;modAt=downAt=p;return true;}
    const int k=find(p);
    if(!modArmed||k<0||!rack().canModulate(k))return false;
    modTarget=k;modRoute=modFind(modArmed,k);modMoved=false;downAt=p;
    modStart=modRoute>=0?e.p(rack().routeIds[modRoute].amount):0.f;
    return true;
}
bool modDragTo(const MouseEvent& ev){
    if(modChipDrag){modAt=ev.getPosition();modMoved|=modAt.getDistanceFrom(downAt)>5;repaint();return true;}
    if(modTarget<0)return false;
    const float move=float(downAt.y-ev.y);
    if(!modMoved){
        if(std::abs(move)<2)return true;
        modMoved=true;remember();
        if(modRoute<0)modRoute=rack().addRoute(modArmed,modTarget,0.f);
    }
    if(modRoute<0){hint="All modulation routes are in use";repaint();return true;}
    set(rack().routeIds[modRoute].amount,jlimit(-100.f,100.f,modStart+move*(ev.mods.isShiftDown()?.06f:.6f)));
    hint=rack().sourceNames[modArmed]+"  to  "+e.controls[size_t(modTarget)].label+"     "+modAmount(modRoute);
    repaint();return true;
}
bool modUp(const MouseEvent& ev){
    if(modChipDrag){
        const int s=modChipDrag;modChipDrag=0;
        if(!modMoved){
            modArmed=modArmed==s?0:s;
            hint=modArmed?rack().sourceNames[s]+":  drag a control to set depth    /    Double-click to disconnect    /    Escape to finish":S();
        }else{const int k=find(ev.getPosition());if(k>=0)modConnect(s,k);}
        repaint();return true;
    }
    if(modTarget<0)return false;
    modTarget=-1;repaint();return true;
}
void modConnect(int source,int k){
    if(!rack().canModulate(k)){hint=e.controls[size_t(k)].label+" can't be modulated";return;}
    if(modFind(source,k)<0){
        remember();
        if(rack().addRoute(source,k,50.f)<0){hint="All modulation routes are in use";return;}
    }
    modArmed=source;
    hint=rack().sourceNames[source]+"  to  "+e.controls[size_t(k)].label+"     "+modAmount(modFind(source,k));
}
bool modDouble(const MouseEvent& ev){
    if(isRack()&&slotDouble(ev))return true;
    if(!isRack()||!modArmed)return false;
    const int k=find(ev.getPosition());
    if(k<0||!rack().canModulate(k))return false;
    const int r=modFind(modArmed,k);modTarget=-1;
    if(r>=0){remember();rack().removeRoute(r);hint=rack().sourceNames[modArmed]+" disconnected";repaint();}
    return true;
}
bool modKey(const KeyPress& key){
    if(groupEntry&&key.isKeyCode(KeyPress::escapeKey)){closeGroupEntry(false);return true;}
    if(!modArmed||!key.isKeyCode(KeyPress::escapeKey))return false;
    modArmed=0;hint={};repaint();return true;
}
void paintModulation(Graphics& g){
    auto& r=rack();
    for(int s=1;s<=modChips;s++){
        auto c=modChip(s).toFloat();const bool on=s==modArmed||s==modChipDrag;
        g.setColour(on?accent:tile);g.fillRoundedRectangle(c,4);
        g.setColour(on?dark:accent.withAlpha(.75f));
        g.fillRect(c.getX()+3,c.getBottom()-3,(c.getWidth()-6)*jlimit(0.f,1.f,std::abs(r.sourceNow(s))),1.6f);
        text(g,modShort(s),modChip(s),12,on?dark:muted,Justification::centred,true);
    }
    for(int i=0;i<int(current.size());i++){
        const int k=current[size_t(i)];auto& c=e.controls[size_t(k)];
        if(!r.canModulate(k))continue;
        auto box=cell(i);const bool small=box.getHeight()<150;
        if(modArmed){g.setColour(accent.withAlpha(.55f));g.drawRoundedRectangle(box.toFloat().reduced(1.f),7,1.2f);}
        if(c.options.size())continue;
        const float radius=(small?26.f:jmin(63.f,float(box.getWidth())*.31f))+(small?5.f:7.f);
        const float x=float(box.getCentreX()),y=float(box.getCentreY())+3,a=-2.42f,b=2.42f,v=c.parameter->getValue();
        float live=v;bool any=false;
        for(int n=0;n<Rack::maxRoutes;n++){
            if(r.routeControl(n)!=k)continue;
            const auto& id=r.routeIds[n];const int src=int(e.p(id.source));
            const bool on=e.p(id.on)>.5f,mine=modArmed==0||src==modArmed;
            const float amount=e.p(id.amount)*.01f;
            if(on){live+=amount*modCurved(r.sourceNow(src),e.p(id.curve)*.01f);any=true;}
            Path arc;arc.addCentredArc(x,y,radius,radius,0,a+(b-a)*v,a+(b-a)*jlimit(0.f,1.f,v+amount),true);
            g.setColour((on?fg:muted).withAlpha(mine?.85f:.28f));
            g.strokePath(arc,PathStrokeType(2.f,PathStrokeType::curved,PathStrokeType::rounded));
            if(modArmed&&src==modArmed)text(g,modAmount(n),box.withTrimmedTop(small?28:46).withHeight(16),12,fg,Justification::centred,true);
        }
        // Estimate from source level, depth and curve; bounds are applied in the engine.
        if(any){const float t=a+(b-a)*jlimit(0.f,1.f,live);g.setColour(accent);g.fillEllipse(x+std::sin(t)*radius-2.6f,y-std::cos(t)*radius-2.6f,5.2f,5.2f);}
    }
    if(modChipDrag&&modMoved){
        g.setColour(accent);g.drawLine(Line<float>(modChip(modChipDrag).getCentre().toFloat(),modAt.toFloat()),1.5f);
        g.fillEllipse(modAt.x-4.f,modAt.y-4.f,8,8);
    }
}
// Right-click menu of a control: its routes, and a way to add one from any source.
static constexpr int modMenuBase=2000,modMenuStep=20,modMenuAdd=8000;
void appendModulationMenu(PopupMenu& menu,int k){
    if(!isRack()||!rack().canModulate(k))return;
    menu.addSeparator();
    static const int curves[]={-100,-50,0,50,100},bounds[]={0,25,50,75,100};
    for(int r=0;r<Rack::maxRoutes;r++){
        if(rack().routeControl(r)!=k)continue;
        const auto& id=rack().routeIds[r];const int base=modMenuBase+modMenuStep*r;
        PopupMenu sub,curve,lower,upper;
        sub.addItem(base,"Enabled",true,e.p(id.on)>.5f);sub.addItem(base+1,"Enter amount...");sub.addItem(base+2,"Invert amount");
        for(int i=0;i<5;i++){
            curve.addItem(base+4+i,S(curves[i])+" %",true,std::abs(e.p(id.curve)-curves[i])<.5f);
            lower.addItem(base+9+i,S(bounds[i])+" %",bounds[i]<e.p(id.hi),std::abs(e.p(id.lo)-bounds[i])<.5f);
            upper.addItem(base+14+i,S(bounds[i])+" %",bounds[i]>e.p(id.lo),std::abs(e.p(id.hi)-bounds[i])<.5f);
        }
        sub.addSubMenu("Curve",curve);sub.addSubMenu("Lower bound",lower);sub.addSubMenu("Upper bound",upper);
        sub.addSeparator();sub.addItem(base+3,"Delete");
        menu.addSubMenu(rack().sourceNames[int(e.p(id.source))]+"   "+modAmount(r),sub);
    }
    PopupMenu add,slots;
    for(int s=1;s<rack().sourceNames.size();s++)(s<=modChips?add:slots).addItem(modMenuAdd+s,rack().sourceNames[s],modFind(s,k)<0);
    add.addSubMenu("Automation slots",slots);menu.addSubMenu("Add modulation",add);
}
bool handleModulationMenu(int k,int id){
    if(!isRack()||id<modMenuBase)return false;
    if(id>modMenuAdd){if(id-modMenuAdd<rack().sourceNames.size())modConnect(id-modMenuAdd,k);repaint();return true;}
    const int r=(id-modMenuBase)/modMenuStep,item=(id-modMenuBase)%modMenuStep;
    if(r>=Rack::maxRoutes||rack().routeControl(r)!=k||item>18)return false;
    const auto& ids=rack().routeIds[r];
    if(item==1){beginAmountEntry(r,k);return true;}
    remember();
    if(item==0)set(ids.on,e.p(ids.on)>.5f?0.f:1.f);
    else if(item==2)set(ids.amount,-e.p(ids.amount));
    else if(item==3)rack().removeRoute(r);
    else if(item<9)set(ids.curve,float(-100+50*(item-4)));
    else if(item<14)set(ids.lo,float(25*(item-9)));
    else set(ids.hi,float(25*(item-14)));
    repaint();return true;
}
void beginAmountEntry(int route,int k){
    int slot=-1;for(int i=0;i<int(current.size());i++)if(current[size_t(i)]==k)slot=i;
    if(slot<0)return;
    auto box=cell(slot);entryFor=-1;entry=std::make_unique<TextEditor>();
    entry->setBounds(box.withTop(box.getBottom()-36).reduced(10,4));entry->setJustification(Justification::centred);
    entry->setFont(Font(FontOptions(15.f)));
    entry->setColour(TextEditor::backgroundColourId,dark);entry->setColour(TextEditor::textColourId,fg);
    entry->setColour(TextEditor::outlineColourId,accent);entry->setColour(TextEditor::focusedOutlineColourId,accent);
    entry->setText(modAmount(route),false);entry->selectAll();
    entry->onReturnKey=[this,route,k]{
        double v=0;const S typed=entry?entry->getText():S();
        if(!pwtext::number(typed,v))hint="Could not read \""+typed+"\"";
        else if(rack().routeControl(route)==k){remember();set(rack().routeIds[route].amount,float(jlimit(-100.,100.,v)));}
        closeEntry();
    };
    entry->onEscapeKey=[this]{closeEntry();};entry->onFocusLost=[this]{closeEntry();};
    addAndMakeVisible(*entry);entry->grabKeyboardFocus();
}
// LFO and ENV pages show the modulator's output in the plot. Drag it to scale the
// depth, pick the range at the top right, click the trigger for mode and sensitivity.
int modulator()const{return (pages[dev.page].startsWith("ENV ")?2:0)+pages[dev.page].getTrailingIntValue()-1;}
int modDepthId(int m)const{return m<2?rack().lfo[m].id.depth:rack().detector[m-2].id.depth;}
int modThresholdId(int m)const{return m<2?rack().lfo[m].id.threshold:rack().detector[m-2].id.threshold;}
int modRangeId(int m)const{return m<2?rack().lfoRange[m]:rack().envRange[m-2];}
int modTriggerId(int m)const{return m<2?rack().lfoTrigger[m]:rack().envTrigger[m-2];}
Rectangle<int> modRangeButton(int i)const{return {plot.getRight()-196+62*i,plot.getY()+8,58,19};}
Rectangle<int> modTriggerButton()const{return {plot.getX()+330,plot.getY()+8,200,19};}
bool modulatorDown(const MouseEvent& ev){
    if(!modulatorShown()||!plot.contains(ev.getPosition()))return false;
    const int m=modulator();auto p=ev.getPosition();
    for(int i=0;i<3;i++)if(modRangeButton(i).contains(p)){if(!ev.mods.isPopupMenu()){remember();set(modRangeId(m),float(i));repaint();}return true;}
    if(modTriggerButton().contains(p)){triggerMenu(m,ev.getScreenPosition());return true;}
    if(ev.mods.isPopupMenu()){controlMenu(modDepthId(m),ev.getScreenPosition());return true;}
    // The panel's own knob drag does the rest, so fine mode, gestures and undo agree.
    remember();drag=modDepthId(m);startVal=e.controls[size_t(drag)].parameter->getValue();
    e.controls[size_t(drag)].parameter->beginChangeGesture();return true;
}
void triggerMenu(int m,Point<int> screen){
    PopupMenu menu;const int mode=modTriggerId(m),level=modThresholdId(m);
    static const int levels[]={-60,-40,-30,-20,-10,0};
    menu.addSectionHeader("Trigger");auto& options=e.controls[size_t(mode)].options;
    for(int i=0;i<options.size();i++)menu.addItem(1+i,options[i],true,int(e.p(mode))==i);
    menu.addSectionHeader("Sensitivity  "+display(level));
    for(int i=0;i<6;i++)menu.addItem(11+i,S(levels[i])+" dB");
    popup(menu,screen,[this,mode,level](int id){
        if(id<=0||id>16)return;
        remember();
        if(id<11)set(mode,float(id-1));
        else{
            auto* p=e.controls[size_t(level)].parameter;p->beginChangeGesture();
            p->setValueNotifyingHost(jlimit(0.f,1.f,p->getValueForText(S(levels[id-11])+" dB")));p->endChangeGesture();
        }
        repaint();
    });
}
// Route curve c (-1..1), as measured on Snap Heap: sign(s) * |s|^(2^(-3c)).
static float modCurved(float s,float c){return std::copysign(std::pow(std::abs(s),std::exp2(-3.f*c)),s);}
static float modRanged(float v,int range,bool lfoSource){ // v: LFO -1..1, envelope 0..1
    const float uni=lfoSource?.5f+.5f*v:v;
    return range==1?2*uni-1:range==2?1-uni:uni; // measured on Snap Heap
}
float modShape(int m,float t)const{ // t 0..1 across the display
    if(m<2){
        const auto& id=rack().lfo[m].id;
        const float at=2*t+e.p(id.phase)+.5f;const int cycle=int(std::floor(at));const float pos=at-float(cycle);
        static const float steps[]={.3f,-.7f,.8f,-.2f,.55f}; // stands in for the random shapes
        const float here=steps[cycle%5],next=steps[(cycle+1)%5];
        switch(hosttext::index(e.p(id.shape),6)){
            case 0:return std::sin(pos*MathConstants<float>::twoPi);
            case 1:return 1-std::abs(4*pos-2);
            case 2:return pos<.5f?1.f:-1.f;
            case 3:return 2*pos-1;
            case 4:return here+(next-here)*pos*pos*(3-2*pos);
            default:return here;
        }
    }
    const auto& id=rack().detector[m-2].id;
    auto width=[&](int k){return .04f+.22f*e.p(k);};
    const float at=width(id.attack),de=width(id.decay),re=width(id.release),su=e.p(id.sustain),hold=.95f-re;
    if(t<at)return t/at;
    if(t<at+de)return 1+(su-1)*(t-at)/de;
    return t<hold?su:jmax(0.f,su*(1-(t-hold)/re));
}
bool paintModulator(Graphics& g){
    if(!modulatorShown())return false;
    const int m=modulator(),range=int(e.p(modRangeId(m)));
    const float left=float(plot.getX()+44),right=float(plot.getRight()-48),mid=float(plot.getY()+113),half=70;
    const float depth=e.p(modDepthId(m))*(m<2?1.f:3.f);
    for(int i=-1;i<=1;i++){
        g.setColour(Colour(0xff2a343e));g.drawHorizontalLine(int(mid-half*i),left,right);
        text(g,i>0?"+100 %":i?"-100 %":"0 %",{plot.getX()+2,int(mid-half*i)-8,38,16},11,muted,Justification::centredRight);
    }
    text(g,pages[dev.page].toUpperCase()+"  OUTPUT",{plot.getX()+18,plot.getY()+8,140,19},13,fg,Justification::centredLeft,true);
    text(g,"DEPTH   "+display(modDepthId(m)),{plot.getX()+170,plot.getY()+8,150,19},13,accent);
    Path path;
    for(int i=0;i<=480;i++){
        const float t=i/480.f,y=mid-half*jlimit(-1.f,1.f,modRanged(modShape(m,t),range,m<2)*depth),x=left+(right-left)*t;
        if(i)path.lineTo(x,y);else path.startNewSubPath(x,y);
    }
    Path fill(path);fill.lineTo(right,mid);fill.lineTo(left,mid);fill.closeSubPath();
    g.setColour(accent.withAlpha(.12f));g.fillPath(fill);g.setColour(accent);g.strokePath(path,PathStrokeType(2.f));
    const float now=jlimit(-1.f,1.f,rack().sourceNow(9+m));
    g.setColour(tile);g.fillRect(right+16,mid-half,10.f,2*half);
    g.setColour(accent);g.fillRect(right+16,mid-half*jmax(0.f,now),10.f,jmax(1.f,half*std::abs(now)));
    static const char* ranges[]={"UNI","BI","INV"};
    for(int i=0;i<3;i++){
        g.setColour(i==range?accent:tile);g.fillRoundedRectangle(modRangeButton(i).toFloat(),4);
        text(g,ranges[i],modRangeButton(i),12,i==range?dark:muted,Justification::centred,true);
    }
    g.setColour(tile);g.fillRoundedRectangle(modTriggerButton().toFloat(),4);
    text(g,"TRIGGER   "+display(modTriggerId(m))+"   /   "+display(modThresholdId(m)),modTriggerButton(),12,fg,Justification::centred);
    return true;
}
#else
bool modDown(const MouseEvent&){return false;}
bool modDragTo(const MouseEvent&){return false;}
bool modUp(const MouseEvent&){return false;}
bool modDouble(const MouseEvent&){return false;}
bool modKey(const KeyPress&){return false;}
void paintModulation(Graphics&){}
void appendModulationMenu(PopupMenu&,int){}
bool handleModulationMenu(int,int){return false;}
bool modulatorDown(const MouseEvent&){return false;}
bool paintModulator(Graphics&){return false;}
#endif
// The calls Editor.h makes.
bool rackDown(const MouseEvent& ev){return isRack()&&(modulatorDown(ev)||laneStripDown(ev)||slotDown(ev)||modDown(ev));}
bool rackDrag(const MouseEvent& ev){return isRack()&&(slotDragTo(ev)||modDragTo(ev));}
bool rackUp(const MouseEvent& ev){return isRack()&&(slotUp(ev)||modUp(ev));}
void paintRack(Graphics& g){if(isRack()){paintSlots(g);paintModulation(g);}}
