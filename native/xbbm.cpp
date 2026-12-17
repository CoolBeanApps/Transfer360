// XBBM presentation and input contract. Layout follows Jellyfin360 main 11a68ec.
#include "core.h"
#include "xbbm.h"
#include "qrcodegen.h"
namespace XBBM {
bool navigate(State&s,int d){
 if(s.page==Closed)return false;
 int old=s.focus;
 if(s.page==Report){if(d==3||d==4)s.focus^=1;if(d==1||d==2)s.focus^=2;}
 else{int last=s.page==History?(int)s.history.size():6;if(d==1&&s.focus>0)--s.focus;if(d==2&&s.focus<last)++s.focus;}
 return old!=s.focus;
}
Action activate(State&s){
 if(s.page==Report){
  if(s.focus==3)return CloseModule;
  if(s.focus==0&&!s.frozen){s.summary=!s.summary;return SummaryChanged;}
  if(s.focus==1&&!s.frozen){s.events=!s.events;return EventsChanged;}
  return s.focus==2&&!s.working?SendDiagnostics:NoAction;
 }
 if(s.page==History)return s.focus<(int)s.history.size()?PreviousSelected:CloseModule;
 if(s.page!=Updates)return NoAction;
 if(s.working)return s.focus==5?CancelDownload:NoAction;
 switch(s.focus){case 0:s.channel=1-s.channel;return ChannelChanged;
 case 1:return CheckUpdates;case 2:return InstallUpdate;case 3:s.automatic=!s.automatic;return AutomaticChanged;
 case 4:return OpenHistory;case 6:return CloseModule;default:return NoAction;}
}
std::vector<std::string> qr(const std::string&url){
 const int maxVersion=10;uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(maxVersion)],scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(maxVersion)];
 std::vector<std::string>rows;if(!qrcodegen_encodeText(url.c_str(),scratch,code,qrcodegen_Ecc_MEDIUM,1,maxVersion,qrcodegen_Mask_AUTO,true))return rows;
 int n=qrcodegen_getSize(code);for(int y=0;y<n;++y){std::string row;for(int x=0;x<n;++x)row+=qrcodegen_getModule(code,x,y)?'1':'0';rows.push_back(row);}return rows;
}
std::string phoneUrl(const Config&c,const std::string&id,const std::string&date){return std::string(c.reportSite)+"/bug-report/?application="+t360::enc(c.application)+"&version="+t360::enc(c.version)+"&date="+t360::enc(date)+"&id="+id;}
static const unsigned white=0xfff4f4f7,muted=0xffceced6,panel=0xff12121a;
static void button(t360::Painter&p,float x,float y,float w,const std::string&label,bool focused,bool enabled,unsigned accent){
 p.box(x,y,w,44,focused?0xfff4f4f7:0xff080a0e,8);p.box(x+2,y+2,w-4,40,focused?accent:0xff080a0e,6);
 p.text(x+18,y+10,label,19,!enabled?0xff777780:focused?0xff081714:white,w-36);
}
static void paragraph(t360::Painter&p,float x,float y,float width,const std::string&text,int lines=7){
 std::vector<std::string>words=t360::split(text,' ');std::string row;int count=0;unsigned limit=(unsigned)(width/9);
 for(size_t i=0;i<words.size();++i){if(row.size()+words[i].size()+1>limit&&!row.empty()){p.text(x,y+count*27,row,18,muted,width);row="";if(++count>=lines)return;}if(!row.empty())row+=' ';row+=words[i];}
 if(!row.empty()&&count<lines)p.text(x,y+count*27,row,18,muted,width);
}
void draw(t360::Painter&p,const Config&c,const State&s,const View&v,unsigned accent){
 p.box(0,0,1280,720,0xdc000000);
 if(s.page==Report){
  p.box(95,55,1090,610,panel);p.text(132,80,"Report a bug",24,white,1000);
  p.text(132,130,v.reportStatus.empty()?"Scan the QR on your phone and describe the issue.":v.reportStatus,18,muted,1000);
  if(!v.qr.empty()){int n=(int)v.qr.size();float unit=floor(310.0f/(n+8)),side=(n+8)*unit,ox=134+floor((310-side)/2),oy=186+floor((310-side)/2);p.box(134,186,310,310,0xffffffff);
   for(int y=0;y<n;++y)for(int x=0;x<n;++x)if(v.qr[y][x]=='1')p.box(ox+(x+4)*unit,oy+(y+4)*unit,unit,unit,0xff000000);
  }else p.text(134,270,"Creating private QR...",20,muted,330);
  p.text(134,506,v.reportId,16,white,349);p.text(134,537,"Report ID",18,muted,349);p.text(134,565,"Keep this link private.",18,muted,349);
  p.text(491,198,"Report status",20,white,665);
  p.text(491,249,v.phoneSaved?"Phone description received":"Phone description not received yet",18,v.phoneSaved?accent:white,665);
  p.text(491,289,v.txtSaved?"Xbox diagnostics received":"Xbox diagnostics not sent",18,v.txtSaved?accent:white,665);
  p.text(491,365,"You can send the phone and Xbox parts in either order.",18,white,665);
  p.text(491,429,"Only the selected diagnostic text is sent from Xbox.",16,muted,665);
  p.text(491,457,"The link expires 24 hours after the first submission.",16,muted,665);
  button(p,491,508,325,std::string("Include app summary: ")+(s.summary?"On":"Off"),s.focus==0,!s.frozen,accent);
  button(p,830,508,325,std::string("Include safe log events: ")+(s.events?"On":"Off"),s.focus==1,!s.frozen,accent);
  button(p,491,574,325,v.txtSaved?"Xbox diagnostics sent":s.working?"Sending diagnostics...":"Send Xbox diagnostics",s.focus==2,v.paired&&!s.working&&!v.txtSaved&&v.reportState!=6,accent);
  button(p,830,574,325,"Close",s.focus==3,true,accent);
  t360::controllerHint(p,491,630,t360::PadA,"Select");
  if(v.paired)t360::controllerHint(p,656,630,t360::PadX,"Refresh");
  t360::controllerHint(p,830,630,t360::PadB,"Back");
 }else{
  p.box(144,90,1056,596,0xff030405);
  p.text(168,102,s.page==History?"Previous versions":"Application updates",32,white,1000);
  p.text(168,160,std::string("Installed: ")+c.version+(std::string(c.version).find('-')!=std::string::npos?" (developer)":" (official)"),18,muted,1000);
  if(s.page==History){
   if(s.history.empty())p.text(168,230,"No compatible versions found in this channel.",20,muted,950);
   int start=s.focus>=6?s.focus-5:0;for(int i=start;i<(int)s.history.size()&&i<start+6;++i)button(p,168,210+(i-start)*56.0f,492,"Install "+s.history[i].version,s.focus==i,true,accent);
   button(p,168,604,492,"Back to application updates",s.focus==(int)s.history.size(),true,accent);
   if(s.focus<(int)s.history.size()){p.text(686,210,"Release notes",20,white,492);paragraph(p,686,257,492,s.history[s.focus].notes.empty()?"No release notes provided.":s.history[s.focus].notes,12);}
  }else{
   button(p,168,210,492,std::string("Release channel: ")+(s.channel?"Developer":"Official"),s.focus==0,!s.working&&v.updateState!=1,accent);
   button(p,168,266,492,v.updateState==1?"Checking GitHub...":"Check for updates",s.focus==1,!s.working&&v.updateState!=1,accent);
   button(p,168,322,492,v.available.empty()?"Download and install": "Download and install "+v.available,s.focus==2,!s.working&&!v.available.empty(),accent);
   button(p,168,378,492,std::string("Automatic checks: ")+(s.automatic?"On":"Off"),s.focus==3,!s.working,accent);
   button(p,168,434,492,"Previous versions",s.focus==4,!s.working&&v.updateState!=1,accent);
   button(p,168,490,492,"Cancel download",s.focus==5,s.working,accent);
   p.text(168,550,"Downloads always ask for confirmation",18,muted,492);
   button(p,168,604,492,"Back to settings",s.focus==6,!s.working,accent);
   paragraph(p,686,210,492,"Official contains stable full releases. Developer contains prereleases. These channels stay separate.",3);
   p.text(686,310,v.available.empty()?v.updateState==2?"No newer release in this channel.":"Check for an available release.":"Available: "+v.available,18,white,492);
   p.text(686,355,v.progress.empty()?v.status:v.progress,18,s.working?accent:muted,492);
   p.text(686,418,"Release notes",20,white,492);paragraph(p,686,460,492,s.notes.empty()?"Release notes appear here after checking GitHub.":s.notes,6);
  }
  t360::controllerHint(p,686,633,t360::PadA,"Select");
  t360::controllerHint(p,856,633,t360::PadB,s.working?"Cancel download":"Back");
 }
}
}
