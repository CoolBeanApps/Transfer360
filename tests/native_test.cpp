#include "core.h"
#include <cassert>
#include <iostream>
using namespace t360;
int main(){
 assert(dec(enc("a file + & # % / \t"))=="a file + & # % / \t");
 std::vector<Entry> v=parseEntries("f\ta%20file.bin\t4294967295\tlocal%2Fa%20file.bin\t\"etag\"\n");assert(v.size()==1&&v[0].name=="a file.bin"&&v[0].size==4294967295ULL);
 std::string invalid="invalid:name?.bin";assert(safeName(invalid).size()<=42&&safeName(invalid).find(':')==std::string::npos);
 assert(safeName("normal name.zip")=="normal name.zip");assert(safeName(std::string(80,'a')+".zip").size()==42);assert(safeName("a:b.zip")!=safeName("a?b.zip"));
 assert(safeRelative("folder/file.bin")=="folder\\file.bin");assert(safeRelative("../escape").empty());assert(safeRelative("folder/../escape").empty());
 assert(partialName("one").size()+3<=42&&partialName("one")!=partialName("two"));
 std::string host;int port;assert(validAddress("http://192.168.1.30:8100/",host,port)&&host=="192.168.1.30"&&port==8100);assert(!validAddress("999.1.1.1",host,port));assert(!validAddress("192.168.1.1:0",host,port));assert(!validAddress("192.168.1.1:81evil",host,port));
 Stick s;for(unsigned long t=0;t<3000;t+=20)assert(s.update(13000,-10000,t)==0);assert(s.update(24000,1000,3000)==4);assert(s.update(24000,1000,3100)==0);assert(s.update(24000,1000,3400)==4);assert(s.update(24000,1000,3410)==0);assert(s.update(0,0,3500)==0);assert(s.update(24000,0,3510)==4);
 assert(parent("local/folder/file")=="local/folder");assert(parent("Hdd1:\\folder",'\\')=="Hdd1:");
 // Traverse the visible sidebar in its displayed order.
 Model menu;assert(menu.tab==2);menu.sidebarFocus=true;
 const int order[]={2,0,1,3};
 for(int i=0;i<4;++i){assert(menu.tab==order[i]&&sidebarPosition(menu.tab)==i);if(i<3)navigate(menu,2);}
 navigate(menu,2);assert(menu.tab==3);navigate(menu,1);assert(menu.tab==1);navigate(menu,1);assert(menu.tab==0);navigate(menu,1);assert(menu.tab==2);navigate(menu,1);assert(menu.tab==2);
 navigate(menu,4);assert(!menu.sidebarFocus&&!enterPage(menu));
 // Connection follows the order of its fields and actions.
 for(int i=UserField;i<=SavedServersButton;++i){navigate(menu,2);assert(menu.connectionIndex==i);}
 navigate(menu,2);assert(menu.connectionIndex==SavedServersButton);
 navigate(menu,4);assert(menu.connectionIndex==SavedServersButton);
 navigate(menu,1);assert(menu.connectionIndex==SaveServerButton);
 navigate(menu,3);assert(menu.sidebarFocus&&menu.connectionIndex==SaveServerButton);
 // The Settings columns preserve the row when switching sides.
 menu.tab=3;enterPage(menu);assert(menu.accent==Ocean&&menu.settingsIndex==ConnectionSettings);
 navigate(menu,4);assert(menu.settingsIndex==AppUpdates);
 navigate(menu,2);assert(menu.settingsIndex==BugReport);
 navigate(menu,3);assert(menu.settingsIndex==Refresh);
 navigate(menu,2);assert(menu.settingsIndex==Appearance);
 navigate(menu,2);assert(menu.settingsIndex==Appearance);
 menu.panel=AccentPicker;
 navigate(menu,2);assert(menu.colorFocus==Violet&&menu.accent==Ocean&&!menu.sidebarFocus);
 assert(applyAccent(menu)&&menu.accent==Violet&&menu.panel==NoPanel);
 navigate(menu,4);assert(menu.settingsIndex==CompanionSettings);
 navigate(menu,2);assert(menu.settingsIndex==CompanionSettings);
 navigate(menu,1);navigate(menu,1);assert(menu.settingsIndex==AppUpdates);
 // Modal controls consume input and follow the visible row / grid positions.
 menu.sidebarFocus=false;menu.xbbm.page=XBBM::Updates;menu.xbbm.focus=0;
 for(int row=1;row<=6;++row){navigate(menu,2);assert(menu.xbbm.focus==row&&menu.settingsIndex==AppUpdates&&!menu.sidebarFocus);}
 assert(XBBM::activate(menu.xbbm)==XBBM::CloseModule);
 menu.xbbm.focus=3;bool automatic=menu.xbbm.automatic;assert(XBBM::activate(menu.xbbm)==XBBM::AutomaticChanged&&menu.xbbm.automatic!=automatic);
 menu.xbbm.working=true;menu.xbbm.focus=1;assert(XBBM::activate(menu.xbbm)==XBBM::NoAction);menu.xbbm.focus=5;assert(XBBM::activate(menu.xbbm)==XBBM::CancelDownload);
 menu.xbbm.working=false;menu.xbbm.page=XBBM::Report;menu.xbbm.focus=3;
 navigate(menu,1);assert(menu.xbbm.focus==1);navigate(menu,3);assert(menu.xbbm.focus==0);navigate(menu,2);assert(menu.xbbm.focus==2);navigate(menu,4);assert(menu.xbbm.focus==3);
 menu.xbbm.focus=0;assert(XBBM::activate(menu.xbbm)==XBBM::SummaryChanged&&!menu.xbbm.summary);menu.xbbm.frozen=true;assert(XBBM::activate(menu.xbbm)==XBBM::NoAction);
 menu.xbbm.page=XBBM::History;menu.xbbm.focus=0;assert(XBBM::activate(menu.xbbm)==XBBM::CloseModule);
 XBBM::Release release;release.version="0.2.2-dev.1";menu.xbbm.history.push_back(release);assert(XBBM::activate(menu.xbbm)==XBBM::PreviousSelected);navigate(menu,2);assert(XBBM::activate(menu.xbbm)==XBBM::CloseModule);
 menu.xbbm.page=XBBM::Closed;
 menu.sidebarFocus=false;menu.keyboard=PairingCode;menu.keyIndex=0;
 navigate(menu,3);assert(menu.keyIndex==2&&!menu.sidebarFocus);
 menu.keyboard=ServerPassword;menu.keyIndex=0;
 navigate(menu,3);assert(menu.keyIndex==9&&!menu.sidebarFocus);
 navigate(menu,2);assert(menu.keyIndex==19);
 assert(std::string(keyboardKeys(menu)).size()==40);
 menu.keyLayout=Symbols;assert(std::string(keyboardKeys(menu)).find('!')!=std::string::npos);
 menu.keyLayout=NumberPad;menu.keyIndex=0;
 navigate(menu,2);assert(menu.keyIndex==4&&keyboardColumns(menu)==4);
 assert(std::string(keyboardKeys(menu)).size()==16);
 menu.keyboard=0;menu.quitConfirm=true;navigate(menu,3);assert(!menu.sidebarFocus);
 Model large;large.remoteIndex=9999;large.localIndex=9999;large.queueIndex=9999;
 for(int i=0;i<10000;++i){Entry e;e.name="Entry "+num((U64)i);e.path="local/"+e.name;large.remote.push_back(e);large.local.push_back(e);Job j;j.name=e.name;j.state=0;large.jobs.push_back(j);}
 Model frame=makeFrameModel(large);
 assert(frame.remote.size()==fileRows&&frame.local.size()==fileRows&&frame.jobs.size()==transferRows);
 assert(frame.remoteIndex==fileRows-1&&frame.localIndex==fileRows-1&&frame.queueIndex==transferRows-1);
 assert(frame.remote.back().name=="Entry 9999"&&frame.jobs.back().name=="Entry 9999");
 assert(frame.totalJobs==10000&&frame.totalActive==10000);
 large.updateState=3;large.updateVersion="0.2.1-dev.2";frame=makeFrameModel(large);
 assert(frame.updateState==3&&frame.updateVersion=="0.2.1-dev.2");
 large.reportState=3;large.reportId=std::string(32,'a');large.reportQR.push_back("101");large.updateDialog=2;large.updateProgress="Downloading...";frame=makeFrameModel(large);
 assert(frame.reportId==large.reportId&&frame.reportQR==large.reportQR&&frame.updateDialog==2&&frame.updateProgress==large.updateProgress);
 int prior=large.settingsIndex;large.tab=3;navigate(large,2);assert(large.settingsIndex==prior);
 large.queueIndex=-1;frame=makeFrameModel(large);assert(frame.queueIndex==-1&&frame.jobs.size()==4);
 std::cout<<"Native parsing, paths, FATX names, resume identity naming, address validation, stick drift and repeat checks passed.\n";
 std::cout<<"D-pad sidebar access, all four menus, A/Right entry, two-column Settings, dedicated accent picker, XBBM controls, keyboard isolation and bounded 10000-item frame snapshots passed.\n";
}
