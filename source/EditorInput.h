// Include inside pw::Panel. All mapping state belongs to the processor.
int pendingMidiControl=-1;
void appendMappingMenu(PopupMenu& menu,int k){
#if defined(PW_MAPPING_API) && PW_MAPPING_API
    const auto& c=e.controls[size_t(k)];
    if(c.bypass)return;
    menu.addSeparator();
    if((dev.id==5||dev.id==6||dev.id==9)&&c.hidden){
        const int currentSlot=dev.automationSlot(k);
        PopupMenu slots;
        for(int start=1;start<=64;start+=8){
            PopupMenu group;
            for(int i=start;i<start+8;++i){
                int other=-1;
                for(int j=0;j<int(e.controls.size());++j)
                    if(j!=k&&dev.automationSlot(j)==i){other=j;break;}
                S name="Slot "+S(i);
                if(other>=0)name+="  /  "+e.controls[size_t(other)].label;
                group.addItem(1000+i,name,other<0,i==currentSlot);
            }
            slots.addSubMenu("Slots "+S(start)+" - "+S(start+7),group);
        }
        menu.addSubMenu("Assign to automation slot",slots);
        if(currentSlot>0)menu.addItem(1000,"Clear automation slot "+S(currentSlot));
    }
    const auto cc=dev.midiCC(k);
    const bool listening=dev.learningControl()==k;
    menu.addItem(1101,listening?"Cancel MIDI learn":"Learn MIDI CC");
    if(cc>=0)menu.addItem(1102,"Clear MIDI CC "+S(cc));
#else
    ignoreUnused(menu,k);
#endif
}
bool handleMappingMenu(int k,int id){
#if defined(PW_MAPPING_API) && PW_MAPPING_API
    if(id>=1000&&id<=1064){
        if(dev.automationSlot(k)==id-1000)return true;
        auto before=dev.snapshot();
        if(dev.setAutomationSlot(k,id-1000)){
            record(before);
            hint=id==1000?S("Automation cleared"):"Assigned to slot "+S(id-1000);
        }else hint="Slot unavailable";
    }else if(id==1101){
        const bool cancel=dev.learningControl()==k;
        pendingMidiControl=cancel?-1:k;
        dev.learnMidi(pendingMidiControl);
        hint=cancel?S("MIDI learn canceled"):"Move a MIDI controller for "+e.controls[size_t(k)].label;
    }else if(id==1102){
        remember();if(dev.learningControl()==k){dev.learnMidi(-1);pendingMidiControl=-1;}dev.clearMidi(k);hint="MIDI binding cleared";
    }else return false;
    repaint();return true;
#else
    ignoreUnused(k,id);return false;
#endif
}

