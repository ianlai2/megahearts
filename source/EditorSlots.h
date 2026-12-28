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
Rectangle<int> laneButton(int lane,int b)const{return {plot.getX()+57+100*lane+21*b,plot.getY()+164,19,15};}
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
// onto a lane header to move it there, Ctrl or Alt while dropping copies. Shift-click
// marks a run of slots; a right-click on it makes a group, which has a header of its own
// to rename, fold, move, copy or remove it. A folded group takes the width of one card.
int slotSel[7]{};
int slotDrag=-1,groupDrag=-1,slotMark=-1;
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
static Rectangle<int> slotPower(Rectangle<int> card){return card.removeFromLeft(18).removeFromTop(18);}
static Rectangle<int> slotClose(Rectangle<int> card){return card.removeFromRight(18).removeFromTop(18);}
// What the chain shows from left to right: one column per slot, or per folded group.
struct SlotColumn{int slot,count,group;bool folded;};
std::vector<SlotColumn> slotColumns(int lane)const{
    std::vector<SlotColumn> out;const auto groups=rack().groups(lane);
    for(int i=0;i<rack().slotCount(lane);){
        int g=-1;
        for(int j=0;j<int(groups.size());j++)if(i>=groups[size_t(j)].first&&i<groups[size_t(j)].first+groups[size_t(j)].count)g=j;
        const bool folded=g>=0&&groups[size_t(g)].minimised;
        const int n=folded?groups[size_t(g)].count:1;
        out.push_back({i,n,g,folded});i+=n;
    }
    return out;
}
// Cards of an open group leave room for its header.
Rectangle<int> columnCard(int c,const SlotColumn& s)const{return s.group>=0&&!s.folded?slotCard(c).withTrimmedTop(15):slotCard(c);}
Rectangle<int> groupBox(int lane,int group)const{
    const auto cols=slotColumns(lane);Rectangle<int> box;
    for(int c=0;c<int(cols.size());c++)if(cols[size_t(c)].group==group)
        box=box.isEmpty()?slotCard(c):box.getUnion(slotCard(c));
    const auto groups=rack().groups(lane);
    return group<int(groups.size())&&groups[size_t(group)].minimised?box:box.withHeight(14);
}
static Rectangle<int> groupFold(Rectangle<int> box){return box.removeFromLeft(18).removeFromTop(jmin(18,box.getHeight()));}
static Rectangle<int> groupClose(Rectangle<int> box){return box.removeFromRight(18).removeFromTop(jmin(18,box.getHeight()));}
int groupAtPoint(int lane,Point<int> p)const{
    for(int g=0;g<int(rack().groups(lane).size());g++)if(groupBox(lane,g).contains(p))return g;
    return -1;
}
static S groupTitle(const Rack::SlotGroup& g){return g.name.isEmpty()?S("Group"):g.name;}
S slotName(int lane,int i)const{
    const int k=rack().slotIds[lane][i].type;
    return e.controls[size_t(k)].options[int(e.p(k))];
}
// Controls on a lane page: the lane's own knobs, then those of the selected slot.
void rackPage(){
    const int lane=slotLane();
    if(groupEntry&&lane!=groupEntryLane)closeGroupEntry(false);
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
    if(lane<0||slotDrag>=0||groupDrag>=0||drag>=0||entry)return;
    auto before=current;rackPage();
    if(before!=current){hover=-1;repaint();}
}
int slotInsertAt(Point<int> p)const{
    const auto cols=slotColumns(slotLane());
    const int c=jlimit(0,int(cols.size()),(p.x-194+slotPitch/2)/slotPitch);
    return c<int(cols.size())?cols[size_t(c)].slot:rack().slotCount(slotLane());
}
void slotSelect(int lane,int i){slotSel[lane]=i;slotMark=-1;choose(dev.page);}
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
    const auto run=slotRun(lane,i);const int group=rack().groupAt(lane,i);
    PopupMenu menu,change,move;menu.addSectionHeader(slotName(lane,i));
    const bool room=rack().slotCount(lane)<Rack::maxSlots;
    effectMenu(change,lane);menu.addSubMenu("Change effect",change);
    menu.addItem(102,"Copy");menu.addItem(101,"Paste after",slotClip.type!=0&&room);
    for(int n=0;n<7;n++)move.addItem(110+n,pages[lanePage(n)],n!=lane&&rack().slotCount(n)<Rack::maxSlots);
    menu.addSubMenu("Move to",move);
    menu.addItem(103,"Bypass",true,e.p(rack().slotIds[lane][i].on)<.5f);
    if(group>=0)menu.addItem(106,"Take out of group");
    else{
        bool free=true;for(int s=run.getStart();s<run.getEnd();s++)free&=rack().groupAt(lane,s)<0;
        menu.addItem(105,run.getLength()>1?"Group "+S(run.getLength())+" effects":S("Group"),free);
    }
    menu.addSeparator();menu.addItem(104,"Remove");
    popup(menu,screen,[this,lane,i,run,group](int id){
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
        else if(id==105){
            remember();
            if(rack().makeGroup(lane,run.getStart(),run.getLength(),"Group")){slotMark=-1;beginGroupEntry(lane,rack().groupAt(lane,i));}
        }else if(id==106&&group>=0)groupTakeOut(lane,i);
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
// The slots a right-click on slot i stands for: the marked run when i is inside it.
Range<int> slotRun(int lane,int i)const{
    if(slotMark<0||slotMark>=rack().slotCount(lane))return {i,i+1};
    const Range<int> run(jmin(slotMark,slotSel[lane]),jmax(slotMark,slotSel[lane])+1);
    return run.contains(i)?run:Range<int>(i,i+1);
}
// The engine groups only free slots, so a change of size makes the group again.
void groupResize(int lane,int group,int first,int count){
    const auto g=rack().groups(lane)[size_t(group)];
    rack().ungroup(lane,group);
    if(count>0&&rack().makeGroup(lane,first,count,g.name)&&g.minimised)rack().minimiseGroup(lane,rack().groupAt(lane,first),true);
}
void groupTakeOut(int lane,int i){
    const int group=rack().groupAt(lane,i);if(group<0)return;
    const auto g=rack().groups(lane)[size_t(group)];const int last=g.first+g.count-1;
    remember();
    if(i!=g.first&&i!=last){rack().moveSlot(lane,i,lane,last+1,false);i=last;}
    groupResize(lane,group,i==g.first?g.first+1:g.first,g.count-1);
    hint=slotName(lane,i)+" taken out of "+groupTitle(g);slotSelect(lane,i);
}
std::unique_ptr<TextEditor> groupEntry;
int groupEntryLane=-1,groupEntryId=0;
void beginGroupEntry(int lane,int group){
    closeGroupEntry(false);
    if(group<0)return;
    const auto g=rack().groups(lane)[size_t(group)];auto box=groupBox(lane,group);
    groupEntryLane=lane;groupEntryId=g.id;
    groupEntry=std::make_unique<TextEditor>();
    groupEntry->setBounds(box.withHeight(24).withWidth(jlimit(88,180,box.getWidth())).constrainedWithin(slotArea()));
    groupEntry->setInputRestrictions(32);groupEntry->setJustification(Justification::centredLeft);
    groupEntry->setFont(Font(FontOptions(14.f)));
    groupEntry->setColour(TextEditor::backgroundColourId,dark);groupEntry->setColour(TextEditor::textColourId,fg);
    groupEntry->setColour(TextEditor::outlineColourId,accent);groupEntry->setColour(TextEditor::focusedOutlineColourId,accent);
    groupEntry->setText(groupTitle(g),false);groupEntry->selectAll();
    groupEntry->onReturnKey=[this]{closeGroupEntry(true);};
    groupEntry->onEscapeKey=[this]{closeGroupEntry(false);};
    groupEntry->onFocusLost=[this]{closeGroupEntry(true);};
    addAndMakeVisible(*groupEntry);groupEntry->grabKeyboardFocus();
}
void closeGroupEntry(bool keep){
    if(!groupEntry)return;
    auto old=std::move(groupEntry);old->onFocusLost=nullptr;
    const auto groups=rack().groups(groupEntryLane);const S name=old->getText().trim();
    if(keep&&name.isNotEmpty())for(int g=0;g<int(groups.size());g++)if(groups[size_t(g)].id==groupEntryId&&groups[size_t(g)].name!=name){
        remember();rack().renameGroup(groupEntryLane,g,name);hint="Group renamed to "+name;
    }
    removeChildComponent(old.get());
    MessageManager::callAsync([o=std::shared_ptr<TextEditor>(old.release())]{});
    repaint();
}
void groupMenu(int lane,int group,Point<int> screen){
    const auto g=rack().groups(lane)[size_t(group)];
    const int n=rack().slotCount(lane),end=g.first+g.count;
    PopupMenu menu,move,copy;menu.addSectionHeader(groupTitle(g));
    menu.addItem(1,"Rename...");menu.addItem(2,"Minimise",true,g.minimised);
    menu.addItem(3,"Duplicate",n+g.count<=Rack::maxSlots);
    for(int l=0;l<7;l++){
        const bool room=l!=lane&&rack().slotCount(l)+g.count<=Rack::maxSlots;
        move.addItem(10+l,pages[lanePage(l)],room);copy.addItem(20+l,pages[lanePage(l)],room);
    }
    menu.addSubMenu("Move to",move);menu.addSubMenu("Copy to",copy);
    menu.addItem(4,"Add the next effect",end<n&&rack().groupAt(lane,end)<0);
    menu.addSeparator();menu.addItem(5,"Ungroup");menu.addItem(6,"Remove group and effects");
    popup(menu,screen,[this,lane,group,g,end](int id){
        if(id<=0||group>=int(rack().groups(lane).size()))return;
        if(id==1)beginGroupEntry(lane,group);
        else if(id==2)groupToggle(lane,group);
        else if(id==3)groupDrop(lane,group,lane,end,true);
        else if(id==4){remember();groupResize(lane,group,g.first,g.count+1);}
        else if(id==5){remember();rack().ungroup(lane,group);hint=groupTitle(g)+" ungrouped";}
        else if(id==6)groupRemove(lane,group);
        else if(id>=10&&id<27)groupDrop(lane,group,id%10,rack().slotCount(id%10),id>=20);
        repaint();
    });
}
void groupToggle(int lane,int group){remember();rack().minimiseGroup(lane,group,!rack().groups(lane)[size_t(group)].minimised);repaint();}
void groupRemove(int lane,int group){
    remember();const auto g=rack().groups(lane)[size_t(group)];
    if(rack().removeGroup(lane,group)){hint=groupTitle(g)+" removed";if(slotSel[lane]>=g.first)slotSel[lane]=jmax(g.first,slotSel[lane]-g.count);}
    slotMark=-1;choose(dev.page);
}
void groupDrop(int lane,int group,int toLane,int to,bool copy){
    const auto g=rack().groups(lane)[size_t(group)];
    if(lane==toLane&&!copy&&to>=g.first&&to<=g.first+g.count)return;
    if((copy||lane!=toLane)&&rack().slotCount(toLane)+g.count>Rack::maxSlots){hint="Not enough room in "+pages[lanePage(toLane)];return;}
    const int at=rack().groupAt(toLane,to);
    if(to>0&&at>=0&&at==rack().groupAt(toLane,to-1)){hint="A group cannot go inside a group";return;}
    remember();
    if(!rack().moveGroup(lane,group,toLane,to,copy))return;
    slotSel[toLane]=lane==toLane&&!copy&&to>g.first?to-g.count:to;slotMark=-1;
    hint=groupTitle(g)+(copy?" copied":" moved")+(lane==toLane?S():" to "+pages[lanePage(toLane)]);
    choose(dev.page);
}
bool groupDown(int lane,const MouseEvent& ev){
    const auto p=ev.getPosition();const int g=groupAtPoint(lane,p);
    if(g<0)return false;
    const auto box=groupBox(lane,g);
    if(ev.mods.isPopupMenu())groupMenu(lane,g,ev.getScreenPosition());
    else if(groupFold(box).contains(p))groupToggle(lane,g);
    else if(groupClose(box).contains(p))groupRemove(lane,g);
    else{slotSelect(lane,rack().groups(lane)[size_t(g)].first);groupDrag=g;slotMoved=false;slotAt=downAt=p;}
    return true;
}
bool slotDouble(const MouseEvent& ev){
    const int lane=slotLane();if(lane<0)return false;
    const int g=groupAtPoint(lane,ev.getPosition());if(g<0)return false;
    const auto box=groupBox(lane,g);
    if(!groupFold(box).contains(ev.getPosition())&&!groupClose(box).contains(ev.getPosition()))beginGroupEntry(lane,g);
    return true;
}
bool slotDown(const MouseEvent& ev){
    if(groupEntry)closeGroupEntry(true);
    const int lane=slotLane();auto p=ev.getPosition();
    if(lane<0||!slotArea().contains(p))return false;
    const auto cols=slotColumns(lane);const int n=rack().slotCount(lane),shown=int(cols.size());
    if(!ev.mods.isAltDown()&&groupDown(lane,ev))return true;
    // Alt widens the gaps between cards, so a click there inserts instead of selecting.
    if(!ev.mods.isPopupMenu())for(int c=0;c<=shown;c++)
        if(std::abs(p.x-(192+c*slotPitch))<=(ev.mods.isAltDown()?22:2)){slotInsert(lane,c<shown?cols[size_t(c)].slot:n,ev.getScreenPosition());return true;}
    for(int c=0;c<shown;c++)if(slotCard(c).contains(p)){
        if(cols[size_t(c)].folded)return groupDown(lane,ev);
        const int i=cols[size_t(c)].slot;const auto card=columnCard(c,cols[size_t(c)]);
        if(ev.mods.isPopupMenu()){slotMenu(lane,i,ev.getScreenPosition());return true;}
        if(slotClose(card).contains(p)){slotRemove(lane,i);return true;}
        if(slotPower(card).contains(p)){const int k=rack().slotIds[lane][i].on;remember();set(k,e.p(k)>.5f?0.f:1.f);repaint();return true;}
        if(ev.mods.isShiftDown()){const int from=slotMark>=0?slotMark:slotSel[lane];slotSelect(lane,i);slotMark=from;return true;}
        slotSelect(lane,i);slotDrag=i;slotMoved=false;slotAt=downAt=p;return true;
    }
    slotInsert(lane,n,ev.getScreenPosition());return true;
}
bool slotDragTo(const MouseEvent& ev){
    if(slotDrag<0&&groupDrag<0)return false;
    slotAt=ev.getPosition();slotMoved|=slotAt.getDistanceFrom(downAt)>5;repaint();return true;
}
bool slotUp(const MouseEvent& ev){
    if(groupDrag>=0){
        const int group=groupDrag,lane=slotLane();groupDrag=-1;
        if(slotMoved&&lane>=0&&group<int(rack().groups(lane).size())){
            const bool copy=ev.mods.isCtrlDown()||ev.mods.isAltDown();
            const int to=laneDropAt(ev.getPosition());
            if(to>=0)groupDrop(lane,group,to,rack().slotCount(to),copy);
            else if(slotArea().expanded(0,14).contains(ev.getPosition()))groupDrop(lane,group,lane,slotInsertAt(ev.getPosition()),copy);
        }
        repaint();return true;
    }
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
    const auto cols=slotColumns(lane);const int shown=int(cols.size());const auto run=slotRun(lane,slotSel[lane]);
    auto cross=[&](Rectangle<int> r){
        auto x=r.getCentre().toFloat();g.setColour(muted);
        g.drawLine(x.x-3,x.y-3,x.x+3,x.y+3,1.3f);g.drawLine(x.x-3,x.y+3,x.x+3,x.y-3,1.3f);
    };
    auto arrow=[&](Rectangle<int> r,bool folded){
        auto c=r.getCentre().toFloat();Path p;
        if(folded)p.addTriangle(c.x-2.5f,c.y-4,c.x-2.5f,c.y+4,c.x+3,c.y);else p.addTriangle(c.x-4,c.y-2.5f,c.x+4,c.y-2.5f,c.x,c.y+3);
        g.setColour(accent);g.fillPath(p);
    };
    for(int c=0;c<shown;c++){
        const auto& col=cols[size_t(c)];if(col.folded)continue;
        const int i=col.slot;
        auto r=columnCard(c,col);const bool on=e.p(rack().slotIds[lane][i].on)>.5f,focus=i==slotSel[lane]||run.contains(i);
        g.setColour(focus?accent.withAlpha(.16f):tile);g.fillRoundedRectangle(r.toFloat(),6);
        if(focus){g.setColour(accent.withAlpha(i==slotSel[lane]?1.f:.5f));g.drawRoundedRectangle(r.toFloat().reduced(.5f),6,1.2f);}
        auto power=slotPower(r).getCentre().toFloat();
        g.setColour(on?accent:muted.withAlpha(.5f));g.fillEllipse(power.x-3.f,power.y-3.f,6,6);
        cross(slotClose(r));
        text(g,slotName(lane,i),r.withTrimmedTop(r.getHeight()<50?15:17).reduced(3,r.getHeight()<50?1:3),14,on?fg:muted,Justification::centred,true);
    }
    const auto groups=rack().groups(lane);
    for(int j=0;j<int(groups.size());j++){
        const auto& group=groups[size_t(j)];const auto box=groupBox(lane,j);
        const bool focus=group.minimised&&slotSel[lane]>=group.first&&slotSel[lane]<group.first+group.count;
        g.setColour(accent.withAlpha(focus?.3f:.2f));g.fillRoundedRectangle(box.toFloat(),group.minimised?6.f:3.f);
        if(focus){g.setColour(accent);g.drawRoundedRectangle(box.toFloat().reduced(.5f),6,1.2f);}
        arrow(groupFold(box),group.minimised);cross(groupClose(box));
        if(group.minimised){
            text(g,groupTitle(group),box.withTrimmedTop(16).withHeight(17).reduced(4,0),13,fg,Justification::centred,true);
            text(g,S(group.count)+(group.count==1?" effect":" effects"),box.withTrimmedTop(32).withHeight(15),11,muted,Justification::centred);
        }else text(g,groupTitle(group),box.reduced(19,0),11,fg,Justification::centredLeft,true);
    }
    if(n==0)text(g,"+   Click to add an effect",slotArea().withTrimmedLeft(16),14,muted);
    else if(n<Rack::maxSlots)text(g,"+",slotCard(shown),20,muted,Justification::centred);
    const bool dragGroup=groupDrag>=0&&groupDrag<int(groups.size());
    if(slotMoved&&(dragGroup||(slotDrag>=0&&slotDrag<n))){
        const int to=laneDropAt(slotAt);
        g.setColour(accent);
        if(to>=0)g.drawRoundedRectangle(laneColumn(to).toFloat().reduced(2.f),4,1.6f);
        else if(slotArea().expanded(0,14).contains(slotAt))g.fillRect(191+jlimit(0,shown,(slotAt.x-194+slotPitch/2)/slotPitch)*slotPitch,363,3,50);
        auto ghost=Rectangle<int>(slotAt.x-44,slotAt.y-13,88,26);
        g.setColour(tile.withAlpha(.92f));g.fillRoundedRectangle(ghost.toFloat(),5);
        text(g,dragGroup?groupTitle(groups[size_t(groupDrag)]):slotName(lane,slotDrag),ghost,13,accent,Justification::centred,true);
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
