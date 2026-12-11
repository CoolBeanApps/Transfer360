#include "core.h"
namespace t360 {
static unsigned bg=0xff0b1017,panel=0xff121b27,lineColor=0xff253244,muted=0xff899aad,white=0xffedf3fa;
static unsigned accents[]={0xff63e2c3,0xff71b9ff,0xffb49aff,0xffffba78};
static void icon(Painter&p,float x,float y,int type,unsigned c){
 if(type==0){p.box(x,y+6,14,6,c,2);p.box(x,y+10,28,18,c,3);p.box(x+2,y+12,24,14,panel,2);}
 else if(type==1){p.box(x+4,y+2,21,27,c,3);p.box(x+6,y+4,17,23,panel,1);p.line(x+9,y+11,x+21,y+11,c,1);p.line(x+9,y+16,x+18,y+16,c,1);}
 else if(type==2){p.line(x+14,y+2,x+14,y+21,c,2);p.line(x+7,y+14,x+14,y+21,c,2);p.line(x+14,y+21,x+21,y+14,c,2);p.line(x+3,y+29,x+25,y+29,c,2);}
 else if(type==3){p.box(x+1,y+4,26,20,c,4);p.box(x+3,y+6,22,16,panel,2);p.line(x+8,y+29,x+20,y+29,c,2);}
 else {p.box(x+3,y+4,23,23,c,6);p.box(x+9,y+10,11,11,panel,5);}
}
static void footerHint(Painter&p,float x,const std::string&button,const std::string&title,unsigned a){p.box(x,663,25,25,0xff253344,7);p.text(x+5,665,button,14,a,24);p.text(x+35,665,title,15,muted,180);}
static void button(Painter&p,float x,float y,float w,const std::string&name,bool selected,unsigned a){p.box(x,y,w,52,selected?a:lineColor,10);p.box(x+2,y+2,w-4,48,selected?0xff1d3339:panel,8);p.text(x+18,y+13,name,19,selected?white:muted,w-32);}
void draw(Painter&p,const Model&m,unsigned long tick){unsigned a=accents[m.accent%4];p.box(0,0,1280,720,bg);p.box(0,0,232,720,0xff101721);p.box(231,0,1,720,lineColor);p.text(36,42,"Transfer",28,white);p.text(151,42,"360",28,a);p.text(38,85,"FILES, MEET CONSOLE.",10,muted);
 const char*tabs[]={"Browse files","Transfers","Connection","Settings"};for(int i=0;i<4;++i){float y=156+(float)i*62;if(m.tab==i){if(m.sidebarFocus){p.box(19,y-1,194,50,a,11);p.box(21,y+1,190,46,0xff1c2d37,9);}else p.box(20,y,192,48,0xff1c2d37,10);p.box(20,y+11,3,26,a,1);}icon(p,38,y+9,i==0?0:i==1?2:i==2?3:4,m.tab==i?a:muted);p.text(82,y+13,tabs[i],19,m.tab==i?white:muted,130);}
 int active=0;for(size_t i=0;i<m.jobs.size();++i)if(m.jobs[i].state==0||m.jobs[i].state==1)++active;
 p.box(24,523,184,83,panel,12);p.box(39,542,7,7,m.paired?a:muted,4);p.text(55,536,m.paired?"Server connected":"Ready to connect",13,white,145);p.text(39,566,m.paired?m.host:"Pair once. Transfer freely.",12,muted,156);p.text(35,631,"v0.2.1 dev",11,muted);p.text(35,652,"Left / LB  open menu",11,muted);
 p.text(270,39,m.tab==0?"Your files, within reach.":m.tab==1?"On their way.":m.tab==2?"Make the connection.":"Make it yours.",31,white,930);
 p.text(272,85,m.tab==0?"SERVER TO XBOX 360":m.tab==1?"DOWNLOAD QUEUE":m.tab==2?"ZIMAOS COMPANION":"PREFERENCES",11,a,700);
 p.box(1195,42,42,32,panel,10);p.text(1208,47,num((U64)(m.totalActive>=0?m.totalActive:active)),17,a,28);
 if(m.tab==0){
  float left=270,right=772,w=465;int count=8;std::string paths[]={m.remotePath.empty()?"All sources":m.remotePath,m.localPath.empty()?"Available storage":m.localPath};
  for(int pane=0;pane<2;++pane){float x=pane?right:left;bool focused=!m.sidebarFocus&&m.pane==pane;const std::vector<Entry>&v=pane?m.local:m.remote;int selected=pane?m.localIndex:m.remoteIndex;int start=selected>=count?selected-count+1:0;
   p.box(x,126,w,423,focused?0xff3d6869:lineColor,14);p.box(x+1,127,w-2,421,panel,13);p.text(x+22,145,pane?"ON YOUR XBOX":"ON YOUR SERVER",12,focused?a:muted,420);p.text(x+22,174,paths[pane],18,white,415);p.box(x+20,211,w-40,1,lineColor);
   if(v.empty())p.text(x+24,252,pane?"Choose a drive to get started.":m.busy?"Loading files...":m.paired?"This folder is empty.":"Pair your server to see files.",16,muted,415);
   for(int row=0;row<count&&start+row<(int)v.size();++row){const Entry&e=v[start+row];float y=228+(float)row*37;bool hit=start+row==selected;if(hit){p.box(x+12,y-3,w-24,36,focused?0xff20353d:0xff1a2533,7);}icon(p,x+23,y+1,e.dir?0:1,hit&&focused?a:muted);p.text(x+68,y+5,e.name,16,hit?white:muted,290);if(!e.dir)p.text(x+w-88,y+6,bytes(e.size),12,muted,78);else p.text(x+w-37,y+5,">",16,muted,20);}
  }
  p.box(270,567,967,63,panel,12);icon(p,289,583,2,a);p.text(335,578,"DOWNLOAD DESTINATION",10,muted,500);p.text(335,598,m.destination.empty()?"Choose a folder on the Xbox, then press Y":m.destination,16,white,720);p.text(1116,594,m.freeBytes?bytes(m.freeBytes)+" free":"",12,a,115);
  footerHint(p,272,"A","Open",a);footerHint(p,442,"X","Refresh",a);footerHint(p,615,"RB","Download",a);footerHint(p,830,"Y","Destination",a);footerHint(p,1050,"B","Parent",a);
 }else if(m.tab==1){
  button(p,271,126,202,m.pauseAll?"Resume downloads":"Pause downloads",!m.sidebarFocus&&m.queueIndex<0,a);p.text(496,144,num((U64)(m.totalJobs>=0?m.totalJobs:(int)m.jobs.size()))+" total transfers",15,muted,600);
  if(m.jobs.empty()){icon(p,708,262,2,a);p.text(525,330,"A clear runway.",30,white);p.text(480,382,"Choose files in Browse, then press RB to download.",18,muted,690);}
  int start=m.queueIndex>=4?m.queueIndex-3:0;for(int row=0;row<4&&start+row<(int)m.jobs.size();++row){const Job&j=m.jobs[start+row];float y=198+(float)row*102;bool selected=!m.sidebarFocus&&m.queueIndex==start+row;p.box(271,y,966,91,selected?0xff345454:lineColor,12);p.box(272,y+1,964,89,panel,11);icon(p,292,y+16,1,selected?a:muted);p.text(337,y+14,j.name,19,white,610);std::string status=j.state==1&&!j.phase.empty()?j.phase:jobLabel(j.state);if(j.state==1&&j.speed>0)status+="  "+bytes((U64)j.speed)+"/s";p.text(1004,y+17,status,13,j.state==4?0xffffa5a5:a,215);p.box(337,y+49,750,4,lineColor,2);double progress=j.size?std::min(1.0,(double)j.done/(double)j.size):j.state==3?1:0;p.box(337,y+49,(float)(750*progress),4,a,2);char pct[20];sprintf(pct,"%.0f%%",progress*100);p.text(1130,y+44,pct,15,white,90);p.text(337,y+64,j.state==4?j.error:bytes(j.done)+" / "+bytes(j.size)+"   to "+j.dest,12,muted,850);}
  footerHint(p,272,"A","Pause / retry",a);footerHint(p,515,"X","Cancel transfer",a);footerHint(p,758,"Y","Clear finished",a);footerHint(p,1008,"ST","Pause all",a);
 }else if(m.tab==2){
  p.box(271,127,966,475,panel,16);p.text(306,161,m.paired?"Your console is paired.":"One server. One short code.",27,white,840);p.text(307,210,"Open the Transfer360 tile in ZimaOS. Select your server here,",18,muted,850);p.text(307,240,"then enter the six-digit code shown in its dashboard.",18,muted,850);
  p.box(306,297,889,85,bg,12);icon(p,327,321,3,a);p.text(374,312,m.host.empty()?"No server selected":m.serverName.empty()?"ZimaOS Transfer360":m.serverName,19,white,780);p.text(374,342,m.host.empty()?"Find your server automatically, or enter its IP address.":"http://"+m.host+":"+num((U64)m.port),15,muted,780);
  button(p,306,411,207,m.busy?"Searching...":"Find server",!m.sidebarFocus&&m.connectionIndex==0,a);button(p,524,411,207,"Server address",!m.sidebarFocus&&m.connectionIndex==1,a);button(p,742,411,207,m.paired?"Pair again":"Pairing code",!m.sidebarFocus&&m.connectionIndex==2,a);button(p,960,411,235,"Google Drive",!m.sidebarFocus&&m.connectionIndex==3,a);
  p.text(308,501,"Google Drive uses your local companion. Scan the QR on Xbox to approve access.",15,muted,850);p.text(308,543,"Your Google password stays on Google's site. Files transfer through your bridge.",14,muted,850);
  footerHint(p,272,"A","Select",a);footerHint(p,480,"B","Browse files",a);
 }else{
  p.box(271,127,966,475,panel,16);p.text(306,157,"Dark, by default.",27,white);p.text(307,205,"A quiet interface, built for a controller.",17,muted);
  p.text(308,271,"Accent color",19,white);const char*names[]={"Mint","Ocean","Violet","Amber"};for(int i=0;i<4;++i){float x=538+(float)i*160;p.box(x,265,140,45,m.accent==i?accents[i]:lineColor,9);p.box(x+2,267,136,41,panel,7);p.box(x+13,280,12,12,accents[i],6);p.text(x+35,276,names[i],16,white,100);}
  p.box(306,333,889,1,lineColor);button(p,307,356,385,"Refresh files and storage",!m.sidebarFocus&&m.settingsIndex==1,a);button(p,712,356,482,"Open connection settings",!m.sidebarFocus&&m.settingsIndex==2,a);
  button(p,307,427,385,"Check for updates",!m.sidebarFocus&&m.settingsIndex==3,a);
  std::string update=m.updateState==1?"Checking GitHub...":m.updateState==3?"Update available: v"+m.updateVersion:m.updateState==2?"You're up to date":m.updateState==4?"Check failed. Try again.":"Installed: v" TRANSFER360_VERSION;
  p.text(712,441,update,16,m.updateState==3?a:muted,481);
  p.text(308,497,"github.com/CoolBeanApps/Transfer360/releases",14,muted,880);
  p.text(308,553,"Debug log",17,white);p.text(538,555,"transfer360.log, beside default.xex",15,muted,650);
  if(!m.sidebarFocus&&m.settingsIndex==0)p.box(289,270,3,36,a,1);footerHint(p,272,"A","Select / next accent",a);footerHint(p,595,"B","Browse files",a);
 }
 if(!m.status.empty()){p.box(270,628,967,25,bg);p.text(274,632,m.status,12,m.status.find("Error")==0?0xffffa5a5:muted,954);}
 if(m.busy){float spin=(float)(tick%1200)/1200;for(int i=0;i<6;++i){float v=(float)i/6.0f+spin;float x=1216+cos(v*6.28318f)*11,y=96+sin(v*6.28318f)*11;p.box(x,y,3,3,a,1);}}
 if(m.sidebarFocus){p.box(270,660,967,37,bg);footerHint(p,272,"+","Choose menu",a);footerHint(p,520,"A","Open menu",a);footerHint(p,770,"LB","Return to page",a);}
 if(m.keyboard){p.box(0,0,1280,720,0xe5000000);p.box(419,126,442,480,panel,18);p.text(455,151,m.keyboard==1?"Server IP address":"Six-digit pairing code",24,white,380);p.box(453,208,374,56,bg,9);p.text(470,222,m.input.empty()?"_":m.input,24,a,345);const char*keys="123456789.0:";for(int k=0;k<12;++k){float x=454+(k%3)*127.0f,y=284+(k/3)*56.0f;button(p,x,y,119,std::string(1,keys[k]),k==m.keyIndex,a);}p.text(455,532,"X delete    Y dot    Start done    B cancel",14,muted,375);p.text(455,566,m.keyboard==1?"Example: 192.168.1.20:8100":"Get this code from the ZimaOS dashboard.",12,muted,380);}
 if(m.googleOverlay){
  p.box(0,0,1280,720,0xe8000000);p.box(310,70,660,580,panel,18);
  p.text(350,102,"Connect Google Drive",28,white,580);
  p.text(350,152,"Scan with a phone on the same local network.",16,muted,580);
  int n=(int)m.googleQR.size();float unit=n?std::min(8.0f,320.0f/(float)(n+8)):7.0f;
  float side=(float)(n+8)*unit,ox=640-side/2,oy=210;
  p.box(ox,oy,side,side,0xffffffff,3);
  for(int y=0;y<n;++y){const std::string&row=m.googleQR[y];for(int x=0;x<(int)row.size();){if(row[x]!='1'){++x;continue;}int start=x;while(x<(int)row.size()&&row[x]=='1')++x;p.box(ox+(start+4)*unit,oy+(y+4)*unit,(x-start)*unit,unit,0xff101721);}}
  p.text(352,oy+side+18,m.googleStatus.empty()?"Waiting for Google approval...":m.googleStatus,15,a,570);
  p.text(352,oy+side+48,m.googleLink,12,muted,570);
  p.text(352,608,"B  Close       X  Check connection",14,muted,570);
 }
 if(m.quitConfirm){p.box(0,0,1280,720,0xd9000000);p.box(377,240,526,219,panel,18);p.text(409,272,"Return to the dashboard?",26,white,470);p.text(410,320,"Partial downloads are saved for next time.",17,muted,460);button(p,410,369,216,"A  Exit",true,a);button(p,644,369,216,"B  Stay",false,a);}
}
}
