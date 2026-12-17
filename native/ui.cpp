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
static void hint(Painter&p,float x,const std::string&key,const std::string&label,unsigned a){p.box(x,671,38,30,0xff203442,8);p.text(x+7,675,key,18,a,34);p.text(x+49,675,label,18,muted,220);}
static void action(Painter&p,float x,float y,float w,float h,const std::string&label,bool focus,unsigned a,const std::string&detail=""){
 p.box(x,y,w,h,focus?white:edge,14);p.box(x+2,y+2,w-4,h-4,focus?0xff213d49:panel,12);
 p.text(x+20,y+(detail.empty()?12:10),label,21,focus?white:muted,w-40);
 if(!detail.empty())p.text(x+20,y+40,detail,18,muted,w-40);
 if(focus)p.box(x+1,y+14,3,h-28,a,1);
}
static void shell(Painter&p,const Model&m,unsigned a){
 p.box(0,0,1280,720,bg);p.box(0,0,220,720,0xff0d1822);p.box(219,0,1,720,edge);
 p.box(24,30,32,34,0xff1d4a43,10);p.line(31,41,47,41,a,2);p.line(42,36,47,41,a,2);p.line(47,41,42,46,a,2);p.line(47,53,31,53,a,2);p.line(31,53,36,48,a,2);p.line(31,53,36,58,a,2);
 p.text(68,32,"Transfer",22,white,110);p.text(159,32,"360",22,a,57);
 const char*labels[]={"Browse files","Transfers","Connection","Settings"};
 for(int position=0;position<4;++position){int tab=sidebarTab(position);float y=126+position*65.0f;bool selected=m.tab==tab;
  if(selected){p.box(12,y,196,50,m.sidebarFocus?white:0xff23404e,14);p.box(14,y+2,192,46,0xff23404e,12);p.box(14,y+15,3,20,a,1);}
  icon(p,31,y+12,tab==0?0:tab==1?2:tab==2?3:4,selected?a:muted);p.text(72,y+12,labels[tab],20,selected?white:muted,129);
 }
 p.box(25,430,169,1,edge);p.text(28,449,"LOCATIONS",16,muted,175);
 p.box(30,490,9,9,m.paired?a:muted,4);p.text(50,482,"Companion",18,white,155);
 p.box(30,533,9,9,a,4);p.text(50,525,"Xbox storage",18,white,155);
 p.box(22,570,177,54,0xff18372f,14);p.text(35,582,m.paired?"Companion paired":"Not paired yet",16,m.paired?a:muted,156);
 p.text(27,643,"v" TRANSFER360_VERSION,16,muted,185);p.text(27,673,"LB  Menu",18,muted,175);
 p.text(252,43,std::string("Transfer360  /  ")+labels[m.tab],20,muted,720);
 p.box(1044,33,208,44,0xff18372f,20);p.text(1061,44,m.paired?"Companion paired":"Connection needed",18,m.paired?a:muted,184);
 p.box(240,105,1012,525,panel,24);
}
static void heading(Painter&p,const std::string&title,const std::string&subtitle){p.text(272,128,title,32,white,930);p.text(273,179,subtitle,18,muted,930);}
void draw(Painter&p,const Model&m,unsigned long tick){
 unsigned a=accents[m.accent%4];shell(p,m,a);
 if(m.tab==0){
  heading(p,"Browse files","Choose a server item. Your Xbox destination stays beside it.");
  for(int pane=0;pane<2;++pane){float x=pane?758.0f:272.0f,w=466;bool focus=!m.sidebarFocus&&m.pane==pane;
   p.box(x,223,w,326,focus?white:edge,16);p.box(x+2,225,w-4,322,panel,14);
   icon(p,x+20,242,pane?3:0,a);p.text(x+63,238,pane?"Xbox destination":"On your server",22,white,385);
   std::string path=pane?(m.localPath.empty()?"Available drives":m.localPath):(m.remotePath.empty()?"All sources":m.remotePath);
   p.text(x+20,274,path,18,muted,425);p.box(x+1,307,w-2,1,edge);
   if(pane&&m.pane==0){
    p.text(x+24,329,"DOWNLOAD DESTINATION",16,muted,415);p.text(x+24,367,m.destination.empty()?"Choose an Xbox folder":m.destination,22,white,416);
    p.text(x+24,410,m.freeBytes?bytes(m.freeBytes)+" available":"Choose a destination before downloading.",18,muted,416);
    action(p,x+22,466,422,52,"Right: browse Xbox folders",false,a);
   }else{
    const std::vector<Entry>&v=pane?m.local:m.remote;int selected=pane?m.localIndex:m.remoteIndex,start=selected>=6?selected-5:0;
    if(v.empty())p.text(x+22,348,pane?"No folders available.":m.busy?"Loading files...":m.paired?"This folder is empty.":"Pair your companion in Connection.",18,muted,424);
    for(int row=0;row<6&&start+row<(int)v.size();++row){const Entry&e=v[start+row];float y=318+row*36.0f;bool hit=start+row==selected;
     if(hit)p.box(x+10,y-1,w-20,35,focus?0xff294b59:0xff1d303d,8);
     icon(p,x+20,y+3,e.dir?0:1,hit&&focus?a:muted);p.text(x+58,y+5,e.name,18,hit?white:muted,290);
     if(!e.dir)p.text(x+w-95,y+6,bytes(e.size),16,muted,80);else p.text(x+w-29,y+5,">",18,muted,20);
    }
   }
  }
  p.box(272,565,952,48,0xff193d35,12);p.text(291,577,"Download to: "+(m.destination.empty()?"Choose an Xbox folder":m.destination),18,white,850);
  hint(p,252,"A","Open",a);hint(p,405,"X","Refresh",a);hint(p,590,"RB","Download",a);hint(p,790,"Y","Destination",a);hint(p,1040,"B","Parent",a);
 }else if(m.tab==1){
  heading(p,"Transfers","Download progress, pause, resume and retry.");
  action(p,272,217,330,50,m.pauseAll?"Resume all downloads":"Pause all downloads",!m.sidebarFocus&&m.queueIndex<0,a);
  p.text(638,231,num((U64)(m.totalJobs>=0?m.totalJobs:m.jobs.size()))+" transfers",20,muted,540);
  if(m.jobs.empty()){p.text(510,346,"No transfers queued.",28,white,640);p.text(421,399,"Select a file in Browse files, then press RB.",20,muted,740);}
  int start=m.queueIndex>=4?m.queueIndex-3:0;for(int row=0;row<4&&start+row<(int)m.jobs.size();++row){const Job&j=m.jobs[start+row];float y=282+row*80.0f;bool hit=!m.sidebarFocus&&m.queueIndex==start+row;
   p.box(272,y,952,73,hit?white:edge,13);p.box(274,y+2,948,69,hit?0xff203b48:panel,11);
   p.text(292,y+7,j.name,20,white,655);p.text(1000,y+9,j.state==1&&!j.phase.empty()?j.phase:jobLabel(j.state),18,j.state==4?0xffffaaaa:a,205);
   p.box(292,y+37,752,4,edge,2);double fraction=j.size?std::min(1.0,(double)j.done/j.size):j.state==3?1:0;p.box(292,y+37,(float)(752*fraction),4,a,2);
   p.text(292,y+46,j.state==4?j.error:bytes(j.done)+" / "+bytes(j.size)+(j.speed>0?"   "+bytes((U64)j.speed)+"/s":""),16,muted,895);
  }
  hint(p,252,"A","Pause / retry",a);hint(p,503,"X","Cancel",a);hint(p,700,"Y","Clear finished",a);hint(p,1000,"ST","Pause all",a);
 }else if(m.tab==2){
  heading(p,"Connect your Xbox","Pair with the Transfer360 companion running on your ZimaOS server.");
  p.box(272,225,952,90,0xff1c3b38,16);icon(p,293,248,3,a);p.text(339,239,m.host.empty()?"No ZimaOS server selected":m.serverName.empty()?"Transfer360 companion":m.serverName,22,white,847);
  p.text(339,275,m.host.empty()?"Search your local network or enter your server's IP address.":"http://"+m.host+":"+num((U64)m.port),18,muted,845);
  action(p,272,338,466,78,"Find my ZimaOS server",!m.sidebarFocus&&m.connectionIndex==0,a,"Searches your local network for Transfer360.");
  action(p,758,338,466,78,"Enter server address",!m.sidebarFocus&&m.connectionIndex==1,a,"Use the IP address shown in ZimaOS.");
  action(p,272,434,466,78,m.paired?"Enter a new pairing code":"Enter pairing code",!m.sidebarFocus&&m.connectionIndex==2,a,"Get the code from the Transfer360 dashboard.");
  action(p,758,434,466,78,"Connect Google Drive",!m.sidebarFocus&&m.connectionIndex==3,a,"Scan a QR code and sign in on your phone.");
  p.text(274,546,"Find my ZimaOS server only finds companions on your home network.",18,muted,930);
  p.text(274,580,"Open the Transfer360 tile in ZimaOS to get its six-digit pairing code.",18,muted,930);
  hint(p,252,"A","Select",a);hint(p,465,"B","Menu",a);
 }else{
  heading(p,"Settings","Appearance, connection, application updates and bug reports.");
  p.box(272,219,952,113,edge,16);p.box(274,221,948,109,panel,14);p.text(292,231,"Appearance",20,white,860);
  const char*names[]={"Mint","Ocean","Violet","Amber"};for(int i=0;i<4;++i){float x=292+i*224.0f;bool focus=!m.sidebarFocus&&m.settingsIndex==0&&m.colorFocus==i;
   p.box(x,273,214,43,focus?white:m.accent==i?accents[i]:edge,10);p.box(x+2,275,210,39,0xff1d303f,8);p.box(x+14,289,12,12,accents[i],6);
   p.text(x+39,282,names[i],20,white,104);if(m.accent==i)p.text(x+153,284,"On",18,accents[i],50);
  }
  const char*labels[]={"Refresh files and storage","Connection settings","Application updates","Report a bug"};
  std::string details[]={"Recheck folders and free space",m.host.empty()?"Pair your ZimaOS companion":m.host,"XBBM / GitHub releases","XBBM / private phone form"};
  for(int i=0;i<4;++i){float y=350+i*59.0f;action(p,272,y,952,49,labels[i],!m.sidebarFocus&&m.settingsIndex==i+1,a);p.text(779,y+15,details[i],18,muted,420);}
  p.text(274,598,"Left/Right chooses a color. A applies it. LB returns to the menu.",18,muted,930);
  hint(p,252,"A",m.settingsIndex==0?"Apply color":"Select",a);hint(p,520,"B","Menu",a);
 }
 if(!m.status.empty())p.text(254,640,m.status,18,m.status.find("Error")==0?0xffffaaaa:muted,989);
 if(m.busy){float phase=(float)(tick%1000)/1000;for(int i=0;i<6;++i){float v=phase+(float)i/6;p.box(1214+cos(v*6.28318f)*8,93+sin(v*6.28318f)*8,3,3,a,1);}}
 if(m.sidebarFocus){p.box(240,666,1012,49,bg);hint(p,252,"A","Open page",a);hint(p,518,"LB","Return to page",a);}
 if(m.xbbm.page){XBBM::Config config("Transfer360",TRANSFER360_VERSION,"CoolBeanApps/Transfer360","https://coolbeanapps.lol");XBBM::View v;v.available=m.updateVersion;v.updateState=m.updateState;v.status="The Xbox checks GitHub over the Internet.";v.progress=m.updateProgress;v.paired=m.paired;v.reportId=m.reportId;v.reportState=m.reportState;v.reportStatus=m.reportState==5?m.status:m.reportState==2?"Sending selected Xbox diagnostics...":m.reportState==6?"This link expired. Close and reopen Report a bug.":m.reportState==4?"Report received. Thank you!":m.paired?"Scan the QR on your phone and describe the issue.":"Phone form ready. Pair the companion to send Xbox diagnostics.";v.phoneSaved=m.reportPhoneSaved;v.txtSaved=m.reportTxtSaved;v.qr=m.reportQR;XBBM::draw(p,config,m.xbbm,v,a);}
 if(m.keyboard){p.box(0,0,1280,720,0xe9000000);p.box(410,110,460,500,panel,20);p.text(440,135,m.keyboard==1?"Server IP address":"Six-digit pairing code",24,white,410);p.box(441,193,398,61,bg,10);p.text(458,209,m.input.empty()?"_":m.input,24,a,359);
  const char*keys="123456789.0:";for(int k=0;k<12;++k)action(p,443+(k%3)*132.0f,275+(k/3)*58.0f,124,52,std::string(1,keys[k]),k==m.keyIndex,a);
  p.text(442,520,"X delete   Y dot   Start done   B cancel",18,muted,404);p.text(442,562,m.keyboard==1?"Example: 192.168.1.20:8100":"Get this code from the ZimaOS dashboard.",16,muted,406);
 }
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
