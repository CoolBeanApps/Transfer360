#include "core.h"
namespace t360 {
static const unsigned bg=0xff0b131c,panel=0xff152330,edge=0xff304757,muted=0xffb1c3d2,white=0xffedf4fa;
static const unsigned accents[]={0xff5ed9be,0xff71b9ff,0xffb49aff,0xffffba78};
static void icon(Painter&p,float x,float y,int type,unsigned c){
 if(type==0){p.box(x,y+5,12,5,c,1);p.box(x,y+9,25,17,c,3);p.box(x+2,y+11,21,13,panel,1);}
 else if(type==1){p.box(x+3,y+1,20,26,c,2);p.box(x+5,y+3,16,22,panel,1);p.line(x+8,y+10,x+18,y+10,c,1);p.line(x+8,y+16,x+18,y+16,c,1);}
 else if(type==2){p.line(x+12,y+1,x+12,y+19,c,2);p.line(x+6,y+13,x+12,y+19,c,2);p.line(x+12,y+19,x+18,y+13,c,2);p.line(x+2,y+26,x+22,y+26,c,2);}
 else if(type==3){p.box(x,y+3,26,18,c,3);p.box(x+2,y+5,22,14,panel,1);p.line(x+7,y+26,x+19,y+26,c,2);}
 else{p.box(x+1,y+2,24,24,c,7);p.box(x+7,y+8,12,12,panel,5);}
}
static const float left=322,right=1224,width=right-left;

static void hint(Painter& p,float x,const std::string& key,const std::string& label,unsigned a){
 const float w=key.size()>2?60:36;
 p.box(x,638,w,29,0xff203442,6);
 p.text(x+8,643,key,16,a,w-10);
 p.text(x+w+10,643,label,18,muted,180);
}
static void action(Painter& p,float x,float y,float w,float h,const std::string& label,bool focus,unsigned a){
 p.box(x,y,w,h,focus?a:edge,9);
 p.box(x+1,y+1,w-2,h-2,focus?0xff223744:panel,8);
 p.text(x+18,y+(h-25)/2,label,20,focus?white:muted,w-36);
}
static void shell(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,bg);
 p.box(0,0,272,720,0xff0e1923);
 p.box(272,50,1,619,edge);
 p.box(52,54,33,35,0xff1d3d3e,8);
 p.line(60,65,77,65,a,2);p.line(73,61,77,65,a,2);p.line(77,65,73,69,a,2);
 p.line(77,78,60,78,a,2);p.line(64,74,60,78,a,2);p.line(60,78,64,82,a,2);
 p.text(98,55,"Transfer360",24,white,151);
 const char* labels[]={"Browse","Transfers","Connection","Settings"};
 for(int position=0;position<4;++position){
  const int tab=sidebarTab(position);
  const float y=145+position*62.0f;
  const bool selected=m.tab==tab;
  if(selected){
   p.box(49,y,192,49,m.sidebarFocus?a:0xff223543,9);
   p.box(51,y+2,188,45,0xff223543,7);
  }
  icon(p,64,y+11,tab==0?0:tab==1?2:tab==2?3:4,selected?a:muted);
  p.text(104,y+11,labels[tab],20,selected?white:muted,127);
 }
 p.text(52,641,"v" TRANSFER360_VERSION,16,muted,180);
 p.text(left,53,labels[m.tab],30,white,width);
}
static void field(Painter& p,float x,float y,float w,const std::string& label,
                  const std::string& value,const std::string& placeholder,bool focus,unsigned a){
 action(p,x,y,w,56,label,focus,a);
 p.text(x+248,y+15,value.empty()?placeholder:value,20,value.empty()?muted:white,w-288);
 if(focus)p.text(x+w-31,y+15,">",20,a,20);
}
static void connection(Painter& p,const Model& m,unsigned a){
 p.text(left,102,"SMB file sharing",18,muted,width);
 const bool focused=!m.sidebarFocus;
 const float w=658;
 field(p,left,148,w,"Server IP address",m.serverAddress,"192.168.1.20",focused&&m.connectionIndex==AddressField,a);
 field(p,left,219,w,"Username",m.serverUser,"",focused&&m.connectionIndex==UserField,a);
 field(p,left,290,w,"Password",m.passwordSet?"********":"","",focused&&m.connectionIndex==PasswordField,a);
 action(p,left,383,180,49,"Connect",focused&&m.connectionIndex==ConnectButton,a);
 if(m.smbConnected&&m.direct&&m.passwordSet&&m.serverUser==m.signedInUser)
  p.text(left+207,395,"Signed in",18,a,420);
 hint(p,left,"A",m.connectionIndex==ConnectButton?"Connect":"Edit",a);
 hint(p,493,"B","Menu",a);
}
static void browse(Painter& p,const Model& m,unsigned a){
 const float w=(width-22)/2;
 for(int pane=0;pane<2;++pane){
  const float x=left+pane*(w+22);
  const bool focus=!m.sidebarFocus&&m.pane==pane;
  p.box(x,119,w,382,focus?a:edge,11);
  p.box(x+1,120,w-2,380,panel,10);
  const char* title=pane?"Xbox storage":m.direct?"Server":"Companion";
  p.text(x+18,137,title,22,white,w-38);
  const std::string path=pane?(m.localPath.empty()?"Drives":m.localPath):
      (m.remotePath.empty()?(m.direct?"Shares":"Sources"):m.remotePath);
  p.text(x+18,171,path,18,muted,w-38);
  p.box(x+18,204,w-36,1,edge);
  const std::vector<Entry>& entries=pane?m.local:m.remote;
  const int selected=pane?m.localIndex:m.remoteIndex;
  const int start=std::max(0,selected-fileRows+1);
  if(entries.empty())
   p.text(x+18,232,pane?"Empty":m.busy?"Loading...":m.serverReady()?"Empty":"Sign in under Connection",18,muted,w-36);
  for(int row=0;row<fileRows&&start+row<(int)entries.size();++row){
   const Entry& entry=entries[start+row];
   const float y=213+row*43.0f;
   const bool hit=start+row==selected;
   if(hit)p.box(x+8,y,w-16,39,focus?0xff284451:0xff1c303d,7);
   icon(p,x+18,y+6,entry.dir?0:1,hit&&focus?a:muted);
   p.text(x+57,y+8,entry.name,18,hit?white:muted,entry.dir?w-94:w-162);
   if(entry.dir)p.text(x+w-32,y+8,">",18,muted,20);
   else p.text(x+w-97,y+10,bytes(entry.size),16,muted,83);
  }
 }
 p.text(left,527,"Download to",18,muted,125);
 p.text(left+128,525,m.destination.empty()?"Choose an Xbox folder":m.destination,20,white,544);
 if(m.freeBytes)p.text(1040,527,bytes(m.freeBytes)+" free",18,muted,184);
 hint(p,left,"A","Open",a);hint(p,450,"X","Refresh",a);
 if(m.pane==0)hint(p,595,"RB","Download",a);
 else hint(p,595,"Y","Set destination",a);
 hint(p,821,"B","Back",a);hint(p,950,"LB","Menu",a);
}
static void transfers(Painter& p,const Model& m,unsigned a){
 action(p,left,119,212,44,m.pauseAll?"Resume all":"Pause all",!m.sidebarFocus&&m.queueIndex<0,a);
 if(m.jobs.empty())p.text(left,213,"No transfers queued",22,muted,width);
 const int start=std::max(0,m.queueIndex-transferRows+1);
 for(int row=0;row<transferRows&&start+row<(int)m.jobs.size();++row){
  const Job& job=m.jobs[start+row];
  const float y=179+row*91.0f;
  const bool focus=!m.sidebarFocus&&m.queueIndex==start+row;
  p.box(left,y,width,76,focus?a:edge,9);
  p.box(left+1,y+1,width-2,74,focus?0xff213744:panel,8);
  p.text(left+18,y+9,job.name,20,white,651);
  const std::string state=job.state==1&&!job.phase.empty()?job.phase:jobLabel(job.state);
  p.text(left+692,y+11,state,18,job.state==4?0xffffaaaa:a,193);
  const double fraction=job.size?std::min(1.0,(double)job.done/job.size):job.state==3?1:0;
  p.box(left+18,y+40,width-36,3,edge,1);
  p.box(left+18,y+40,(float)((width-36)*fraction),3,a,1);
  p.text(left+18,y+49,job.state==4?job.error:
      bytes(job.done)+" / "+bytes(job.size)+(job.speed>0?"   "+bytes((U64)job.speed)+"/s":""),16,muted,width-36);
 }
 hint(p,left,"A","Pause / resume",a);hint(p,549,"X","Cancel",a);
 hint(p,711,"Y","Clear finished",a);hint(p,934,"Start","Pause all",a);
}
static void settings(Painter& p,const Model& m,unsigned a){
 p.text(left,113,"Accent color",20,white,width);
 const char* names[]={"Mint","Ocean","Violet","Amber"};
 for(int i=0;i<4;++i){
  const float x=left+i*166.0f;
  const bool focus=!m.sidebarFocus&&m.settingsIndex==Appearance&&m.colorFocus==i;
  p.box(x,150,152,47,focus?a:m.accent==i?accents[i]:edge,9);
  p.box(x+1,151,150,45,focus?0xff263a48:panel,8);
  p.box(x+15,168,12,12,accents[i],6);
  p.text(x+39,161,names[i],20,white,93);
 }
 const char* labels[]={"Refresh files and storage","Connection settings","Check for updates","Report a bug","Companion"};
 for(int i=0;i<5;++i)
  action(p,left,225+i*65.0f,650,49,labels[i],!m.sidebarFocus&&m.settingsIndex==i+1,a);
 hint(p,left,"A",m.settingsIndex==Appearance?"Apply color":"Open",a);
 hint(p,548,"B","Menu",a);
}
static void companion(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,0xe9000000);
 p.box(293,100,694,520,panel,17);
 p.text(327,131,"Companion",30,white,622);
 const std::string address=m.host.empty()?"":m.host+":"+num(m.port);
 field(p,327,200,625,"Companion IP address",address,"192.168.1.20:8100",m.companionIndex==BridgeAddressField,a);
 const char* labels[]={"Enter pairing code","Browse companion files","Connect Google Drive"};
 for(int i=0;i<3;++i)action(p,327,271+i*68.0f,625,53,labels[i],m.companionIndex==i+1,a);
 if(!m.status.empty())p.text(327,489,m.status,18,muted,625);
 p.text(327,550,"A Select     B Close",18,muted,625);
}
static void keyboard(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,0xeb000000);
 p.box(210,105,860,513,panel,17);
 const char* labels[]={"","Server IP address","Username","Password","Companion IP address","Pairing code"};
 p.text(247,134,labels[m.keyboard],28,white,790);
 p.box(247,182,786,56,bg,8);
 const std::string tail=m.input.size()>42?"..."+m.input.substr(m.input.size()-42):m.input;
 std::string input=tail.empty()?"_":tail;
 p.text(264,196,input,22,a,751);
 const bool numeric=m.keyboard==PairingCode;
 const char* keys=numeric?"123456789 0 ":keyboardPages[m.keyPage];
 const int columns=numeric?3:10;
 for(int k=0;k<columns*4;++k){
  const float x=(numeric?525.0f:248.0f)+(k%columns)*79.0f;
  const float y=258+(k/columns)*54.0f;
  const bool focus=k==m.keyIndex;
  p.box(x,y,73,45,focus?a:edge,7);
  p.box(x+1,y+1,71,43,focus?0xff284652:bg,6);
  p.text(x+28,y+9,std::string(1,keys[k]),21,focus?white:muted,30);
 }
 const char* pages[]={"Lowercase","Uppercase","Symbols"};
 if(!m.keyboardError.empty())p.text(247,496,m.keyboardError,18,0xffffaaaa,786);
 else if(!numeric)p.text(247,496,pages[m.keyPage],18,a,786);
 p.text(247,558,numeric?"A Type     X Delete     Start Done     B Cancel":
       "A Type     X Delete     Y Case / symbols     RB Space     Start Done     B Cancel",18,muted,789);
}
void draw(Painter& p,const Model& m,unsigned long tick){
 const unsigned a=accents[m.accent%4];
 shell(p,m,a);
 if(m.tab==0)browse(p,m,a);
 else if(m.tab==1)transfers(p,m,a);
 else if(m.tab==2)connection(p,m,a);
 else settings(p,m,a);
 if(!m.status.empty())p.text(left,583,m.status,18,m.status.find("Error")==0?0xffffaaaa:muted,width);
 if(m.busy){
  const float phase=(float)(tick%1000)/1000;
  for(int i=0;i<6;++i){float v=phase+(float)i/6;p.box(1208+cos(v*6.28318f)*8,74+sin(v*6.28318f)*8,3,3,a,1);}
 }
 if(m.sidebarFocus){
  p.box(left,635,width,36,bg);
  hint(p,left,"A","Open page",a);
 }
 if(m.xbbm.page){XBBM::Config config("Transfer360",TRANSFER360_VERSION,"CoolBeanApps/Transfer360","https://coolbeanapps.lol");XBBM::View v;v.available=m.updateVersion;v.updateState=m.updateState;v.status="The Xbox checks GitHub over the Internet.";v.progress=m.updateProgress;v.paired=m.paired;v.reportId=m.reportId;v.reportState=m.reportState;v.reportStatus=m.reportState==5?m.status:m.reportState==2?"Sending selected Xbox diagnostics...":m.reportState==6?"This link expired. Close and reopen Report a bug.":m.reportState==4?"Report received. Thank you!":m.paired?"Scan the QR on your phone and describe the issue.":"Phone form ready. Pair the companion to send Xbox diagnostics.";v.phoneSaved=m.reportPhoneSaved;v.txtSaved=m.reportTxtSaved;v.qr=m.reportQR;XBBM::draw(p,config,m.xbbm,v,a);}
 if(m.companionOpen)companion(p,m,a);
 if(m.keyboard)keyboard(p,m,a);
 if(m.googleOverlay){p.box(0,0,1280,720,0xe8000000);p.box(298,55,684,610,panel,22);p.text(334,85,"Connect Google Drive",28,white,620);p.text(334,134,"Use a phone on the same local network.",20,muted,610);
  int n=(int)m.googleQR.size();float unit=n?floor(318.0f/(n+8)):6,side=(n+8)*unit,ox=floor(640-side/2),oy=192;p.box(ox,oy,side,side,0xffffffff);
  for(int y=0;y<n;++y)for(int x=0;x<n;++x)if(m.googleQR[y][x]=='1')p.box(ox+(x+4)*unit,oy+(y+4)*unit,unit,unit,0xff000000);
  p.text(334,536,m.googleStatus.empty()?"Waiting for approval on your phone...":m.googleStatus,18,a,610);p.text(334,606,"B Close     X Check connection",18,muted,610);
 }
 if(m.updateDialog==1||m.updateDialog==4){p.box(0,0,1280,720,0xeb000000);p.box(258,115,764,490,panel,20);p.text(295,145,"Update Transfer360",32,white,690);
  if(m.updateDialog==1){p.text(295,210,"Installed: " TRANSFER360_VERSION,20,muted,690);p.text(295,254,"Install: "+m.updateVersion,24,a,690);p.text(295,318,"Download, install and restart the app?",22,white,690);p.text(295,362,"Settings and downloads stay in place. Transfers reopen paused.",18,muted,690);action(p,295,428,690,55,"A  Download, install and restart",true,a);p.text(295,546,"B  Cancel",20,muted,690);}
  else{p.text(295,238,"The update could not be prepared.",24,0xffffaaaa,690);p.text(295,305,m.updateProgress,18,muted,690);p.text(295,376,"Your current app files were left unchanged.",20,white,690);p.text(295,545,"B  Back to application updates",20,muted,690);}
 }
 if(m.quitConfirm){p.box(0,0,1280,720,0xe6000000);p.box(347,220,586,270,panel,20);p.text(380,250,"Return to the dashboard?",28,white,520);p.text(380,311,"Partial downloads are saved for next time.",20,muted,520);action(p,380,380,250,58,"A  Exit",true,a);action(p,650,380,250,58,"B  Stay",false,a);}
}
}
