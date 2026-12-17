#include "core.h"
#include <iostream>
#include <cstring>
using namespace t360;
std::string esc(const std::string&s){std::string out;for(size_t i=0;i<s.size();++i){unsigned char c=s[i];if(c=='"'||c=='\\'){out+='\\';out+=c;}else if(c<32){char b[8];sprintf(b,"\\u%04x",c);out+=b;}else out+=c;}return out;}
struct Record:Painter{
 void box(float x,float y,float w,float h,unsigned c,float r=0){std::cout<<"[\"box\","<<x<<","<<y<<","<<w<<","<<h<<","<<c<<","<<r<<"],\n";}
 void text(float x,float y,const std::string&s,float size,unsigned c,float w=10000){std::cout<<"[\"text\","<<x<<","<<y<<",\""<<esc(s)<<"\","<<size<<","<<c<<","<<w<<"],\n";}
 void line(float x,float y,float x2,float y2,unsigned c,float w=2){std::cout<<"[\"line\","<<x<<","<<y<<","<<x2<<","<<y2<<","<<c<<","<<w<<"],\n";}
};
int main(int argc,char**argv){Model m;m.tab=argc>1?atoi(argv[1]):0;m.sidebarFocus=argc>2&&strcmp(argv[2],"sidebar")==0;m.paired=true;m.host="192.168.1.42";m.port=8100;m.destination="Hdd1:\\Transfers";m.freeBytes=126ULL*1024*1024*1024;m.smbConnected=true;m.remotePath="Media/Downloads";m.localPath="Hdd1:\\Transfers";m.remoteIndex=2;
 if(m.tab==2){m.smbConnected=false;m.serverAddress="nas.home/Media";m.serverUser="media";}
 if(argc>2&&strcmp(argv[2],"saved")==0){m.panel=SavedServers;m.servers.push_back(ServerProfile("nas.home/Media","media"));m.servers.push_back(ServerProfile("192.168.1.42/Backups","download"));}
 if(argc>2&&strcmp(argv[2],"smb-help")==0)m.panel=SmbHelp;
 if(argc>2&&strcmp(argv[2],"accent")==0){m.panel=AccentPicker;m.settingsIndex=Appearance;m.colorFocus=Ocean;}
 if(argc>2&&strcmp(argv[2],"keyboard")==0){m.keyboard=ServerPassword;m.connectionIndex=PasswordField;m.input="**********";m.cursor=10;m.keyIndex=29;}
 if(argc>2&&strcmp(argv[2],"numpad")==0){m.keyboard=ServerAddress;m.keyLayout=NumberPad;m.input="192.168.1.42";m.cursor=m.input.size();m.keyIndex=10;}
 if(argc>2&&strcmp(argv[2],"google")==0){m.googleOverlay=true;m.googleLink="http://192.168.1.42:8100/connect/demo";m.googleStatus="Waiting for approval on your phone...";m.googleQR=XBBM::qr(m.googleLink);}
 if(argc>2&&strcmp(argv[2],"report")==0){m.xbbm.page=XBBM::Report;m.xbbm.focus=3;m.reportState=3;m.reportId=std::string(32,'a');XBBM::Config c("Transfer360",TRANSFER360_VERSION,"CoolBeanApps/Transfer360","https://example.invalid");m.reportLink=XBBM::phoneUrl(c,m.reportId,"2026-12-12");m.reportQR=XBBM::qr(m.reportLink);m.status="Scan the QR on your phone and describe the issue.";}
 if(argc>2&&(strcmp(argv[2],"updates")==0||strcmp(argv[2],"history")==0)){m.xbbm.page=strcmp(argv[2],"updates")==0?XBBM::Updates:XBBM::History;m.xbbm.focus=1;m.updateState=3;m.updateVersion="0.4.0-dev.1";m.status="A GitHub update is available.";m.xbbm.notes="Direct SMB sign-in, a simpler connection screen and more room around files and controls.";XBBM::Release r;r.version="0.2.2-dev.1";r.notes="GitHub update installation and private bug reports.";m.xbbm.history.push_back(r);r.version="0.2.2-dev.2";m.xbbm.history.push_back(r);}
 if(argc>2&&strcmp(argv[2],"update-confirm")==0){m.xbbm.page=XBBM::Updates;m.updateState=3;m.updateVersion="0.4.0-dev.1";m.updateDialog=1;m.status="Confirm the update to continue.";}
 const char*remote[]={"Applications","Home videos","Aurora update.zip","Sample footage.mp4","My music collection","Photos","Documents"};
 for(int i=0;i<7;++i){Entry e;e.name=remote[i];e.dir=i<2||i>3;e.path="Media/Downloads/"+e.name;e.size=i==2?84146224:624220100;m.remote.push_back(e);}
 const char*local[]={"Apps","Backups","Downloads","Media"};for(int i=0;i<4;++i){Entry e;e.name=local[i];e.dir=true;m.local.push_back(e);}Job j;j.name="Aurora update.zip";j.size=84146224;j.done=54146224;j.speed=8243412;j.state=1;j.dest="Hdd1:\\Transfers\\Aurora update.zip";m.jobs.push_back(j);j.name="Sample footage.mp4";j.dest="Hdd1:\\Transfers\\Sample footage.mp4";j.size=624220100;j.state=0;j.done=0;m.jobs.push_back(j);Record p;std::cout<<"[\n";draw(p,m,0);std::cout<<"[\"end\"]]";}
