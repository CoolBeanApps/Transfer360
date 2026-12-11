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
 // Walk the same D-pad route a console user takes from the browser to every menu.
 Model menu;menu.tab=0;menu.pane=1;
 navigate(menu,3);assert(menu.pane==0&&!menu.sidebarFocus);
 navigate(menu,3);assert(menu.sidebarFocus&&menu.tab==0);
 for(int tab=1;tab<4;++tab){
  navigate(menu,2);assert(menu.tab==tab&&menu.sidebarFocus);
  assert(enterPage(menu)&&!menu.sidebarFocus);
  navigate(menu,3);assert(menu.sidebarFocus&&menu.tab==tab);
 }
 navigate(menu,2);assert(menu.tab==3);navigate(menu,1);assert(menu.tab==2);
 navigate(menu,4);assert(!menu.sidebarFocus);assert(!enterPage(menu));
 menu.connectionIndex=2;navigate(menu,3);navigate(menu,3);assert(!menu.sidebarFocus);
 navigate(menu,3);assert(menu.sidebarFocus);
 menu.tab=3;enterPage(menu);int accent=menu.accent;
 assert(navigate(menu,4)&&menu.accent==(accent+1)%4);
 navigate(menu,2);navigate(menu,2);navigate(menu,2);assert(menu.settingsIndex==3);
 navigate(menu,2);assert(menu.settingsIndex==3);
 navigate(menu,1);assert(menu.settingsIndex==2);
 navigate(menu,3);assert(menu.sidebarFocus&&menu.accent==(accent+1)%4);
 menu.sidebarFocus=false;menu.keyboard=2;menu.keyIndex=0;
 navigate(menu,3);assert(menu.keyIndex==2&&!menu.sidebarFocus);
 menu.keyboard=0;menu.quitConfirm=true;navigate(menu,3);assert(!menu.sidebarFocus);
 Model large;large.remoteIndex=9999;large.localIndex=9999;large.queueIndex=9999;
 for(int i=0;i<10000;++i){Entry e;e.name="Entry "+num((U64)i);e.path="local/"+e.name;large.remote.push_back(e);large.local.push_back(e);Job j;j.name=e.name;j.state=0;large.jobs.push_back(j);}
 Model frame=makeFrameModel(large);
 assert(frame.remote.size()==8&&frame.local.size()==8&&frame.jobs.size()==4);
 assert(frame.remoteIndex==7&&frame.localIndex==7&&frame.queueIndex==3);
 assert(frame.remote[7].name=="Entry 9999"&&frame.jobs[3].name=="Entry 9999");
 assert(frame.totalJobs==10000&&frame.totalActive==10000);
 large.updateState=3;large.updateVersion="0.2.1-dev.2";frame=makeFrameModel(large);
 assert(frame.updateState==3&&frame.updateVersion=="0.2.1-dev.2");
 large.queueIndex=-1;frame=makeFrameModel(large);assert(frame.queueIndex==-1&&frame.jobs.size()==4);
 std::cout<<"Native parsing, paths, FATX names, resume identity naming, address validation, stick drift and repeat checks passed.\n";
 std::cout<<"D-pad sidebar access, all four menus, A/Right entry, focus boundaries, accents, keyboard isolation and bounded 10000-item frame snapshots passed.\n";
}
