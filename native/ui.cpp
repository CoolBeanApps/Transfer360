#include "core.h"
#include "font_data.h"
namespace t360 {
static const unsigned bg=0xff0c1420,panel=0xff142231,edge=0xff31465d,muted=0xffb1c3d2,white=0xffedf4fa;
static const unsigned accents[]={0xff5ed9be,0xff71b9ff,0xffb49aff,0xffffba78};
static void icon(Painter&p,float x,float y,int type,unsigned c){
 if(type==0){p.box(x,y+5,12,5,c,1);p.box(x,y+9,25,17,c,3);p.box(x+2,y+11,21,13,panel,1);}
 else if(type==1){p.box(x+3,y+1,20,26,c,2);p.box(x+5,y+3,16,22,panel,1);p.line(x+8,y+10,x+18,y+10,c,1);p.line(x+8,y+16,x+18,y+16,c,1);}
 else if(type==2){p.line(x+12,y+1,x+12,y+19,c,2);p.line(x+6,y+13,x+12,y+19,c,2);p.line(x+12,y+19,x+18,y+13,c,2);p.line(x+2,y+26,x+22,y+26,c,2);}
 else if(type==3){p.box(x,y+3,26,18,c,3);p.box(x+2,y+5,22,14,panel,1);p.line(x+7,y+26,x+19,y+26,c,2);}
 else{p.box(x+1,y+2,24,24,c,7);p.box(x+7,y+8,12,12,panel,5);}
}
static const float left=322,right=1224,width=right-left;

static void hint(Painter& p,float x,ControllerButton key,const std::string& label){
 controllerHint(p,x,638,key,label);
}
static void action(Painter& p,float x,float y,float w,float h,const std::string& label,bool focus,unsigned a,int key=-1,float maxLabel=10000){
 p.box(x,y,w,h,focus?a:edge,9);
 p.box(x+1,y+1,w-2,h-2,focus?0xff223949:panel,8);
 if(focus)p.box(x+2,y+11,2,h-22,a,1);
 float labelX=x+18;
 if(key>=0)labelX+=controllerIcon(p,labelX,y+(h-26)/2,(ControllerButton)key)+9;
 p.text(labelX,y+(h-24)/2,label,20,focus?white:muted,std::min(maxLabel,x+w-labelX-18));
}
static void shell(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,bg);
 p.box(0,0,272,720,0xff101d2b);
 p.box(272,50,1,619,edge);
 p.box(52,54,33,35,0xff1e3349,8);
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
 const bool focus=!m.sidebarFocus;
 const float w=710;
 field(p,left,142,w,"Server address",m.serverAddress,"192.168.1.20 or nas.home",focus&&m.connectionIndex==AddressField,a);
 field(p,left,208,w,"Username",m.serverUser,"",focus&&m.connectionIndex==UserField,a);
 field(p,left,274,w,"Password",m.passwordSet?"********":"","",focus&&m.connectionIndex==PasswordField,a);
 action(p,left,354,248,48,"Connect",focus&&m.connectionIndex==ConnectButton,a);
 action(p,left,416,248,48,"Save server",focus&&m.connectionIndex==SaveServerButton,a);
 action(p,left,478,248,48,"Saved servers",focus&&m.connectionIndex==SavedServersButton,a);
 if(m.smbConnected&&m.direct&&m.passwordSet&&m.serverUser==m.signedInUser&&m.serverAddress==m.signedInAddress)
  p.text(left+274,366,"Signed in",18,a,380);
 const char* actions[]={"Edit","Edit","Edit","Connect","Save","Open"};
 hint(p,left,PadA,actions[m.connectionIndex]);
 hint(p,502,PadX,"SMB help");
 hint(p,688,PadB,"Menu");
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
 hint(p,left,PadA,"Open");hint(p,450,PadX,"Refresh");
 if(m.pane==0)hint(p,595,PadRB,"Download");
 else hint(p,595,PadY,"Set destination");
 hint(p,821,PadB,"Back");hint(p,950,PadLB,"Menu");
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
 hint(p,left,PadA,"Pause / resume");hint(p,549,PadX,"Cancel");
 hint(p,711,PadY,"Clear finished");hint(p,934,PadStart,"Pause all");
}
static void settings(Painter& p,const Model& m,unsigned a){
 const float w=(width-24)/2,column=left+w+24;
 const char* labels[]={"Connection settings","Refresh files and storage","Accent color",
                      "Check for updates","Report a bug","Companion"};
 for(int i=0;i<=CompanionSettings;++i){
  const float x=i<AppUpdates?left:column;
  const float y=136+(i%3)*71.0f;
  action(p,x,y,w,54,labels[i],!m.sidebarFocus&&m.settingsIndex==i,a);
  if(i==Appearance){
   p.box(x+w-114,y+21,12,12,accents[m.accent],6);
   p.text(x+w-92,y+17,accentNames[m.accent],18,muted,80);
  }
 }
 p.text(column,418,"Coming soon",18,muted,w);
 const char* cloud[]={"Connect Dropbox","Connect Google Drive"};
 for(int i=0;i<2;++i){
  const float y=450+i*58.0f;
  p.box(column,y,w,48,0xff131c28,9);
  p.text(column+18,y+12,cloud[i],20,0xff8693a1,w-36);
 }
 hint(p,left,PadA,"Open");
 hint(p,508,PadB,"Menu");
}
static void accentPicker(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,0xeb000000);
 p.box(338,110,604,499,panel,17);
 p.text(372,138,"Accent color",28,white,536);
 for(int i=0;i<AccentCount;++i){
  const float y=198+i*70.0f;
  const bool focus=m.colorFocus==i;
  action(p,372,y,536,53,accentNames[i],focus,accents[i]);
  p.box(868,y+17,19,19,accents[i],10);
  if(m.accent==i)p.text(765,y+14,"Selected",18,muted,90);
 }
 controllerHint(p,372,535,PadA,"Apply");
 controllerHint(p,559,535,PadB,"Back");
}
static void savedServers(Painter& p,const Model& m,unsigned a){
 p.box(0,0,1280,720,0xe9000000);
 p.box(264,92,752,536,panel,18);
 p.text(298,118,"Saved servers",28,white,684);
 const int rows=6;
 const int start=std::max(0,m.serverIndex-rows+1);
 if(m.servers.empty())p.text(298,182,"Use Save server to keep an address and username here.",20,muted,684);
 for(int i=start;i<(int)m.servers.size()&&i<start+rows;++i){
  const float y=173+(i-start)*58.0f;
  action(p,298,y,684,48,m.servers[i].address,m.serverIndex==i,a,-1,435);
  p.text(771,y+13,m.servers[i].user,18,muted,185);
 }
 if(!m.servers.empty()){
  controllerHint(p,298,566,PadA,"Select");
  controllerHint(p,465,566,PadX,"Remove");
 }
 controllerHint(p,648,566,PadB,"Back");
}
static void smbHelp(Painter& p){
 p.box(0,0,1280,720,0xeb000000);
 p.box(234,96,812,536,panel,18);
 p.text(272,122,"SMB file sharing",28,white,736);
 p.text(272,183,"Share a folder",22,white,736);
 p.text(272,216,"Turn on SMB or Samba on the server and give your account read access.",18,muted,736);
 p.text(272,274,"Use the server's local address",22,white,736);
 p.text(272,307,"Enter an IP address or a hostname your Xbox can resolve.",18,muted,736);
 p.text(272,337,"192.168.1.20    nas.home    smb://nas.home/Shared Files",19,0xff91caff,736);
 p.text(272,395,"Sign in with your SMB account",22,white,736);
 p.text(272,428,"Use the username and password assigned to the share.",18,muted,736);
 p.text(272,459,"If the shares do not appear, add the share name to the address.",18,muted,736);
 p.text(272,490,"Check that your Xbox and server are reachable on the same network.",18,muted,736);
 controllerHint(p,272,561,PadB,"Back");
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
 controllerHint(p,327,546,PadA,"Select");controllerHint(p,502,546,PadB,"Back");
}
static void keyboard(Painter& p,const Model& m,unsigned a,const std::string& input){
 p.box(0,0,1280,720,0xeb000000);
 p.box(182,77,916,566,panel,18);
 const char* labels[]={"","Server address","Username","Password","Companion address","Pairing code"};
 p.text(214,104,labels[m.keyboard],28,white,520);
 if(m.keyboard==ServerPassword)
  controllerHint(p,841,104,PadRS,m.passwordVisible?"Hide password":"Show password");
 p.box(214,154,852,55,bg,8);

 const FontBank& bank=fontFor(24);
 const size_t cursor=std::min(m.cursor,input.size());
 size_t first=cursor;
 float before=0;
 while(first>0&&before<632){
  const unsigned char ch=(unsigned char)input[first-1];
  before+=bank.glyphs[(ch>=32&&ch<127?ch:'?')-32].advance;
  --first;
 }
 const float textX=first==0?230:254;
 if(first)p.text(230,168,"...",24,muted,23);
 p.text(textX,168,input.substr(first),24,white,1050-textX);
 p.box(textX+before,169,2,24,a,1);
 const bool code=m.keyboard==PairingCode;
 const bool numeric=code||m.keyLayout==NumberPad;
 controllerIcon(p,214,228,PadLB);
 controllerIcon(p,254,228,PadRB);
 p.text(296,230,"Move cursor",18,muted,165);
 if(!code){
  controllerHint(p,475,228,PadLT,m.keyLayout==Symbols?"Letters":"Symbols");
  controllerHint(p,649,228,PadLS,"Caps");
  controllerHint(p,808,228,PadBack,numeric?"Keyboard":"Number pad");
 }
 const char* keys=keyboardKeys(m);
 const int columns=keyboardColumns(m);
 const float keyW=numeric?101.0f:77.0f;
 const float step=keyW+(numeric?13.0f:9.0f);
 const float gridX=640-(columns*step-(step-keyW))/2;
 for(int k=0;k<columns*4;++k){
  const float x=gridX+(k%columns)*step;
  const float y=274+(k/columns)*53.0f;
  const bool focus=k==m.keyIndex;
  p.box(x,y,keyW,44,focus?a:edge,7);
  p.box(x+1,y+1,keyW-2,42,focus?0xff26455d:bg,6);
  const std::string key=keys[k]==' '?(code?"":"Space"):std::string(1,keys[k]);
  p.text(x+keyW/2-(keys[k]==' '?24:6),y+10,key,21,focus?white:muted,keyW/2+22);
 }
 if(!m.keyboardError.empty())p.text(214,500,m.keyboardError,18,0xffffaaaa,852);
 controllerHint(p,214,564,PadA,"Select");
 controllerHint(p,369,564,PadX,"Backspace");
 if(!code)controllerHint(p,560,564,PadY,"Space");
 controllerHint(p,720,564,PadStart,"Done");
 controllerHint(p,893,564,PadB,"Cancel");
}
void draw(Painter& p,const Model& m,unsigned long tick,const std::string* revealedPassword){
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
  hint(p,left,PadA,"Open page");
  if(m.tab==2)hint(p,502,PadX,"SMB help");
 }
 if(m.xbbm.page){XBBM::Config config("Transfer360",TRANSFER360_VERSION,"CoolBeanApps/Transfer360","https://coolbeanapps.lol");XBBM::View v;v.available=m.updateVersion;v.updateState=m.updateState;v.status="The Xbox checks GitHub over the Internet.";v.progress=m.updateProgress;v.paired=m.paired;v.reportId=m.reportId;v.reportState=m.reportState;v.reportStatus=m.reportState==5?m.status:m.reportState==2?"Sending selected Xbox diagnostics...":m.reportState==6?"This link expired. Close and reopen Report a bug.":m.reportState==4?"Report received. Thank you!":m.paired?"Scan the QR on your phone and describe the issue.":"Phone form ready. Pair the companion to send Xbox diagnostics.";v.phoneSaved=m.reportPhoneSaved;v.txtSaved=m.reportTxtSaved;v.qr=m.reportQR;XBBM::draw(p,config,m.xbbm,v,a);}
 if(m.panel==SavedServers)savedServers(p,m,a);
 if(m.panel==SmbHelp)smbHelp(p);
 if(m.panel==AccentPicker)accentPicker(p,m,a);
 if(m.companionOpen)companion(p,m,a);
 if(m.keyboard)keyboard(p,m,a,m.keyboard==ServerPassword&&m.passwordVisible&&revealedPassword?*revealedPassword:m.input);
 if(m.googleOverlay){p.box(0,0,1280,720,0xe8000000);p.box(298,55,684,610,panel,22);p.text(334,85,"Connect Google Drive",28,white,620);p.text(334,134,"Use a phone on the same local network.",20,muted,610);
  int n=(int)m.googleQR.size();float unit=n?floor(318.0f/(n+8)):6,side=(n+8)*unit,ox=floor(640-side/2),oy=192;p.box(ox,oy,side,side,0xffffffff);
  for(int y=0;y<n;++y)for(int x=0;x<n;++x)if(m.googleQR[y][x]=='1')p.box(ox+(x+4)*unit,oy+(y+4)*unit,unit,unit,0xff000000);
  p.text(334,536,m.googleStatus.empty()?"Waiting for approval on your phone...":m.googleStatus,18,a,610);controllerHint(p,334,603,PadB,"Close");controllerHint(p,506,603,PadX,"Check connection");
 }
 if(m.updateDialog==1||m.updateDialog==4){p.box(0,0,1280,720,0xeb000000);p.box(258,115,764,490,panel,20);p.text(295,145,"Update Transfer360",32,white,690);
  if(m.updateDialog==1){p.text(295,210,"Installed: " TRANSFER360_VERSION,20,muted,690);p.text(295,254,"Install: "+m.updateVersion,24,a,690);p.text(295,318,"Download, install and restart the app?",22,white,690);p.text(295,362,"Settings and downloads stay in place. Transfers reopen paused.",18,muted,690);action(p,295,428,690,55,"Download, install and restart",true,a,PadA);controllerHint(p,295,546,PadB,"Cancel");}
  else{p.text(295,238,"The update could not be prepared.",24,0xffffaaaa,690);p.text(295,305,m.updateProgress,18,muted,690);p.text(295,376,"Your current app files were left unchanged.",20,white,690);controllerHint(p,295,545,PadB,"Back to updates");}
 }
 if(m.quitConfirm){p.box(0,0,1280,720,0xe6000000);p.box(347,220,586,270,panel,20);p.text(380,250,"Return to the dashboard?",28,white,520);p.text(380,311,"Partial downloads are saved for next time.",20,muted,520);action(p,380,380,250,58,"Exit",true,a,PadA);action(p,650,380,250,58,"Stay",false,a,PadB);}
}
}
