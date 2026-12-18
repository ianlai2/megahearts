// Include inside pw::Panel (Editor.h). Divide and Relay: lane header buttons (M5)
// and the slot chain (M4). The chain needs the engine's slot list (PW_RACK_MODEL).
inline static const bool laneButtonsShown=(pwvis::laneButtons=true); // VisualRack.h leaves room for them
bool isRack()const{return dev.id==5||dev.id==9;}
Rack& rack()const{return static_cast<Rack&>(e);}
bool modulatorShown()const{
#if defined(PW_RACK_MODEL) && PW_RACK_MODEL
    return isRack()&&!spectrum&&(pages[dev.page].startsWith("LFO ")||pages[dev.page].startsWith("ENV "));
#else
    return false;
#endif
}
bool laneStripShown()const{return isRack()&&!spectrum&&!modulatorShown();}
// Enable, Mute and Solo on each lane header. Geometry follows the seven 100 px
// columns of the key strip in VisualRack.h.
Rectangle<int> laneColumn(int lane)const{return {plot.getX()+20+100*lane,plot.getY()+158,100,42};}
Rectangle<int> laneButton(int lane,int b)const{return {plot.getX()+57+100*lane+21*b,plot.getY()+162,19,15};}
int laneFlag(int lane,int b)const{auto& l=rack().lanes[lane];return b==0?l.status:b==1?l.muteId:l.soloId;}
void paintLaneStrip(Graphics& g){
    if(!laneStripShown())return;
    for(int n=0;n<7;n++)for(int b=0;b<3;b++){
        auto r=laneButton(n,b).toFloat();
        const bool on=e.p(laneFlag(n,b))>.5f;
        const Colour lit=b==0?accent:b==1?Colour(0xffff8f7a):Colour(0xffffd166);
        g.setColour(on?lit.withAlpha(b==0?.22f:1.f):tile);g.fillRoundedRectangle(r,3.5f);
        g.setColour(on?lit:muted.withAlpha(.55f));g.drawRoundedRectangle(r.reduced(.5f),3.5f,1.f);
        if(b==0){ // power mark
            auto c=r.getCentre();Path p;p.addCentredArc(c.x,c.y+.5f,3.7f,3.7f,0,.65f,5.63f,true);
            g.setColour(on?lit:muted);g.strokePath(p,PathStrokeType(1.3f));g.drawLine(c.x,c.y-4.3f,c.x,c.y-.2f,1.3f);
        }else text(g,b==1?"M":"S",laneButton(n,b),11,on?dark:muted,Justification::centred,true);
    }
}
int lanePage(int lane)const{return pages.indexOf(e.controls[size_t(rack().lanes[lane].gainId)].group);}
bool laneStripDown(const MouseEvent& ev){
    if(!laneStripShown()||ev.mods.isPopupMenu())return false;
    for(int n=0;n<7;n++){
        for(int b=0;b<3;b++)if(laneButton(n,b).expanded(1,2).contains(ev.getPosition())){
            const int k=laneFlag(n,b);const bool on=e.p(k)>.5f;
            remember();set(k,on?0.f:1.f);
            hint=e.controls[size_t(k)].group+"    /    "+(b==0?(on?"disabled":"enabled"):b==1?(on?"unmuted":"muted"):(on?"solo off":"solo on"));
            repaint();return true;
        }
        // The rest of the column opens the lane's page. Relay's link chips overlap its top edge.
        if(linkAt(ev.getPosition())<0&&laneColumn(n).contains(ev.getPosition())){choose(lanePage(n));return true;}
    }
    return false;
}
int laneDropAt(Point<int> p)const{
    if(laneStripShown())for(int n=0;n<7;n++)if(laneColumn(n).contains(p))return n;
    return -1;
}

#if defined(PW_RACK_MODEL) && PW_RACK_MODEL
// Slot chain on the lane pages: click empty space to add, drag a card to reorder or
// onto a lane header to move it there, Ctrl or Alt while dropping copies.
int slotSel[7]{};
int slotDrag=-1;
bool slotMoved=false;
Point<int> slotAt;
struct SlotClip{int type=0;float on=1,amount=50,color=50,mix=100;}slotClip;
int slotLane()const{
    if(isRack())for(int n=0;n<7;n++)if(lanePage(n)==dev.page)return n;
    return -1;
}
static constexpr int slotPitch=740/Rack::maxSlots;
Rectangle<int> slotCard(int i)const{return {194+slotPitch*i,363,slotPitch-4,50};}
Rectangle<int> slotArea()const{return {194,363,740,50};}
Rectangle<int> slotPower(int i)const{return slotCard(i).removeFromLeft(18).removeFromTop(18);}
Rectangle<int> slotClose(int i)const{return slotCard(i).removeFromRight(18).removeFromTop(18);}
S slotName(int lane,int i)const{
    const int k=rack().slotIds[lane][i].type;
    return e.controls[size_t(k)].options[int(e.p(k))];
}
// Controls on a lane page: the lane's own knobs, then those of the selected slot.
void rackPage(){
    const int lane=slotLane();
    if(lane<0)return;
    auto& r=rack();auto& l=r.lanes[lane];
    current={l.gainId,l.panId,l.mixId};
    if(r.bands&&lane>0&&lane<6)current.push_back(l.postId);
    const int n=r.slotCount(lane);
    slotSel[lane]=jlimit(0,jmax(0,n-1),slotSel[lane]);
    if(n>0){auto& s=r.slotIds[lane][slotSel[lane]];current.insert(current.end(),{s.amount,s.color,s.mix});}
}
bool rackCell(int slot,Rectangle<int>& out)const{
    if(slotLane()<0)return false;
    const int w=740/jmax(6,int(current.size()));
    out={194+slot*w,419,w-4,205};return true;
}
bool rackHidesGroup(const S& group)const{return isRack()&&(group=="Routes"||group.startsWith("Matrix "));}
// Keeps the page in step after undo, A/B, a loaded patch or a host recall.
void rackTick(){
    const int lane=slotLane();
    if(lane<0||slotDrag>=0||drag>=0||entry)return;
    auto before=current;rackPage();
    if(before!=current){hover=-1;repaint();}
}
int slotInsertAt(Point<int> p)const{
    return jlimit(0,rack().slotCount(slotLane()),(p.x-194+slotPitch/2)/slotPitch);
}
void slotSelect(int lane,int i){slotSel[lane]=i;choose(dev.page);}
void effectMenu(PopupMenu& menu,int lane){
    struct Set{const char* name;std::vector<int> items;};
    static const std::vector<Set> sets{
        {"Distortion",{1,2,3}},{"Filter and EQ",{4,5,6,7,8,9}},{"Dynamics",{10,11,12,23}},
        {"Movement and stereo",{13,14,15,16,17,18,25}},{"Delay",{19,20,21,22,26}},{"Phase",{24}}};
    auto& options=e.controls[size_t(rack().slotIds[lane][0].type)].options;
    for(auto& s:sets){PopupMenu sub;for(int i:s.items)if(i<options.size())sub.addItem(i,options[i]);menu.addSubMenu(s.name,sub);}
}
void slotPaste(int lane,int at){
    auto& s=rack().slotIds[lane][at];
    set(s.on,slotClip.on);set(s.amount,slotClip.amount);set(s.color,slotClip.color);set(s.mix,slotClip.mix);
}
void slotInsert(int lane,int at,Point<int> screen){
    if(rack().slotCount(lane)>=Rack::maxSlots){hint="This lane is full";repaint();return;}
    PopupMenu menu;menu.addSectionHeader("Add effect");effectMenu(menu,lane);
    if(slotClip.type){menu.addSeparator();menu.addItem(101,"Paste");}
    popup(menu,screen,[this,lane,at](int id){
        if(id<=0)return;
        remember();
        if(!rack().insertSlot(lane,at,id==101?slotClip.type:id)){hint="This lane is full";return;}
        if(id==101)slotPaste(lane,at);
        slotSelect(lane,at);
    });
}
void slotRemove(int lane,int i){
    remember();const S name=slotName(lane,i);
    if(rack().removeSlot(lane,i)){hint=name+" removed";if(slotSel[lane]>i)slotSel[lane]--;}
    choose(dev.page);
}
void slotMenu(int lane,int i,Point<int> screen){
    PopupMenu menu,change,move;menu.addSectionHeader(slotName(lane,i));
    const bool room=rack().slotCount(lane)<Rack::maxSlots;
    effectMenu(change,lane);menu.addSubMenu("Change effect",change);
    menu.addItem(102,"Copy");menu.addItem(101,"Paste after",slotClip.type!=0&&room);
    for(int n=0;n<7;n++)move.addItem(110+n,pages[lanePage(n)],n!=lane&&rack().slotCount(n)<Rack::maxSlots);
    menu.addSubMenu("Move to",move);
    menu.addItem(103,"Bypass",true,e.p(rack().slotIds[lane][i].on)<.5f);menu.addSeparator();menu.addItem(104,"Remove");
    popup(menu,screen,[this,lane,i](int id){
        if(i>=rack().slotCount(lane))return;
        auto& s=rack().slotIds[lane][i];
        if(id>=1&&id<100){remember();set(s.type,float(id));}
        else if(id==101&&slotClip.type){
            remember();
            if(rack().insertSlot(lane,i+1,slotClip.type)){slotPaste(lane,i+1);slotSelect(lane,i+1);}
        }else if(id==102){
            slotClip={int(e.p(s.type)),e.p(s.on),e.p(s.amount),e.p(s.color),e.p(s.mix)};hint=slotName(lane,i)+" copied";
        }else if(id==103){remember();set(s.on,e.p(s.on)>.5f?0.f:1.f);}
        else if(id==104)slotRemove(lane,i);
        else if(id>=110&&id<117)slotDrop(lane,i,id-110,rack().slotCount(id-110),false);
        repaint();
    });
}
void slotDrop(int lane,int from,int toLane,int to,bool copy){
    if(lane==toLane&&!copy&&(to==from||to==from+1))return;
    if((copy||lane!=toLane)&&rack().slotCount(toLane)>=Rack::maxSlots){hint=pages[lanePage(toLane)]+" is full";return;}
    const S name=slotName(lane,from);
    remember();
    if(!rack().moveSlot(lane,from,toLane,to,copy))return;
    slotSel[toLane]=lane==toLane&&!copy&&to>from?to-1:to;
    hint=name+(copy?" copied to ":" moved to ")+(lane==toLane?"slot "+S(slotSel[lane]+1):pages[lanePage(toLane)]);
    choose(dev.page);
}
bool slotDown(const MouseEvent& ev){
    const int lane=slotLane();auto p=ev.getPosition();
    if(lane<0||!slotArea().contains(p))return false;
    const int n=rack().slotCount(lane);
    // Alt widens the gaps between cards, so a click there inserts instead of selecting.
    if(!ev.mods.isPopupMenu())for(int i=0;i<=n;i++)
        if(std::abs(p.x-(192+i*slotPitch))<=(ev.mods.isAltDown()?22:2)){slotInsert(lane,i,ev.getScreenPosition());return true;}
    for(int i=0;i<n;i++)if(slotCard(i).contains(p)){
        if(ev.mods.isPopupMenu()){slotMenu(lane,i,ev.getScreenPosition());return true;}
        if(slotClose(i).contains(p)){slotRemove(lane,i);return true;}
        if(slotPower(i).contains(p)){const int k=rack().slotIds[lane][i].on;remember();set(k,e.p(k)>.5f?0.f:1.f);repaint();return true;}
        slotSelect(lane,i);slotDrag=i;slotMoved=false;slotAt=downAt=p;return true;
    }
    slotInsert(lane,n,ev.getScreenPosition());return true;
}
bool slotDragTo(const MouseEvent& ev){
    if(slotDrag<0)return false;
    slotAt=ev.getPosition();slotMoved|=slotAt.getDistanceFrom(downAt)>5;repaint();return true;
}
bool slotUp(const MouseEvent& ev){
    if(slotDrag<0)return false;
    const int from=slotDrag,lane=slotLane();slotDrag=-1;
    if(slotMoved&&lane>=0&&from<rack().slotCount(lane)){
        const bool copy=ev.mods.isCtrlDown()||ev.mods.isAltDown();
        const int to=laneDropAt(ev.getPosition());
        if(to>=0)slotDrop(lane,from,to,rack().slotCount(to),copy);
        else if(slotArea().expanded(0,14).contains(ev.getPosition()))slotDrop(lane,from,lane,slotInsertAt(ev.getPosition()),copy);
    }
    repaint();return true;
}
void paintSlots(Graphics& g){
    const int lane=slotLane();
    if(lane<0)return;
    const int n=rack().slotCount(lane);
    g.setColour(dark);g.fillRoundedRectangle(slotArea().withTrimmedRight(4).toFloat(),6);
    for(int i=0;i<n;i++){
        auto r=slotCard(i);const bool on=e.p(rack().slotIds[lane][i].on)>.5f,focus=i==slotSel[lane];
        g.setColour(focus?accent.withAlpha(.16f):tile);g.fillRoundedRectangle(r.toFloat(),6);
        if(focus){g.setColour(accent);g.drawRoundedRectangle(r.toFloat().reduced(.5f),6,1.2f);}
        auto power=slotPower(i).getCentre().toFloat();
        g.setColour(on?accent:muted.withAlpha(.5f));g.fillEllipse(power.x-3.f,power.y-3.f,6,6);
        auto x=slotClose(i).getCentre().toFloat();g.setColour(muted);
        g.drawLine(x.x-3,x.y-3,x.x+3,x.y+3,1.3f);g.drawLine(x.x-3,x.y+3,x.x+3,x.y-3,1.3f);
        text(g,slotName(lane,i),r.withTrimmedTop(17).reduced(3,3),14,on?fg:muted,Justification::centred,true);
    }
    if(n==0)text(g,"+   Click to add an effect",slotArea().withTrimmedLeft(16),14,muted);
    else if(n<Rack::maxSlots)text(g,"+",slotCard(n),20,muted,Justification::centred);
    if(slotDrag>=0&&slotDrag<n&&slotMoved){
        const int to=laneDropAt(slotAt);
        g.setColour(accent);
        if(to>=0)g.drawRoundedRectangle(laneColumn(to).toFloat().reduced(2.f),4,1.6f);
        else if(slotArea().expanded(0,14).contains(slotAt))g.fillRect(191+slotInsertAt(slotAt)*slotPitch,363,3,50);
        auto ghost=Rectangle<int>(slotAt.x-44,slotAt.y-13,88,26);
        g.setColour(tile.withAlpha(.92f));g.fillRoundedRectangle(ghost.toFloat(),5);
        text(g,slotName(lane,slotDrag),ghost,13,accent,Justification::centred,true);
    }
}
#else
void rackPage(){}
bool rackCell(int,Rectangle<int>&)const{return false;}
bool rackHidesGroup(const S&)const{return false;}
void rackTick(){}
bool slotDown(const MouseEvent&){return false;}
bool slotDragTo(const MouseEvent&){return false;}
bool slotUp(const MouseEvent&){return false;}
void paintSlots(Graphics&){}
#endif
