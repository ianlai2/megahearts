// Vertex filter list, included inside Panel (Editor.h). Opens over the control tiles on a
// right-click on a filter handle: one row per filter with an on/off switch, its shape,
// a knob for frequency, gain and Q, its slope and channel, and an x that removes it.
struct FilterList final : Component {
    Panel& panel;
    int scroll=0,dragging=-1;
    float startValue=0;
    static constexpr int rowHeight=46,header=34;
    struct Column { Equalizer::Field field; const char* title; int x,w; bool knob; };
    static const std::array<Column,7>& columns(){
        static const std::array<Column,7> c{{
            {Equalizer::Enabled,"",8,34,false},{Equalizer::Shape,"SHAPE",74,104,false},
            {Equalizer::Freq,"FREQUENCY",188,116,true},{Equalizer::Gain,"GAIN",308,108,true},{Equalizer::Q,"Q",420,90,true},
            {Equalizer::Slope,"SLOPE",514,96,false},{Equalizer::Channel,"CHANNEL",616,74,false}}};
        return c;
    }
    explicit FilterList(Panel& p):panel(p){setBounds(188,316,752,330);setOpaque(true);}
    ~FilterList()override{release();}
    std::vector<int> rows()const{
        std::vector<int> r;for(int j=0;j<Equalizer::bands;j++)if(panel.bandShown(j))r.push_back(j);
        return r;
    }
    int limit()const{return jmax(0,int(rows().size())*rowHeight-(getHeight()-header));}
    void open(int filter){
        const auto r=rows();
        const int at=int(std::find(r.begin(),r.end(),filter)-r.begin())*rowHeight,view=getHeight()-header;
        if(at<scroll)scroll=at;
        if(at+rowHeight>scroll+view)scroll=at+rowHeight-view;
        scroll=jlimit(0,limit(),scroll);setVisible(true);toFront(false);repaint();
    }
    Rectangle<int> row(int i)const{return {0,header+i*rowHeight-scroll,getWidth(),rowHeight};}
    Rectangle<int> cell(int i,const Column& c)const{return row(i).withX(c.x).withWidth(c.w).reduced(0,7);}
    Rectangle<int> remover(int i)const{return row(i).withX(getWidth()-48).withWidth(34).reduced(0,7);}
    Rectangle<int> closer()const{return {getWidth()-58,4,50,26};}
    // Where a value is typed, in panel coordinates. Empty when the control is not on show.
    Rectangle<int> entryBounds(int k)const{
        const auto r=rows();
        for(int i=0;i<int(r.size());i++)for(auto& c:columns())if(c.knob&&panel.field(r[size_t(i)],c.field)==k)
            if(auto box=cell(i,c);box.getY()>=header&&box.getBottom()<=getHeight())return box.withTrimmedLeft(32).translated(getX(),getY());
        return {};
    }
    void paint(Graphics& g)override{
        g.fillAll(Colour(0xff161b21));
        scroll=jlimit(0,limit(),scroll);
        const auto r=rows();
        for(int i=0;i<int(r.size());i++){
            const int j=r[size_t(i)];const auto line=row(i);
            if(line.getBottom()<=header||line.getY()>=getHeight())continue;
            const bool on=panel.e.p(panel.field(j,Equalizer::Enabled))>.5f;
            g.setColour(panel.selected(j)?Colour(0xff2b333d):panel.tile);g.fillRoundedRectangle(line.reduced(2,2).toFloat(),6);
            const Colour ink=on?panel.accent:panel.muted;
            panel.text(g,S(j+1),{44,line.getY(),26,line.getHeight()},14,on?panel.fg:panel.muted,Justification::centred,true);
            for(auto& c:columns()){
                const auto box=cell(i,c);const int k=panel.field(j,c.field);
                if(c.field==Equalizer::Enabled){
                    const auto o=box.withSizeKeepingCentre(16,16).toFloat();
                    g.setColour(ink);g.drawEllipse(o,1.8f);if(on)g.fillEllipse(o.reduced(4.5f));
                }else if(c.knob){
                    auto& control=panel.e.controls[size_t(k)];
                    const float a=-2.42f,b=2.42f,t=a+(b-a)*control.parameter->getValue(),radius=12;
                    const float x=float(box.getX()+16),y=float(box.getCentreY()+1);
                    auto arc=[&](float from,float to,Colour col){
                        Path p;p.addCentredArc(x,y,radius,radius,0,from,to,true);g.setColour(col);
                        g.strokePath(p,PathStrokeType(2.6f,PathStrokeType::curved,PathStrokeType::rounded));
                    };
                    arc(a,b,Colour(0xff3d4650));
                    arc(control.lo<0?a+(b-a)*control.parameter->convertTo0to1(0):a,t,ink);
                    g.setColour(ink);g.drawLine(x+std::sin(t)*4,y-std::cos(t)*4,x+std::sin(t)*(radius-3),y-std::cos(t)*(radius-3),2.f);
                    panel.text(g,panel.display(k),box.withTrimmedLeft(34),14,on?panel.fg:panel.muted);
                }else{
                    g.setColour(panel.dark);g.fillRoundedRectangle(box.toFloat(),5);
                    panel.text(g,panel.display(k),box.reduced(5,0),13,ink,Justification::centred);
                }
            }
            const auto x=remover(i).withSizeKeepingCentre(10,10).toFloat();
            g.setColour(panel.fg);g.drawLine({x.getTopLeft(),x.getBottomRight()},1.8f);g.drawLine({x.getTopRight(),x.getBottomLeft()},1.8f);
        }
        g.setColour(Colour(0xff161b21));g.fillRect(0,0,getWidth(),header);
        panel.text(g,"#",{44,0,26,header},12,panel.muted,Justification::centred);
        for(auto& c:columns())panel.text(g,c.title,{c.x+(c.knob?34:5),0,c.w,header},12,panel.muted);
        g.setColour(panel.tile);g.fillRoundedRectangle(closer().toFloat(),5);
        panel.text(g,"Close",closer(),13,panel.fg,Justification::centred);
        if(const int hidden=limit();hidden>0){
            const float view=float(getHeight()-header),all=view+float(hidden);
            g.setColour(panel.accent.withAlpha(.6f));
            g.fillRoundedRectangle(float(getWidth()-5),header+view*float(scroll)/all,4.f,view*view/all,2.f);
        }
    }
    const Column* columnAt(int i,Point<int> p)const{
        for(auto& c:columns())if(cell(i,c).contains(p))return &c;
        return nullptr;
    }
    void release(){
        if(dragging>=0)panel.e.controls[size_t(dragging)].parameter->endChangeGesture();
        dragging=-1;
    }
    void mouseDown(const MouseEvent& ev)override{
        release();panel.closeEntry();panel.grabKeyboardFocus();
        const auto p=ev.getPosition();
        if(p.y<header){if(closer().contains(p))setVisible(false);return;}
        const auto r=rows();const int i=(p.y-header+scroll)/rowHeight;
        if(i<0||i>=int(r.size()))return;
        const int j=r[size_t(i)];
        if(remover(i).contains(p)){
            if(ev.mods.isPopupMenu())return;
            panel.remember();panel.set(panel.field(j,Equalizer::Shape),0);panel.sel.clear();
            panel.hint="Filter "+S(j+1)+" removed";
            if(rows().empty())setVisible(false);
            panel.repaint();return;
        }
        panel.sel={j};panel.choose(1+j);
        if(auto* c=columnAt(i,p)){
            const int k=panel.field(j,c->field);
            if(ev.mods.isPopupMenu()){if(c->field!=Equalizer::Shape)panel.controlMenu(k,ev.getScreenPosition(),c->knob);}
            else if(c->field==Equalizer::Enabled){panel.remember();panel.set(k,panel.e.p(k)>.5f?0.f:1.f);}
            else if(c->knob){
                panel.remember();dragging=k;startValue=panel.e.controls[size_t(k)].parameter->getValue();
                panel.e.controls[size_t(k)].parameter->beginChangeGesture();
            }else{
                // "Off" removes a filter, which the x does: leave it out of the shapes.
                PopupMenu menu;auto& names=panel.items(k);
                for(int n=c->field==Equalizer::Shape?1:0;n<names.size();n++)menu.addItem(n+1,names[n],true,n==panel.itemIndex(k));
                panel.popup(menu,ev.getScreenPosition(),[&owner=panel,k](int id){if(id>0){owner.remember();owner.setItem(k,id-1);owner.repaint();}});
            }
        }
        panel.repaint();
    }
    void mouseDrag(const MouseEvent& ev)override{
        if(dragging<0)return;
        panel.e.controls[size_t(dragging)].parameter->setValueNotifyingHost(jlimit(0.f,1.f,startValue-float(ev.getDistanceFromDragStartY())/(ev.mods.isShiftDown()?2000.f:180.f)));
        panel.repaint();
    }
    void mouseUp(const MouseEvent&)override{release();}
    void mouseDoubleClick(const MouseEvent& ev)override{
        const auto p=ev.getPosition();const auto r=rows();const int i=(p.y-header+scroll)/rowHeight;
        if(p.y<header||i>=int(r.size()))return;
        if(auto* c=columnAt(i,p);c&&c->knob){
            release();const int k=panel.field(r[size_t(i)],c->field);
            panel.remember();panel.set(k,panel.e.controls[size_t(k)].initial);panel.repaint();
        }
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& wheel)override{
        scroll=jlimit(0,limit(),scroll-int(std::lround(wheel.deltaY*3*rowHeight)));repaint();
    }
};
std::unique_ptr<FilterList> filterList;
void openFilters(int j){
    if(!filterList){filterList=std::make_unique<FilterList>(*this);addChildComponent(*filterList);}
    filterList->open(j);
}
