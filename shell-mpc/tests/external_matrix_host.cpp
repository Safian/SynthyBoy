// SynthyBoy - external matrix protocol and runtime tests, local mock only.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "external_matrix.h"
#include "clip_bridge.h"
#include "local_mod_bus.h"
#include <cstdio>
#include <thread>
#include <cstdlib>
using namespace synthyboy_mpc;
// Mirror the shell's display-thread transaction: arm the current batch, then
// acknowledge only after the committed content is available to the poller.
static void commitArms(ExternalMatrixBridge& bridge)
{
    const auto edits=bridge.pendingEdits(0);
    for(const auto& edit:edits)bridge.arm(edit);
    bridge.acknowledgeEdits(edits,0);
}
int main()
{
    int failures=0;auto check=[&](bool yes,const char* msg){std::printf("%s %s\n",yes?"PASS":"FAIL",msg);failures+=!yes;};
    check(bridgeProject("OK version=0.5 ready=1 project=7\n")==7,"project epoch parsed");
    check(bridgeProject("OK ready=0 project=7\n")==-1,"unready rejected");
    check(bridgeField("OK name=\"value=evil project=8\" project=7","project")=="7","quoted names do not spoof fields");
    const auto entries=bridgeEntries("PARAM index=4 name=\"Cutoff\" display=\"50\" automatable=1\nPARAM index=6 name=\"Meter\" automatable=0\nEND count=2\n",false,true);
    check(entries.size()==1&&entries[0].id==4,"only automatable parameters");
    check(bridgeEntries("PARAM index=4 name=\"Cutoff\" automatable=1\nEND count=2\n",false,true).empty(),"truncated external catalog rejected");
    check(std::fabs(externalDepth(0,true,true,0.5f,0.5f)-0.5f)<1e-6f,"bipolar center");
    check(std::fabs(externalDepth(1,false,false,-0.25f,0.5f)-0.25f)<1e-6f,"negative amount");
    check(std::fabs(externalAux(0.25f,0,true,2)-1.5f)<1e-6f,"aux inversion and scaling");
    check(externalShape(0.5f,5)>0.5f,"route curve reshapes source");
    check(std::fabs(externalSlew(0,1,1000,0,1)-0.9f)<1e-5f&&externalSlew(1,0,1000,0,0.1f)==0,"rise/fall control-rate slew");
    check(externalDelayOpen(-1,0,0,false,120)&&!externalDelayOpen(-1,30,0,false,120)&&!externalDelayOpen(0.01f,30,0,false,120)&&externalDelayOpen(0.05f,30,0,false,120),"note-relative millisecond delay");
    check(!externalDelayOpen(0.2f,0,1,true,120)&&externalDelayOpen(0.51f,0,1,true,120),"beat-relative delay");
    check(externalMayFeedProducer("plugin","Safian - SynthyBoy")&&!externalMayFeedProducer("plugin","Test FX"),"unidentified source cannot own a possible feedback edge");
    std::string path="mock";
    std::atomic<int> project{7},writes{0},clipWrites{0};std::atomic<float> latest{0};
    std::atomic<bool> changedParameter{false};
    BridgeRpc rpc=[&](const std::string&,const std::string& cmd,bool){std::string reply="ERR\n";
        if(cmd=="hello\n")reply="OK ready=1 project="+std::to_string(project.load())+"\n";
        else if(cmd=="HELLO\n")reply="OK proto=2 ready=1 caps=native_clips_rw,tracks,epoch epoch="+std::to_string(project.load())+" rev=11 sel_col=1 sel_row=0\n";
        else if(cmd=="LIST\n")reply="CLIP col=1 row=0 notes="+std::to_string(2+clipWrites.load())+" len=960\nEND count=1\n";
        else if(cmd=="READ 1 0\n")
        {reply="NOTE tick=0 note=60 vel=64 len=480 prob=100\nNOTE tick=240 note=65 vel=127 len=480 prob=100\n";for(int i=0;i<clipWrites.load();++i)reply+="NOTE tick=0 note=60 vel=127 len=240 prob=100\n";reply+="END count="+std::to_string(2+clipWrites.load())+"\n";}
        else if(cmd=="tracks\n")reply="TRACK n=2 type=plugin plugin=\"Test FX\"\nTRACK n=3 type=plugin plugin=\"SynthyBoy\"\nEND count=2\n";
        else if(cmd=="params 2 plug\n")reply=std::string("PARAM index=4 name=\"")+(changedParameter?"Resonance":"Cutoff")+"\" automatable=1\nEND count=1\n";
        else if(cmd=="WRITE_BATCH 1 0 1 if_epoch=8\n60 0 127 240 100\n"){++clipWrites;reply="OK written=1\n";}
        else if(cmd=="get 2 plug 4\n")reply="OK value=0.25 display=25\n";
        else if(cmd.compare(0,13,"set 2 plug 4 ")==0){latest.store(std::stof(cmd.substr(13)));++writes;reply="OK\n";}
        return reply;
    };
    auto cat=discoverBridge(path,0,"",nullptr,0,rpc);check(cat.ready&&cat.project==7&&cat.entries.size()==1,"mock track catalog");
    auto pars=discoverBridge(path,2,"plug",nullptr,0,rpc);check(pars.ready&&pars.entries.size()==1&&pars.entries[0].name=="Cutoff","parameter catalog");
    {
        ExternalMatrixBridge bridge(path,rpc);synthyboy::StateContent content;content.externalTargets.push_back({0,2,4,"plug","Test FX","Cutoff"});
        const auto read=[](int,float& value,bool& sb,float& amount,bool& rb){value=0.5f;sb=false;amount=0.5f;rb=false;return true;};
        bridge.edit({content.externalTargets[0],7,0}); commitArms(bridge);
        for(int i=0;i<150&&writes.load()==0;++i){bridge.poll(0,&content,read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(writes.load()==1&&std::fabs(latest.load()-0.5f)<1e-6f,"armed source maps to target baseline and amount");
        for (int i = 0; i < 50 && !bridge.modActive (0); ++i)
        {
            bridge.poll (0, &content, read);
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        check (bridge.modActive (0), "the external dot follows the accepted route contribution");
        bridge.invalidate();
        check (!bridge.modActive (0), "invalidation clears accepted external modulation");
        // Arm a second route after the first write: both must share the original base.
        content.externalTargets.push_back({1,2,4,"plug","Test FX","Cutoff"});
        bridge.edit({content.externalTargets[1],7,0});commitArms(bridge);
        for(int i=0;i<100&&std::fabs(latest.load()-0.75f)>1e-6f;++i){bridge.poll(0,&content,read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(bridge.armed(0)&&bridge.armed(1)&&std::fabs(latest.load()-0.75f)<1e-6f,"multiple sources sum around shared baseline");
        {
            ExternalMatrixBridge other(path,rpc);synthyboy::StateContent otherState;otherState.externalTargets.push_back(content.externalTargets[0]);
            other.edit({otherState.externalTargets[0],7,0});commitArms(other);
            const int beforeOther=writes.load();
            for(int i=0;i<30;++i){other.poll(0,&otherState,read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
            check(!other.armed(0)&&writes.load()==beforeOther,"conflicting instance cannot acquire destination");
        }
        const auto cancelled = [] (int slot, float& value, bool& sb, float& amount, bool& rb)
        {
            value = 0.5f;
            sb = rb = false;
            amount = slot == 0 ? 0.5f : -0.5f;
            return true;
        };
        for (int i = 0; i < 50 && std::fabs (latest.load() - 0.25f) > 1e-6f; ++i)
        {
            bridge.poll (0, &content, cancelled);
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        check (std::fabs (latest.load() - 0.25f) < 1e-6f, "the two external routes cancel at the target");
        for (int i = 0; i < 15; ++i)
        {
            bridge.poll (0, &content, cancelled);
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        const int beforeUnchanged = writes.load();
        for (int i = 0; i < 15; ++i)
        {
            bridge.poll (0, &content, cancelled);
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        check (writes.load() == beforeUnchanged && bridge.modActive (0) && bridge.modActive (1),
               "both external dots stay lit without redundant writes when two routes cancel");
        const int before=writes.load();
        project.store(8);const auto change=[](int,float& value,bool& sb,float& amount,bool& rb){value=1;sb=false;amount=0.5f;rb=false;return true;};
        for(int i=0;i<60;++i){bridge.poll(0,&content,change);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(writes.load()==before&&!bridge.armed(0)&&!bridge.armed(1),"changed project disarms group without writing");
    }
    {
        ExternalMatrixBridge bridge(path,rpc);synthyboy::StateContent content;content.externalTargets.push_back({0,2,4,"plug","Test FX","Cutoff"});
        const auto read=[](int,float& value,bool& sb,float& amount,bool& rb){value=0.5f;sb=false;amount=0.5f;rb=false;return true;};
        bridge.edit({content.externalTargets[0],8,0});commitArms(bridge);
        const int before=writes.load();
        for(int i=0;i<150&&writes.load()==before;++i){bridge.poll(0,&content,read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        changedParameter=true;
        const auto change=[](int,float& value,bool& sb,float& amount,bool& rb){value=1;sb=false;amount=0.5f;rb=false;return true;};
        const int after=writes.load();
        for(int i=0;i<60;++i){bridge.poll(0,&content,change);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(writes.load()==after&&!bridge.armed(0),"same-epoch parameter identity replacement fails closed");
        changedParameter=false;
    }
    {
        ExternalMatrixBridge bridge(path,rpc);synthyboy::StateContent content;content.externalTargets.push_back({0,3,4,"plug","SynthyBoy","Macro 1"});
        bridge.edit({content.externalTargets[0],8,0});commitArms(bridge);
        const auto read=[](int,float& value,bool& sb,float& amount,bool& rb){value=1;sb=false;amount=.5f;rb=false;return true;};
        const int before=writes.load();
        for(int i=0;i<40;++i){bridge.poll(0,&content,read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(writes.load()==before&&!bridge.armed(0),"saved feedback target fails closed at runtime");
    }
    auto clip=importSelectedClip(path,rpc);
    check(clip.ok&&clip.beats==1.0&&clip.shape.points.size()==7,"selected native clip imported as velocity curve");
    check(clip.ok&&clip.shape.points[2].x==0.25f&&clip.shape.points[3].y==1.0f,"overlaps use maximum velocity");
    std::vector<std::string> records;
    check(!clipRecords("NOTE tick=0\nEND count=2\n","NOTE ",2048,records),"reject truncated clip response");
    check(!clipVelocityShape(960,{"NOTE tick=0 note=60 vel=999 len=240 prob=100"}).ok,"reject invalid note");
    int hellos=0;
    BridgeRpc staleClip=[&](const std::string& p,const std::string& cmd,bool list){
        if(cmd=="HELLO\n"&&++hellos==2)return std::string("OK proto=2 ready=1 caps=native_clips_rw,epoch epoch=99 rev=11 sel_col=1 sel_row=0\n");
        return rpc(p,cmd,list);
    };
    check(!importSelectedClip(path,staleClip).ok,"project switch during clip read rejected");
    std::vector<std::string> dense;
    for(int i=0;i<80;++i)dense.push_back("NOTE tick="+std::to_string(i*10)+" note=60 vel=127 len=2 prob=100");
    check(!clipVelocityShape(960,dense).ok,"over-point-limit clip rejected rather than truncated");
    check(!importSelectedClip(path+".missing").ok,"missing clip service leaves shape untouched");
    {ClipShapeImport worker;const auto ticket=worker.request(path,rpc);std::shared_ptr<const ClipShapeResult> result;
      for(int i=0;i<100&&!(result=worker.result());++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
      check(result&&result->ok&&result->ticket==ticket,"worker returns ticketed clip result");}
    const std::vector<synthyboy::ContentClipNote> notes{{0,.25f,1,60}};
    auto plan=previewClipWrite(path,notes,rpc);
    check(plan.ok&&clipWrites.load()==0&&plan.plan.selection.epoch==8,"preview does not modify native clip");
    auto badPlan=plan.plan;badPlan.notes[0].length=2;
    check(clipBatch(badPlan).empty(),"out of loop note rejected");
    project.store(9);
    check(!writeClip(path,plan.plan,rpc).ok&&clipWrites.load()==0,"stale preview cannot write");
    project.store(8);
    check(writeClip(path,plan.plan,rpc).ok&&clipWrites.load()==1,"native epoch-guarded additive batch");
    {ClipShapeImport worker;const auto ticket=worker.preview(notes,path,rpc);std::shared_ptr<const ClipShapeResult> result;
      for(int i=0;i<100&&!(result=worker.result());++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
      check(result&&result->ok&&result->ticket==ticket,"preview worker");
      const auto writeTicket=worker.write(ticket,path,rpc);
      check(writeTicket!=0&&worker.write(ticket,path,rpc)==0,"confirmation ticket single use");
      for(int i=0;i<100;++i){result=worker.result();if(result&&result->ticket==writeTicket)break;std::this_thread::sleep_for(std::chrono::milliseconds(10));}
      check(result&&result->ok&&result->ticket==writeTicket&&clipWrites.load()==2,"confirmed append worker completed");}
    {
        ClipShapeImport worker;
        const auto ticket=worker.preview(notes,path,rpc);
        worker.cancelPreview();
        std::shared_ptr<const ClipShapeResult> result;
        for(int i=0;i<100&&!(result=worker.result());++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        check(result&&result->ticket==ticket&&!result->ok&&worker.write(ticket,path,rpc)==0,"cancelled preview cannot be resurrected by late worker");
        const auto writePlan=previewClipWrite(path,notes,rpc);
        const int before=clipWrites.load();
        check(writePlan.ok&&!writeClip(path,writePlan.plan,rpc,[]{return true;}).ok&&clipWrites.load()==before,"cancelled confirmed write never dispatches");
    }
    // Actual in-process endpoint transport and a three-node cycle (different
    // destinations). The graph is independent of the host-selected track.
    {
        int param=0;for(;param<static_cast<int>(synthyboy::paramCount());++param)if(synthyboy::paramTable()[param].flags&synthyboy::kParamModulatable)break;
        std::array<float,3> values{{.2f,.2f,.2f}};std::array<uint64_t,3> generations{{0,0,0}};
        std::array<int,3> ids{};std::array<bool,3> sourceBusy{};
        for(int n=0;n<3;++n)ids[n]=LocalModBus::attach([&,n](int){return values[n];},[&,n](int,float v,uint64_t g){if(g!=generations[n])return false;values[n]=v;return true;},[&,n]{return generations[n];},[]{return std::string("Init");},[&,n](uint64_t g,const std::function<bool()>& fn){return !sourceBusy[n]&&g==generations[n]&&fn();});
        const auto catalog=discoverBridge(kLocalBridgePath,0,"",nullptr,0,LocalModBus::rpc);
        auto target=[&](int dest){for(const auto& t:catalog.entries)if(t.id==ids[dest])return synthyboy::ContentExternalTarget{0,t.id,param,"local",t.name,synthyboy::paramTable()[param].name};return synthyboy::ContentExternalTarget{};};
        // Thread-safe test read/write: the future completes before inspecting values.
        std::array<std::unique_ptr<ExternalMatrixBridge>,3> buses;
        std::array<synthyboy::StateContent,3> contents;
        for(int n=0;n<3;++n){buses[n]=std::make_unique<ExternalMatrixBridge>(kLocalBridgePath,LocalModBus::rpc);buses[n]->setLocalSource(ids[n]);contents[n].externalTargets.push_back(target((n+1)%3));}
        const auto read=[](int,float& value,bool& sb,float& amount,bool& rb){value=1;sb=false;amount=.25f;rb=false;return true;};
        auto arm=[&](int n){auto& b=*buses[n];b.edit({contents[n].externalTargets[0],kLocalBridgeProject,0});commitArms(b);};
        auto poll=[&](int n){for(int i=0;i<50;++i){buses[n]->poll(0,&contents[n],read);std::this_thread::sleep_for(std::chrono::milliseconds(10));}};
        arm(0);poll(0);arm(1);poll(1);arm(2);poll(2);
        check(buses[0]->armed(0)&&buses[1]->armed(0)&&!buses[2]->armed(0)&&buses[2]->blocked(0)==ExternalBlock::Cycle,"A to B to C accepted, C to A rejected");
        // After the first edge is removed the previously rejected edge is safe.
        buses[0]->disarm(0);poll(0);arm(2);poll(2);
        check(buses[2]->armed(0),"removing an edge permits a formerly cyclic route");
        for(auto& b:buses)b.reset();
        check(std::fabs(values[0]-.45f)<1e-5f&&std::fabs(values[1]-.45f)<1e-5f&&std::fabs(values[2]-.45f)<1e-5f,"identified endpoints receive normalized writes");
        // Direct RPC also rejects an old target identity after preset change.
        const auto t=target(1);++generations[1];
        std::ostringstream cmd;cmd<<"set "<<t.track<<" local "<<param<<" 0.9 "<<t.trackName.substr(t.trackName.find_last_of(' ')+1)<<' '<<ids[0]<<' '<<generations[0]<<'\n';
        check(LocalModBus::rpc(kLocalBridgePath,cmd.str(),false)!="OK\n","target preset generation guards local write");
        const auto fresh=discoverBridge(kLocalBridgePath,0,"",nullptr,0,LocalModBus::rpc);
        const auto it=std::find_if(fresh.entries.begin(),fresh.entries.end(),[&](const auto& e){return e.id==ids[1];});
        if(it!=fresh.entries.end())
        {
            std::ostringstream staleSource;staleSource<<"set "<<ids[1]<<" local "<<param<<" 0.9 "<<it->name.substr(it->name.find_last_of(' ')+1)<<' '<<ids[0]<<' '<<generations[0]<<'\n';
            ++generations[0];
            check(LocalModBus::rpc(kLocalBridgePath,staleSource.str(),false)!="OK\n","source preset generation guards local write");
            std::ostringstream current;current<<"set "<<ids[1]<<" local "<<param<<" 0.9 "<<it->name.substr(it->name.find_last_of(' ')+1)<<' '<<ids[0]<<' '<<generations[0]<<'\n';
            sourceBusy[0]=true;
            check(LocalModBus::rpc(kLocalBridgePath,current.str(),false)!="OK\n"&&std::fabs(values[1]-.45f)<1e-5f,"contended source state prevents a write");
            sourceBusy[0]=false;

        }
        else check(false,"current endpoint catalog present");
        const auto key=LocalModBus::identity(ids[1]);
        check(!LocalModBus::restoreIdentity(ids[0],key),"duplicate instance identity fails closed");
        LocalModBus::detach(ids[1]);
        const int recovered=LocalModBus::attach([](int){return .2f;},[](int,float,uint64_t){return true;},[]{return uint64_t(1);},[]{return std::string("Restored");});
        check(LocalModBus::restoreIdentity(recovered,key)&&LocalModBus::identity(recovered)==key,"bank identity restored on new runtime node");
        const auto rebound=discoverBridge(kLocalBridgePath,0,"",nullptr,0,LocalModBus::rpc);
        check(std::any_of(rebound.entries.begin(),rebound.entries.end(),[&](const auto& e){return e.id==recovered&&localTargetIdentity(e.name)==key;}),"saved route can rebind by unique identity");
        LocalModBus::detach(recovered);
        for(auto id:ids)LocalModBus::detach(id);
    }
    return failures?1:0;
}
