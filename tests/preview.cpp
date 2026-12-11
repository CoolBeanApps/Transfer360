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
int main(int argc,char**argv){Model m;m.tab=argc>1?atoi(argv[1]):0;m.sidebarFocus=argc>2&&strcmp(argv[2],"sidebar")==0;m.paired=true;m.host="192.168.1.42";m.port=8100;m.destination="Hdd1:\\Transfers";m.freeBytes=126ULL*1024*1024*1024;m.remotePath="local/Downloads";m.localPath="Hdd1:\\Transfers";m.status="Ready. Choose a file or folder, then press RB to download.";m.remoteIndex=2;
 if(argc>2&&strcmp(argv[2],"google")==0){m.googleOverlay=true;m.googleLink="http://192.168.1.42:8100/connect/demo";m.googleStatus="Waiting for approval on your phone...";std::string row;while(std::getline(std::cin,row)&&!row.empty())m.googleQR.push_back(row);}
 const char*remote[]={"Applications","Home videos","Aurora update.zip","Sample footage.mp4","My music collection","Photos","Documents"};
 for(int i=0;i<7;++i){Entry e;e.name=remote[i];e.dir=i<2||i>3;e.path="local/Downloads/"+e.name;e.size=i==2?84146224:624220100;m.remote.push_back(e);}
 const char*local[]={"Apps","Backups","Downloads","Media"};for(int i=0;i<4;++i){Entry e;e.name=local[i];e.dir=true;m.local.push_back(e);}Job j;j.name="Aurora update.zip";j.size=84146224;j.done=54146224;j.speed=8243412;j.state=1;j.dest="Hdd1:\\Transfers\\Aurora update.zip";m.jobs.push_back(j);j.name="Sample footage.mp4";j.dest="Hdd1:\\Transfers\\Sample footage.mp4";j.size=624220100;j.state=0;j.done=0;m.jobs.push_back(j);Record p;std::cout<<"[\n";draw(p,m,0);std::cout<<"[\"end\"]]";}
