#include "core.h"
#include <cctype>
namespace t360 {
static const char* const keyboardPages[]={
 "1234567890" "qwertyuiop" "asdfghjkl;" "zxcvbnm,./",
 "1234567890" "QWERTYUIOP" "ASDFGHJKL:" "ZXCVBNM<>?",
 "!@#$%^&*()" "-_+=[]{}~`" "\\|\"':;<>?/" " .,@#$%^&*"
};
const char* const accentNames[]={"Mint","Ocean","Violet","Amber"};
const int fileRows=6,transferRows=4;
int keyboardColumns(const Model& m){return m.keyboard==PairingCode?3:m.keyLayout==NumberPad?4:10;}
const char* keyboardKeys(const Model& m){
 if(m.keyboard==PairingCode)return "123456789 0 ";
 if(m.keyLayout==NumberPad)return "789/" "456-" "123." "0_ @";
 return keyboardPages[m.keyLayout==Symbols?2:m.keyCaps?1:0];
}
std::string num(U64 n){char b[40];
#ifdef TRANSFER360_HOST
sprintf(b,"%llu",n);
#else
sprintf_s(b,"%I64u",n);
#endif
return b;}
std::string enc(const std::string&s){const char*h="0123456789ABCDEF";std::string o;for(size_t i=0;i<s.size();++i){unsigned char c=s[i];if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')o+=c;else{o+='%';o+=h[c>>4];o+=h[c&15];}}return o;}
int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
std::string dec(const std::string&s){std::string o;for(size_t i=0;i<s.size();++i){if(s[i]=='%'&&i+2<s.size()&&hex(s[i+1])>=0&&hex(s[i+2])>=0){o+=(char)((hex(s[i+1])<<4)|hex(s[i+2]));i+=2;}else o+=s[i];}return o;}
std::vector<std::string> split(const std::string&s,char d){std::vector<std::string> v;size_t a=0,b;while((b=s.find(d,a))!=std::string::npos){v.push_back(s.substr(a,b-a));a=b+1;}v.push_back(s.substr(a));return v;}
std::vector<Entry> parseEntries(const std::string&t){std::vector<Entry> out;std::vector<std::string> lines=split(t,'\n');for(size_t i=0;i<lines.size();++i){std::vector<std::string> c=split(lines[i],'\t');if(c.size()!=5||(c[0]!="f"&&c[0]!="d"))continue;Entry e;e.dir=c[0]=="d";e.name=dec(c[1]);e.path=dec(c[3]);e.etag=c[4];
#ifdef TRANSFER360_HOST
e.size=strtoull(c[2].c_str(),NULL,10);
#else
e.size=_strtoui64(c[2].c_str(),NULL,10);
#endif
out.push_back(e);}return out;}
std::string bytes(U64 n){const char*units[]={"B","KB","MB","GB","TB"};int u=0;double v=(double)n;while(v>=1024&&u<4){v/=1024;++u;}char b[64];sprintf(b,u?"%.1f %s":"%.0f %s",v,units[u]);return b;}
std::string parent(const std::string&p,char sep){size_t pos=p.find_last_of(sep);if(pos==std::string::npos)return "";if(sep=='\\'&&pos<=p.find(':')+1)return p.substr(0,p.find(':')+1);return p.substr(0,pos);}
U64 hash64(const std::string&s){U64 h=(U64)1469598103934665603ULL;for(size_t i=0;i<s.size();++i){h^=(unsigned char)s[i];h*=(U64)1099511628211ULL;}return h;}
std::string hashText(const std::string&s){char b[24];
#ifdef TRANSFER360_HOST
sprintf(b,"%016llx",hash64(s));
#else
sprintf_s(b,"%016I64x",hash64(s));
#endif
return b;}
std::string safeName(const std::string&original){std::string s;bool changed=false;for(size_t i=0;i<original.size();++i){unsigned char c=original[i];if(c<32||c>=127||std::string("<>:\"/\\|?*+=,;[]").find(c)!=std::string::npos){s+='_';changed=true;}else s+=c;}while(!s.empty()&&(s[s.size()-1]=='.'||s[s.size()-1]==' ')){s.erase(s.size()-1);changed=true;}if(s.empty()||s=="."||s=="..")s="file",changed=true;if(s.size()>42||changed){std::string ext;size_t dot=s.find_last_of('.');if(dot!=std::string::npos&&dot>0&&s.size()-dot<=9){ext=s.substr(dot);s=s.substr(0,dot);}std::string tag="_"+hashText(original).substr(0,10);size_t max=42-tag.size()-ext.size();if(s.size()>max)s.resize(max);s+=tag+ext;}return s;}
std::string safeRelative(const std::string&p){std::vector<std::string> c=split(p,'/');std::string out;for(size_t i=0;i<c.size();++i){if(c[i].empty()||c[i]=="."||c[i]=="..")return "";if(!out.empty())out+='\\';out+=safeName(c[i]);}return out;}
std::string partialName(const std::string&s){return "T3_"+hashText(s)+".part";}
std::string jobLabel(int s){const char*labels[]={"Queued","Downloading","Paused","Complete","Failed","Canceled"};return s>=0&&s<6?labels[s]:"Unknown";}
bool validAddress(const std::string&t,std::string&host,int&port){std::string s=t;if(s.compare(0,7,"http://")==0)s.erase(0,7);while(!s.empty()&&s[s.size()-1]=='/')s.erase(s.size()-1);size_t colon=s.find(':');std::string h=s.substr(0,colon);int p=8100;if(colon!=std::string::npos){std::string tail=s.substr(colon+1);if(tail.empty()||tail.find_first_not_of("0123456789")!=std::string::npos)return false;p=atoi(tail.c_str());}std::vector<std::string> a=split(h,'.');if(a.size()!=4||p<1||p>65535)return false;for(size_t i=0;i<4;++i){if(a[i].empty()||a[i].size()>3||a[i].find_first_not_of("0123456789")!=std::string::npos||atoi(a[i].c_str())>255)return false;}host=h;port=p;return true;}
int Stick::update(int x,int y,unsigned long now){const int enter=19000,release=12500;int dir=0,ax=abs(x),ay=abs(y);if(last&&std::max(ax,ay)<release)last=0;if(std::max(ax,ay)>=enter){if(ax>ay)dir=x<0?3:4;else dir=y>0?1:2;}if(!dir){if(!last)return 0;return 0;}if(dir!=last){last=dir;since=now;next=now+400;return dir;}if((long)(now-next)>=0){next=now+150;return dir;}return 0;}
bool enterPage(Model& m) {
 if(!m.sidebarFocus)return false;
 m.sidebarFocus=false;
 return true;
}
bool applyAccent(Model& m){
 if(m.panel!=AccentPicker)return false;
 const bool changed=m.accent!=m.colorFocus;
 m.accent=m.colorFocus;
 m.panel=NoPanel;
 return changed;
}
int sidebarTab(int position){const int order[]={2,0,1,3};return order[std::max(0,std::min(3,position))];}
int sidebarPosition(int tab){for(int i=0;i<4;++i)if(sidebarTab(i)==tab)return i;return 0;}
bool navigate(Model& m,int d) {
 if(m.xbbm.page&&m.updateDialog!=1&&m.updateDialog!=4){XBBM::navigate(m.xbbm,d);return false;}
 if(m.updateDialog)return false;
 if(m.quitConfirm)return false;
 if(m.googleOverlay)return false;
 if(m.keyboard){
  const int columns=keyboardColumns(m), count=columns*4;
  if(d==1)m.keyIndex=(m.keyIndex+count-columns)%count;
  if(d==2)m.keyIndex=(m.keyIndex+columns)%count;
  if(d==3)m.keyIndex=(m.keyIndex/columns)*columns+(m.keyIndex+columns-1)%columns;
  if(d==4)m.keyIndex=(m.keyIndex/columns)*columns+(m.keyIndex+1)%columns;
  return false;
 }
 if(m.panel==AccentPicker){
  if(d==1)m.colorFocus=std::max((int)Mint,m.colorFocus-1);
  if(d==2)m.colorFocus=std::min((int)Amber,m.colorFocus+1);
  return false;
 }
 if(m.panel==SavedServers){
  if(d==1&&m.serverIndex>0)--m.serverIndex;
  if(d==2&&m.serverIndex+1<(int)m.servers.size())++m.serverIndex;
  return false;
 }
 if(m.panel!=NoPanel)return false;
 if(m.companionOpen){
  if(d==1&&m.companionIndex>BridgeAddressField)--m.companionIndex;
  if(d==2&&m.companionIndex<GoogleButton)++m.companionIndex;
  return false;
 }
 if(m.sidebarFocus){
  int pos=sidebarPosition(m.tab);
  if(d==1&&pos>0)m.tab=sidebarTab(pos-1);
  if(d==2&&pos<3)m.tab=sidebarTab(pos+1);
  if(d==4)enterPage(m);
  return false;
 }
 if(m.tab==0){
  if(d==3){if(m.pane==0)m.sidebarFocus=true;else m.pane=0;}
  if(d==4)m.pane=1;
  int& index=m.pane?m.localIndex:m.remoteIndex;
  int count=(int)(m.pane?m.local.size():m.remote.size());
  if(d==1&&index>0)--index;
  if(d==2&&index<count-1)++index;
 }else if(m.tab==1){
  if(d==3)m.sidebarFocus=true;
  if(d==1&&m.queueIndex>=0)--m.queueIndex;
  if(d==2&&m.queueIndex<(int)m.jobs.size()-1)++m.queueIndex;
 }else if(m.tab==2){
  if(d==1&&m.connectionIndex>AddressField)--m.connectionIndex;
  if(d==2&&m.connectionIndex<SavedServersButton)++m.connectionIndex;
  if(d==3)m.sidebarFocus=true;
 }else{
  const int row=m.settingsIndex%3;
  if(d==1&&row>0)--m.settingsIndex;
  if(d==2&&row<2)++m.settingsIndex;
  if(d==3){if(m.settingsIndex>=AppUpdates)m.settingsIndex-=3;else m.sidebarFocus=true;}
  if(d==4&&m.settingsIndex<AppUpdates)m.settingsIndex+=3;
 }
 return false;
}

Model makeFrameModel(const Model&s){
 Model m;
 m.host=s.host;m.remotePath=s.remotePath;m.localPath=s.localPath;m.destination=s.destination;m.status=s.status;
 m.serverAddress=s.serverAddress;m.serverUser=s.serverUser;m.signedInAddress=s.signedInAddress;m.signedInUser=s.signedInUser;m.passwordSet=s.passwordSet;
 m.servers=s.servers;m.serverIndex=s.serverIndex;m.panel=s.panel;
 m.direct=s.direct;m.smbConnected=s.smbConnected;m.companionOpen=s.companionOpen;m.companionIndex=s.companionIndex;
 m.port=s.port;m.tab=s.tab;m.pane=s.pane;m.connectionIndex=s.connectionIndex;m.settingsIndex=s.settingsIndex;m.accent=s.accent;
 m.busy=s.busy;m.paired=s.paired;m.pauseAll=s.pauseAll;m.quitConfirm=s.quitConfirm;m.sidebarFocus=s.sidebarFocus;m.freeBytes=s.freeBytes;
 m.keyboard=s.keyboard;m.keyIndex=s.keyIndex;m.keyLayout=s.keyLayout;m.keyCaps=s.keyCaps;m.passwordVisible=s.passwordVisible;
 m.cursor=s.cursor;m.input=s.input;m.keyboardError=s.keyboardError;m.totalJobs=(int)s.jobs.size();m.totalActive=0;
 m.googleOverlay=s.googleOverlay;m.googleLink=s.googleLink;m.googleStatus=s.googleStatus;m.googleQR=s.googleQR;
 m.updateState=s.updateState;m.updateVersion=s.updateVersion;
 m.updateDialog=s.updateDialog;m.updateProgress=s.updateProgress;
 m.reportState=s.reportState;m.reportId=s.reportId;m.reportLink=s.reportLink;m.reportQR=s.reportQR;
 m.colorFocus=s.colorFocus;m.xbbm=s.xbbm;m.reportDate=s.reportDate;m.reportPhoneSaved=s.reportPhoneSaved;m.reportTxtSaved=s.reportTxtSaved;
 for(size_t i=0;i<s.jobs.size();++i)if(s.jobs[i].state==0||s.jobs[i].state==1)++m.totalActive;
 int start=std::max(0,s.remoteIndex-fileRows+1);
 for(int i=start;i<(int)s.remote.size()&&i<start+fileRows;++i)m.remote.push_back(s.remote[i]);
 m.remoteIndex=s.remoteIndex-start;
 start=std::max(0,s.localIndex-fileRows+1);
 for(int i=start;i<(int)s.local.size()&&i<start+fileRows;++i)m.local.push_back(s.local[i]);
 m.localIndex=s.localIndex-start;
 start=std::max(0,s.queueIndex-transferRows+1);
 for(int i=start;i<(int)s.jobs.size()&&i<start+transferRows;++i){
  const Job& j=s.jobs[i];Job view;
  view.name=j.name;view.error=j.error;view.phase=j.phase;view.state=j.state;view.size=j.size;view.done=j.done;view.speed=j.speed;
  m.jobs.push_back(view);
 }
 m.queueIndex=s.queueIndex-start;
 return m;
}

float controllerIcon(Painter& p,float x,float y,ControllerButton button){
 const unsigned light=0xffe2eaf1,ink=0xff13212c;
 if(button<=PadY){
  const unsigned colors[]={0xff1a753f,0xffb32d36,0xff236cb1,0xff8c6500};
  p.box(x,y,26,26,colors[button],13);
  p.text(x+7,y+2,std::string(1,"ABXY"[button]),18,0xffffffff,15);
  return 26;
 }
 if(button==PadStart||button==PadBack){
  p.box(x,y+4,30,18,light,9);
  for(int i=0;i<8;++i){
   const float h=10.0f-i;
   p.box(button==PadStart?x+12+i:x+17-i,y+13-h/2,1,h,ink);
  }
  return 30;
 }
 if(button==PadLS||button==PadRS){
  p.box(x+3,y+19,22,5,light,2);
  p.box(x+6,y+1,16,20,light,8);
  p.text(x+9,y+1,button==PadLS?"L":"R",16,ink,13);
  return 28;
 }
 p.box(x,y+4,34,19,light,5);
 p.text(x+7,y+4,button==PadLB?"LB":button==PadRB?"RB":"LT",16,ink,24);
 return 34;
}
void controllerHint(Painter& p,float x,float y,ControllerButton button,const std::string& label){
 const float iconWidth=controllerIcon(p,x,y,button);
 p.text(x+iconWidth+8,y+2,label,18,0xffc0cfdd,220);
}

}
