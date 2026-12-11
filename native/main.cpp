#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef TRANSFER360_RUNTIME_TEST
#include "../tests/runtime/platform_shim.h"
#else
#include <xtl.h>
#include <d3dx9.h>
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif
#include "core.h"
#include "font_data.h"
#include <cstdarg>
#include <cstring>
#include <stdexcept>
using namespace t360;
struct KSTRING { USHORT Length,MaximumLength; PCHAR Buffer; };
extern "C" int ObCreateSymbolicLink(KSTRING*,KSTRING*);
static CRITICAL_SECTION modelLock,logLock;
struct Lock { CRITICAL_SECTION* p; Lock(CRITICAL_SECTION&v):p(&v){EnterCriticalSection(p);} ~Lock(){LeaveCriticalSection(p);} };
static Model model;
static volatile LONG quitting=0;
static bool exitNow=false;
static HANDLE ioWake=NULL;
static volatile LONG ioStopping=0;
static unsigned long saveRevision=0,completedSaveRevision=0;
static std::vector<std::string> pendingLogs;
struct Command {int type;std::string value,extra;Command(int t,const std::string&v="",const std::string&e=""):type(t),value(v),extra(e){} };
static std::vector<Command> commands;
static void logText(const std::string&s){
 // Producers only append to memory. The I/O worker owns all log-file access.
 {Lock l(logLock);if(pendingLogs.size()>=256)pendingLogs.erase(pendingLogs.begin());pendingLogs.push_back(num((U64)GetTickCount())+" "+s+"\r\n");}
 if(ioWake)SetEvent(ioWake);
}
static void status(const std::string&s){ {Lock l(modelLock);model.status=s;}logText(s);}
static U64 uint64(const std::string&s){return _strtoui64(s.c_str(),NULL,10);}
static std::string readSmall(const std::string&p){FILE*f=fopen(p.c_str(),"rb");if(!f)return "";std::string s;char b[4096];size_t n;while((n=fread(b,1,sizeof(b),f))>0&&s.size()<16*1024*1024)s.append(b,n);fclose(f);return s;}
static bool writeSmall(const std::string&p,const std::string&s){FILE*f=fopen(p.c_str(),"wb");if(!f)return false;bool ok=fwrite(s.data(),1,s.size(),f)==s.size();if(fflush(f))ok=false;fclose(f);return ok;}
static void saveLocked(){
 // Callers hold modelLock. Never touch storage or the CRT file API here.
 ++saveRevision;
 if(ioWake)SetEvent(ioWake);
}
static bool replaceStateFile(const std::string&temp,const std::string&dest,const std::string&backup){
 bool had=GetFileAttributes(dest.c_str())!=INVALID_FILE_ATTRIBUTES;
 DeleteFile(backup.c_str());
 if(had&&!MoveFile(dest.c_str(),backup.c_str()))return false;
 if(MoveFile(temp.c_str(),dest.c_str()))return true;
 if(had)MoveFile(backup.c_str(),dest.c_str());
 return false;
}
static bool persistState(const Model&m){
 std::string cfg=enc(m.host)+"\t"+num((U64)m.port)+"\t"+enc(m.key)+"\t"+enc(m.destination)+"\t"+num((U64)m.accent)+"\n";
 if(!writeSmall("D:\\transfer360.cfg.new",cfg)||!replaceStateFile("D:\\transfer360.cfg.new","D:\\transfer360.cfg","D:\\transfer360.cfg.backup"))return false;
 std::string queue;
 for(size_t i=0;i<m.jobs.size();++i){const Job&j=m.jobs[i];queue+=enc(j.name)+"\t"+enc(j.path)+"\t"+j.etag+"\t"+num(j.size)+"\t"+enc(j.dest)+"\t"+enc(j.host)+"\t"+num((U64)j.port)+"\t"+enc(j.key)+"\t"+num((U64)j.state)+"\n";}
 return writeSmall("D:\\transfer360-queue.new",queue)&&replaceStateFile("D:\\transfer360-queue.new","D:\\transfer360-queue.txt","D:\\transfer360-queue.backup");
}
static void writeLogLines(const std::vector<std::string>&lines){
 if(lines.empty())return;
 FILE*f=fopen("D:\\transfer360.log","ab");if(!f)return;
 fseek(f,0,SEEK_END);
 if(ftell(f)>1024*1024){fclose(f);DeleteFile("D:\\transfer360.old.log");MoveFile("D:\\transfer360.log","D:\\transfer360.old.log");f=fopen("D:\\transfer360.log","wb");if(!f)return;}
 for(size_t i=0;i<lines.size();++i)fwrite(lines[i].data(),1,lines[i].size(),f);
 fflush(f);fclose(f);
}
static DWORD WINAPI ioWorker(void*){
 for(;;){
  Model saved;unsigned long revision=0;bool dirty=false;
  {Lock l(modelLock);revision=saveRevision;dirty=revision!=completedSaveRevision;if(dirty){saved.host=model.host;saved.port=model.port;saved.key=model.key;saved.destination=model.destination;saved.accent=model.accent;saved.jobs=model.jobs;}}
  std::vector<std::string>logs;
  {Lock l(logLock);logs.swap(pendingLogs);}
  // Both locks are released before ANY file operations, including diagnostics.
  writeLogLines(logs);
  if(dirty){bool ok=persistState(saved);Lock l(modelLock);completedSaveRevision=revision;if(!ok)model.status="Error: Could not save settings or queue. Check app storage space and permissions.";}
  bool clean,empty;
  {Lock l(modelLock);clean=saveRevision==completedSaveRevision;}
  {Lock l(logLock);empty=pendingLogs.empty();}
  if(ioStopping&&clean&&empty)break;
  if(ioWake)WaitForSingleObject(ioWake,100);else Sleep(100);
 }
 return 0;
}
static void load(){
 std::string cfg=readSmall("D:\\transfer360.cfg");
 std::vector<std::string>v=split(cfg,'\t');
 if(v.size()<5)v=split(readSmall("D:\\transfer360.cfg.backup"),'\t');
 if(v.size()>=5){model.host=dec(v[0]);model.port=atoi(v[1].c_str());model.key=dec(v[2]);model.destination=dec(v[3]);model.accent=std::max(0,atoi(v[4].c_str()))%4;model.paired=!model.key.empty();}
 // An empty existing queue is valid. Do not resurrect its older backup.
 std::string saved=GetFileAttributes("D:\\transfer360-queue.txt")!=INVALID_FILE_ATTRIBUTES?readSmall("D:\\transfer360-queue.txt"):readSmall("D:\\transfer360-queue.backup");
 std::vector<std::string>lines=split(saved,'\n');int recovered=0;
 for(size_t i=0;i<lines.size()&&i<10000;++i){v=split(lines[i],'\t');if(v.size()!=9)continue;Job j;j.name=dec(v[0]);j.path=dec(v[1]);j.etag=v[2];j.size=uint64(v[3]);j.dest=dec(v[4]);j.host=dec(v[5]);j.port=atoi(v[6].c_str());j.key=dec(v[7]);j.state=atoi(v[8].c_str());if(j.state==0||j.state==1){j.state=2;++recovered;}if(j.state==3)j.done=j.size;model.jobs.push_back(j);}
 if(recovered){model.status="Recovered downloads are paused. Open Transfers and press A to resume one.";logText("Recovery: paused "+num((U64)recovered)+" unfinished downloads");}
}
static int jobIndex(const Job&j){for(size_t i=0;i<model.jobs.size();++i)if(model.jobs[i].path==j.path&&model.jobs[i].dest==j.dest&&model.jobs[i].host==j.host&&model.jobs[i].port==j.port)return (int)i;return -1;}
static std::string winError(const char*what){return std::string(what)+" (error "+num((U64)GetLastError())+")";}
static void makeDirs(const std::string&path){for(size_t i=path.find(':')+2;i<=path.size();++i)if(i==path.size()||path[i]=='\\'){std::string sub=path.substr(0,i);if(!CreateDirectory(sub.c_str(),NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)throw std::runtime_error(winError("Cannot create destination folder"));}}
static bool exists(const std::string&p){return GetFileAttributes(p.c_str())!=INVALID_FILE_ATTRIBUTES;}
static void mountDrive(const char*name,const char*target){std::string alias=std::string("\\??\\")+name;KSTRING a={(USHORT)alias.size(),(USHORT)(alias.size()+1),(PCHAR)alias.c_str()};KSTRING b={(USHORT)strlen(target),(USHORT)(strlen(target)+1),(PCHAR)target};ObCreateSymbolicLink(&a,&b);}
static bool entryOrder(const Entry&a,const Entry&b){if(a.dir!=b.dir)return a.dir;return _stricmp(a.name.c_str(),b.name.c_str())<0;}
static void localList(const std::string&path){std::vector<Entry> v;if(path.empty()){const char*drives[]={"Hdd1:","Usb0:","Usb1:","Usb2:","D:"};const char*names[]={"Internal hard drive","USB storage 1","USB storage 2","USB storage 3","App storage"};for(int i=0;i<5;++i){std::string root=std::string(drives[i])+"\\";if(exists(root)){Entry e;e.name=names[i];e.path=drives[i];e.dir=true;v.push_back(e);}}}else{WIN32_FIND_DATA d;HANDLE f=FindFirstFile((path+"\\*").c_str(),&d);if(f!=INVALID_HANDLE_VALUE){do{if(!strcmp(d.cFileName,".")||!strcmp(d.cFileName,".."))continue;Entry e;e.name=d.cFileName;e.path=path+"\\"+e.name;e.dir=(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;e.size=((U64)d.nFileSizeHigh<<32)|d.nFileSizeLow;v.push_back(e);}while(FindNextFile(f,&d)&&v.size()<10000);FindClose(f);}std::sort(v.begin(),v.end(),entryOrder);}std::string destination;{Lock l(modelLock);destination=model.destination;}ULARGE_INTEGER free,total,left;bool haveFree=!destination.empty()&&GetDiskFreeSpaceEx((destination.substr(0,destination.find(':')+1)+"\\").c_str(),&free,&total,&left);{Lock l(modelLock);model.local=v;model.localPath=path;model.localIndex=0;if(haveFree)model.freeBytes=free.QuadPart;}}
static bool transferAllowed(const Job&j);
struct TransferCanceled {};
struct Http {
 SOCKET sock;int code;U64 length;std::string etag,range;const Job*owner;DWORD timeoutMs;
 Http(const Job*j=NULL):sock(INVALID_SOCKET),code(0),length(0),owner(j),timeoutMs(20000){}
 ~Http(){if(sock!=INVALID_SOCKET)closesocket(sock);}
 void check(){if(quitting||(owner&&!transferAllowed(*owner)))throw TransferCanceled();}
 void waitReady(bool writing,DWORD started){
  for(;;){check();if(GetTickCount()-started>=timeoutMs)throw std::runtime_error(writing?"Network send timed out":"Server stopped responding. Press A to retry.");
   fd_set ready,errors;FD_ZERO(&ready);FD_ZERO(&errors);FD_SET(sock,&ready);FD_SET(sock,&errors);timeval tick={0,100000};
   int rc=select(0,writing?NULL:&ready,writing?&ready:NULL,&errors,&tick);
   if(rc<0)throw std::runtime_error("Network poll failed (error "+num((U64)WSAGetLastError())+")");
   if(rc>0&&FD_ISSET(sock,&errors))throw std::runtime_error("Socket connection failed");
   if(rc>0&&FD_ISSET(sock,&ready))return;
  }
 }
 int readAt(char*buffer,int size,DWORD started){
  for(;;){waitReady(false,started);int n=recv(sock,buffer,size,0);if(n>=0)return n;int e=WSAGetLastError();if(e!=WSAEWOULDBLOCK&&e!=WSAEINTR)throw std::runtime_error("Network receive failed (error "+num((U64)e)+")");Sleep(1);}
 }
 int read(char*buffer,int size){return readAt(buffer,size,GetTickCount());}
 void open(const std::string&host,int port,const std::string&path,const std::string&key="",U64 offset=0,const std::string&expected=""){
  check();sock=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(sock==INVALID_SOCKET)throw std::runtime_error("Cannot create network socket");BOOL insecure=TRUE;if(setsockopt(sock,SOL_SOCKET,0x5801,(const char*)&insecure,sizeof(insecure))==SOCKET_ERROR)throw std::runtime_error("Cannot enable LAN socket");
  int receiveBuffer=32*1024;setsockopt(sock,SOL_SOCKET,SO_RCVBUF,(const char*)&receiveBuffer,sizeof(receiveBuffer));
  u_long nonblock=1;if(ioctlsocket(sock,FIONBIO,&nonblock)==SOCKET_ERROR)throw std::runtime_error("Cannot enable nonblocking network I/O");
  sockaddr_in addr;ZeroMemory(&addr,sizeof(addr));addr.sin_family=AF_INET;addr.sin_port=htons((u_short)port);addr.sin_addr.s_addr=inet_addr(host.c_str());
  int connected=connect(sock,(sockaddr*)&addr,sizeof(addr));
  if(connected==SOCKET_ERROR)waitReady(true,GetTickCount());
  std::string request="GET "+path+" HTTP/1.1\r\nHost: "+host+":"+num((U64)port)+"\r\nConnection: close\r\nUser-Agent: Transfer360/" TRANSFER360_VERSION "\r\n";
  if(!key.empty())request+="X-Transfer360-Key: "+key+"\r\n";
  if(offset)request+="Range: bytes="+num(offset)+"-\r\n";
  if(!expected.empty()&&expected!="-")request+="If-Match: "+expected+"\r\n";
  request+="\r\n";size_t sent=0;DWORD started=GetTickCount();
  while(sent<request.size()){waitReady(true,started);int n=send(sock,request.c_str()+sent,(int)(request.size()-sent),0);if(n>0)sent+=n;else if(n==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK)Sleep(1);else throw std::runtime_error("Network send failed");}
  std::string header;char ch;started=GetTickCount();
  while(header.size()<16384){if(readAt(&ch,1,started)!=1)throw std::runtime_error("Server closed before its response");header+=ch;if(header.size()>=4&&header.substr(header.size()-4)=="\r\n\r\n")break;}
  if(header.size()>=16384)throw std::runtime_error("Server response header too large");
  std::vector<std::string>rows=split(header,'\n');
  if(rows.empty()||sscanf(rows[0].c_str(),"HTTP/%*d.%*d %d",&code)!=1)throw std::runtime_error("Invalid server response");
  bool hasLength=false;
  for(size_t i=1;i<rows.size();++i){std::string line=rows[i];if(!line.empty()&&line[line.size()-1]=='\r')line.erase(line.size()-1);size_t colon=line.find(':');if(colon==std::string::npos)continue;std::string name=line.substr(0,colon),value=line.substr(colon+1);while(!value.empty()&&value[0]==' ')value.erase(0,1);if(!_stricmp(name.c_str(),"Content-Length")){length=uint64(value);hasLength=true;}if(!_stricmp(name.c_str(),"ETag"))etag=value;if(!_stricmp(name.c_str(),"Content-Range"))range=value;}
  if(!hasLength)throw std::runtime_error("Server did not provide a file size");
  if(code!=200&&code!=206){std::string error=body(16384);throw std::runtime_error("HTTP "+num((U64)code)+": "+error.substr(0,220));}
 }
 std::string body(size_t cap=4*1024*1024){if(length>cap)throw std::runtime_error("Server result is too large. Choose a smaller folder.");std::string out;std::vector<char>buffer(8192);while(out.size()<length){int n=read(&buffer[0],(int)std::min((U64)buffer.size(),length-out.size()));if(n<=0)throw std::runtime_error("Incomplete response from server");out.append(&buffer[0],n);}return out;}
};
static void enqueueCommand(int t,const std::string&v="",const std::string&e=""){Lock l(modelLock);commands.push_back(Command(t,v,e));model.busy=true;if(t==10)model.updateState=1;}
static void discover(){SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==INVALID_SOCKET)throw std::runtime_error("Could not start local discovery");BOOL yes=TRUE;setsockopt(s,SOL_SOCKET,0x5801,(char*)&yes,sizeof(yes));setsockopt(s,SOL_SOCKET,SO_BROADCAST,(char*)&yes,sizeof(yes));int timeout=700;setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout));sockaddr_in dest;ZeroMemory(&dest,sizeof(dest));dest.sin_family=AF_INET;dest.sin_port=htons(8101);dest.sin_addr.s_addr=INADDR_BROADCAST;bool found=false;for(int attempt=0;attempt<4&&!found;++attempt){const char*q="TRANSFER360_DISCOVER_V1";sendto(s,q,(int)strlen(q),0,(sockaddr*)&dest,sizeof(dest));DWORD until=GetTickCount()+700;while((LONG)(GetTickCount()-until)<0){char buffer[512];sockaddr_in from;int fromlen=sizeof(from);int n=recvfrom(s,buffer,sizeof(buffer)-1,0,(sockaddr*)&from,&fromlen);if(n<=0)break;buffer[n]=0;std::vector<std::string> v=split(buffer,'\t');if(v.size()<3||v[0]!="TRANSFER360")continue;int port=atoi(v[1].c_str());if(port<1||port>65535)continue;Lock l(modelLock);DWORD ip=ntohl(from.sin_addr.s_addr);char ipText[32];sprintf_s(ipText,"%u.%u.%u.%u",(ip>>24)&255,(ip>>16)&255,(ip>>8)&255,ip&255);std::string host=ipText;if(model.host!=host||model.port!=port){model.key="";model.paired=false;}model.host=host;model.port=port;model.serverName=v[2].substr(0,v[2].find_first_of("\r\n"));saveLocked();found=true;break;}}closesocket(s);if(!found)throw std::runtime_error("No server found. Open the ZimaOS companion, or use Enter server IP.");status("Server found. Enter the six-digit pairing code from its dashboard.");}
static void remoteList(const std::string&path){Model m;{Lock l(modelLock);m=model;}Http h;h.open(m.host,m.port,"/api/list?path="+enc(path),m.key);std::vector<Entry> entries=parseEntries(h.body());Lock l(modelLock);model.remote=entries;model.remotePath=path;model.remoteIndex=0;model.status="Choose a file or folder, then press RB to download.";}
static void refreshFiles(){
 Model before;{Lock l(modelLock);before=model;}
 std::string selectedRemote,selectedLocal;
 if(before.remoteIndex>=0&&before.remoteIndex<(int)before.remote.size())selectedRemote=before.remote[before.remoteIndex].path;
 if(before.localIndex>=0&&before.localIndex<(int)before.local.size())selectedLocal=before.local[before.localIndex].path;
 localList(before.localPath);
 if(before.paired)remoteList(before.remotePath);
 Lock l(modelLock);
 if(model.remotePath==before.remotePath)for(size_t i=0;i<model.remote.size();++i)if(model.remote[i].path==selectedRemote){model.remoteIndex=(int)i;break;}
 if(model.localPath==before.localPath)for(size_t i=0;i<model.local.size();++i)if(model.local[i].path==selectedLocal){model.localIndex=(int)i;break;}
 model.status="Files and storage refreshed. RB downloads the selected server item.";
}
static void queueFiles(const std::string&path,const std::string&name,bool folder){
 Model before;{Lock l(modelLock);before=model;}
 if(before.destination.empty())throw std::runtime_error("Choose an Xbox destination folder first. Press Y in the right pane.");
 std::vector<Entry>list;
 if(folder){Http h;h.open(before.host,before.port,"/api/manifest?path="+enc(path),before.key);list=parseEntries(h.body());}
 else for(size_t i=0;i<before.remote.size();++i)if(before.remote[i].path==path){list.push_back(before.remote[i]);break;}
 int added=0,unsupported=0;
 for(size_t i=0;i<list.size();++i){
  if(quitting)throw TransferCanceled();
  if(i&&i%16==0)Sleep(1);
  const Entry&e=list[i];if(e.dir)continue;
  if(e.size>0xffffffffULL){++unsupported;continue;}
  Job j;j.name=e.name;j.path=e.path;j.etag=e.etag;j.size=e.size;j.host=before.host;j.port=before.port;j.key=before.key;
  std::string relative=safeRelative(e.name);if(relative.empty()){++unsupported;continue;}
  j.dest=before.destination+"\\"+relative;if(j.dest.size()>235){++unsupported;continue;}
  // Commit one entry at a time so large folder jobs cannot monopolize UI state.
  Lock l(modelLock);int prior=jobIndex(j);
  if(prior>=0){if(model.jobs[prior].state==4||model.jobs[prior].state==5){model.jobs[prior].state=0;model.jobs[prior].error="";++added;}continue;}
  if(model.jobs.size()>=10000){unsupported+=(int)(list.size()-i);break;}
  bool collision=false;for(size_t k=0;k<model.jobs.size();++k)if(!_stricmp(model.jobs[k].dest.c_str(),j.dest.c_str())&&model.jobs[k].path!=j.path){collision=true;break;}
  if(collision){++unsupported;continue;}
  model.jobs.push_back(j);++added;
 }
 {Lock l(modelLock);saveLocked();model.status=num((U64)added)+" files queued"+(unsupported?". "+num((U64)unsupported)+" skipped: size, path, name conflict, or 10000-entry queue limit.":".");}
}
static void checkUpdates(){Model m;{Lock l(modelLock);m=model;}if(!m.paired)throw std::runtime_error("Pair the companion before checking updates");Http h;h.open(m.host,m.port,"/api/update?version=" TRANSFER360_VERSION,m.key);std::vector<std::string> fields=split(h.body(128),'\t');if(fields.size()!=2)throw std::runtime_error("Invalid update response");std::string version=fields[1];if(!version.empty()&&version[version.size()-1]=='\n')version.erase(version.size()-1);if(version.empty()||version.size()>64||version.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.-")!=std::string::npos)throw std::runtime_error("Invalid update version");if(fields[0]=="available"){Lock l(modelLock);model.updateState=3;model.updateVersion=version;model.status="Transfer360 "+version+" available on GitHub. See Settings.";}else if(fields[0]=="current"&&version==TRANSFER360_VERSION){Lock l(modelLock);model.updateState=2;model.updateVersion="";model.status="Transfer360 is up to date.";}else throw std::runtime_error("Invalid update response");}
static DWORD WINAPI controlWorker(void*){while(!quitting){Command c(0);bool got=false;{Lock l(modelLock);if(!commands.empty()){c=commands.front();commands.erase(commands.begin());got=true;}}if(!got){Sleep(40);continue;}try{if(c.type==1)discover();else if(c.type==2)remoteList(c.value);else if(c.type==3){Model m;{Lock l(modelLock);m=model;}Http h;h.open(m.host,m.port,"/api/pair?code="+enc(c.value));std::string token=h.body(256);if(token.size()!=48||token.find_first_not_of("0123456789abcdef")!=std::string::npos)throw std::runtime_error("Invalid pairing response");{Lock l(modelLock);model.key=token;model.paired=true;model.tab=0;model.sidebarFocus=false;saveLocked();}remoteList("");status("Paired. Your files are ready.");enqueueCommand(10);}else if(c.type==4)queueFiles(c.value,c.extra,false);else if(c.type==5)queueFiles(c.value,c.extra,true);else if(c.type==6)localList(c.value);else if(c.type==7)refreshFiles();
 else if(c.type==8){Model m;{Lock l(modelLock);m=model;}if(!m.paired)throw std::runtime_error("Pair a local bridge before connecting Google Drive");Http h;h.open(m.host,m.port,"/api/google-qr",m.key);std::vector<std::string> rows=split(h.body(32768),'\n');if(rows.size()<23||rows[0].compare(0,7,"http://")!=0)throw std::runtime_error("Invalid Google QR response");std::vector<std::string> qr(rows.begin()+1,rows.end()-1);if(qr.size()>65||qr.size()<21)throw std::runtime_error("Invalid QR size");for(size_t i=0;i<qr.size();++i)if(qr[i].size()!=qr.size()||qr[i].find_first_not_of("01")!=std::string::npos)throw std::runtime_error("Invalid QR data");Lock l(modelLock);model.googleLink=rows[0];model.googleQR=qr;model.googleStatus="Waiting for approval on your phone...";model.googleOverlay=true;}
 else if(c.type==9){Model m;{Lock l(modelLock);m=model;}if(m.googleOverlay&&m.paired){Http h;h.open(m.host,m.port,"/api/google-status",m.key);std::string state=h.body(64);if(state=="connected"){remoteList("");Lock l(modelLock);model.googleOverlay=false;model.tab=0;model.googleStatus="Connected";model.status="Google Drive connected. Choose it from All sources.";}else{Lock l(modelLock);model.googleStatus=state=="error"?"Sign-in failed. Close and try again.":state=="expired"?"Sign-in expired. Close and try again.":"Waiting for approval on your phone...";}}}
 else if(c.type==10)checkUpdates();}
 catch(const TransferCanceled&){status("Request canceled.");}catch(const std::exception&e){if(c.type==10){Lock l(modelLock);model.updateState=4;model.updateVersion="";}status(std::string("Error: ")+e.what());}{Lock l(modelLock);model.busy=!commands.empty();}}return 0;}
static bool transferAllowed(const Job&j){Lock l(modelLock);int i=jobIndex(j);return !quitting&&!model.pauseAll&&i>=0&&model.jobs[i].state==1;}
static void progress(const Job&j,U64 done,double speed){Lock l(modelLock);int i=jobIndex(j);if(i>=0){model.jobs[i].done=done;model.jobs[i].speed=speed;}}
static void phase(const Job&j,const std::string&name){
 {Lock l(modelLock);int i=jobIndex(j);if(i>=0)model.jobs[i].phase=name;}
 logText("Transfer phase: "+name+" | "+j.name);
}
static void download(const Job&j){
 phase(j,"Preparing storage");
 std::string directory=parent(j.dest,'\\');makeDirs(directory);
 if(exists(j.dest))throw std::runtime_error("Destination already exists. It was left unchanged.");
 std::string part=directory+"\\"+partialName(j.host+":"+num((U64)j.port)+"/"+j.path+"/"+j.dest),meta=part+".id";
 std::string identity=enc(j.host)+"\t"+num((U64)j.port)+"\t"+enc(j.path)+"\t"+enc(j.dest)+"\t"+num(j.size)+"\t"+j.etag;
 U64 offset=0;
 if(exists(part)){
  if(readSmall(meta)!=identity)throw std::runtime_error("Partial file belongs to a different source version. Remove its T3_ partial file to restart.");
  WIN32_FILE_ATTRIBUTE_DATA st;if(!GetFileAttributesEx(part.c_str(),GetFileExInfoStandard,&st))throw std::runtime_error("Cannot inspect partial file");
  offset=((U64)st.nFileSizeHigh<<32)|st.nFileSizeLow;
  if(offset>j.size)throw std::runtime_error("Partial file is too large. Remove it and queue the source again.");
  if(offset&&j.etag=="-")throw std::runtime_error("FTP source cannot safely resume. Remove its partial file and start again.");
 }else if(!writeSmall(meta,identity))throw std::runtime_error("Cannot save partial-file identity");
 ULARGE_INTEGER available,total,free;
 if(!GetDiskFreeSpaceEx((j.dest.substr(0,j.dest.find(':')+1)+"\\").c_str(),&available,&total,&free))throw std::runtime_error("Cannot check destination free space");
 if(available.QuadPart<j.size-offset+1024*1024)throw std::runtime_error("Not enough free space at the destination");
 phase(j,"Connecting");
 Http h(&j);U64 requested=offset<j.size?offset:0;
 h.open(j.host,j.port,"/api/file?path="+enc(j.path),j.key,requested,j.etag);
 if((requested&&h.code!=206)||h.length!=j.size-requested)throw std::runtime_error("Source size or resume response changed. Refresh and queue again.");
 if(j.etag!="-"&&h.etag!=j.etag)throw std::runtime_error("Source identity changed. Refresh and queue again.");
 if(requested&&h.range!="bytes "+num(requested)+"-"+num(j.size-1)+"/"+num(j.size))throw std::runtime_error("Invalid resume range from server");
 logText("Transfer source confirmed: "+num(j.size)+" bytes; resume "+num(offset));
 phase(j,"Opening storage");
 // Allocate before opening the destination so allocation failure cannot leak its handle.
 std::vector<char>buffer(16*1024);
 HANDLE file=CreateFile(part.c_str(),GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
 if(file==INVALID_HANDLE_VALUE)throw std::runtime_error(winError("Cannot open destination"));
 LARGE_INTEGER pos;pos.QuadPart=offset;
 if(!SetFilePointerEx(file,pos,NULL,FILE_BEGIN)){CloseHandle(file);throw std::runtime_error("Cannot seek partial file");}
 // Heap allocation avoids consuming the worker stack with a 64 KiB local array.
 U64 written=offset,lastBytes=offset;
 DWORD last=GetTickCount(),lastLogged=last;bool first=true;
 try{
  phase(j,"Waiting for data");
  while(written<j.size){
   if(!transferAllowed(j))throw TransferCanceled();
   int n=h.read(&buffer[0],(int)std::min((U64)buffer.size(),j.size-written));
   if(n<=0)throw std::runtime_error("Connection ended before the file was complete. Press A to resume.");
   if(first)phase(j,"Writing data");
   DWORD count=0;
   if(!WriteFile(file,&buffer[0],n,&count,NULL)||count!=(DWORD)n)throw std::runtime_error(winError("Storage write failed"));
   if(first){phase(j,"Downloading");first=false;}
   written+=count;DWORD now=GetTickCount();
   if(now-last>=200){progress(j,written,(double)(written-lastBytes)*1000/(now-last));last=now;lastBytes=written;}
   if(now-lastLogged>=5000){logText("Transfer progress: "+num(written)+" / "+num(j.size)+" | "+j.name);lastLogged=now;}
   Sleep(1); // Yield between storage chunks so title/system work can run.
  }
  phase(j,"Saving file");
  if(!FlushFileBuffers(file))throw std::runtime_error("Could not flush file to storage");
  CloseHandle(file);file=INVALID_HANDLE_VALUE;progress(j,written,0);
  if(!transferAllowed(j))throw TransferCanceled();
  if(!MoveFile(part.c_str(),j.dest.c_str()))throw std::runtime_error(winError("Could not finalize download"));
  DeleteFile(meta.c_str());
  {Lock l(modelLock);int i=jobIndex(j);if(i>=0){model.jobs[i].state=3;model.jobs[i].done=j.size;model.jobs[i].phase="Complete";saveLocked();}}
  logText("Download complete: "+j.name);
 }catch(...){if(file!=INVALID_HANDLE_VALUE){FlushFileBuffers(file);CloseHandle(file);}progress(j,written,0);throw;}
}
static DWORD WINAPI downloadWorker(void*){
 while(!quitting){
  Job j;bool found=false;
  {Lock l(modelLock);if(!model.pauseAll)for(size_t i=0;i<model.jobs.size();++i)if(model.jobs[i].state==0){model.jobs[i].state=1;model.jobs[i].phase="Starting";j=model.jobs[i];found=true;saveLocked();break;}}
  if(!found){Sleep(100);continue;}
  try{download(j);}
  catch(const TransferCanceled&){Lock l(modelLock);int i=jobIndex(j);if(i>=0&&model.jobs[i].state==1)model.jobs[i].state=0;saveLocked();logText("Download paused or canceled: "+j.name);}
  catch(const std::exception&e){Lock l(modelLock);int i=jobIndex(j);if(i>=0&&model.jobs[i].state!=5&&model.jobs[i].state!=2){model.jobs[i].state=4;model.jobs[i].error=e.what();saveLocked();}logText(std::string("Download failure: ")+e.what());}
 }
 return 0;
}
#ifndef TRANSFER360_RUNTIME_TEST

class GPU : public Painter {
 IDirect3D9*d3d;IDirect3DDevice9*dev;IDirect3DTexture9*font,*solid;IDirect3DVertexShader9*vs;IDirect3DPixelShader9*ps;IDirect3DVertexDeclaration9*decl;
 struct Vertex{float x,y,z,u,v;};
 std::vector<Vertex> batch;IDirect3DTexture9*batchTexture;unsigned batchColor;
 void flush(){if(batch.empty())return;float c[4]={(float)((batchColor>>16)&255)/255,(float)((batchColor>>8)&255)/255,(float)(batchColor&255)/255,(float)((batchColor>>24)&255)/255};dev->SetPixelShaderConstantF(0,c,1);dev->SetTexture(0,batchTexture);dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,(UINT)batch.size()/3,&batch[0],sizeof(Vertex));batch.clear();}
 void quad(float x,float y,float w,float h,unsigned color,IDirect3DTexture9*tex,float u=0,float v=0,float uw=1,float vh=1){if(w<=0||h<=0)return;Vertex q[6]={{x/640-1,1-y/360,0,u,v},{(x+w)/640-1,1-y/360,0,u+uw,v},{x/640-1,1-(y+h)/360,0,u,v+vh},{x/640-1,1-(y+h)/360,0,u,v+vh},{(x+w)/640-1,1-y/360,0,u+uw,v},{(x+w)/640-1,1-(y+h)/360,0,u+uw,v+vh}};if(batchTexture!=tex||batchColor!=color||batch.size()>12000){flush();batchTexture=tex;batchColor=color;}batch.insert(batch.end(),q,q+6);}
 public:
 GPU():d3d(NULL),dev(NULL),font(NULL),solid(NULL),vs(NULL),ps(NULL),decl(NULL),batchTexture(NULL),batchColor(0){batch.reserve(16384);}
 bool init(){d3d=Direct3DCreate9(D3D_SDK_VERSION);if(!d3d)return false;D3DPRESENT_PARAMETERS pp;ZeroMemory(&pp,sizeof(pp));pp.BackBufferWidth=1280;pp.BackBufferHeight=720;pp.BackBufferFormat=D3DFMT_X8R8G8B8;pp.BackBufferCount=1;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.PresentationInterval=D3DPRESENT_INTERVAL_ONE;pp.DisableAutoBackBuffer=FALSE;pp.EnableAutoDepthStencil=FALSE;if(FAILED(d3d->CreateDevice(0,D3DDEVTYPE_HAL,NULL,D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,&dev)))return false;
 const char*vertex="struct I{float3 p:POSITION;float2 uv:TEXCOORD0;};struct O{float4 p:POSITION;float2 uv:TEXCOORD0;};O main(I v){O o;o.p=float4(v.p,1);o.uv=v.uv;return o;}";const char*pixel="sampler2D image:register(s0);float4 tint:register(c0);float4 main(float2 uv:TEXCOORD0):COLOR{return tex2D(image,uv)*tint;}";ID3DXBuffer*code=NULL,*errors=NULL;HRESULT hr=D3DXCompileShader(vertex,(UINT)strlen(vertex),NULL,NULL,"main","vs_2_0",0,&code,&errors,NULL);if(FAILED(hr)){if(errors)logText((char*)errors->GetBufferPointer());return false;}hr=dev->CreateVertexShader((DWORD*)code->GetBufferPointer(),&vs);code->Release();code=NULL;if(errors){errors->Release();errors=NULL;}if(FAILED(hr))return false;hr=D3DXCompileShader(pixel,(UINT)strlen(pixel),NULL,NULL,"main","ps_2_0",0,&code,&errors,NULL);if(FAILED(hr)){if(errors)logText((char*)errors->GetBufferPointer());return false;}hr=dev->CreatePixelShader((DWORD*)code->GetBufferPointer(),&ps);code->Release();if(errors)errors->Release();if(FAILED(hr))return false;D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};if(FAILED(dev->CreateVertexDeclaration(el,&decl)))return false;
 if(FAILED(D3DXCreateTextureFromFileEx(dev,"D:\\assets\\font.png",D3DX_DEFAULT,D3DX_DEFAULT,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,D3DX_FILTER_NONE,D3DX_FILTER_NONE,0,NULL,NULL,&font)))return false;
 if(FAILED(D3DXCreateTextureFromFileEx(dev,"D:\\assets\\white.png",D3DX_DEFAULT,D3DX_DEFAULT,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,D3DX_FILTER_NONE,D3DX_FILTER_NONE,0,NULL,NULL,&solid)))return false;return true;}
 void begin(){batch.clear();batchTexture=NULL;batchColor=0;dev->Clear(0,NULL,D3DCLEAR_TARGET,0xff0b1017,1,0);dev->BeginScene();dev->SetVertexShader(vs);dev->SetPixelShader(ps);dev->SetVertexDeclaration(decl);dev->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);dev->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);dev->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);dev->SetRenderState(D3DRS_ZENABLE,FALSE);dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);dev->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);dev->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);dev->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);dev->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);}
 void end(){flush();dev->EndScene();dev->Present(NULL,NULL,NULL,NULL);}
 void box(float x,float y,float w,float h,unsigned c,float r=0){r=std::min(r,std::min(w,h)/2);if(r<1){quad(x,y,w,h,c,solid);return;}quad(x+r,y,w-2*r,h,c,solid);quad(x,y+r,r,h-2*r,c,solid);quad(x+w-r,y+r,r,h-2*r,c,solid);for(int row=0;row<(int)ceil(r);++row){float d=r-(row+.5f),inset=r-sqrt(std::max(0.0f,r*r-d*d));quad(x+inset,y+row,r-inset,1,c,solid);quad(x+w-r,y+row,r-inset,1,c,solid);quad(x+inset,y+h-1-row,r-inset,1,c,solid);quad(x+w-r,y+h-1-row,r-inset,1,c,solid);}}
 void text(float x,float y,const std::string&s,float size,unsigned c,float maxW=10000){float start=x,scale=size/28.0f;for(size_t i=0;i<s.size();++i){unsigned char ch=(unsigned char)s[i];if(ch>=128){if((ch&0xc0)==0x80)continue;ch='?';}if(ch<32||ch>126)ch='?';int index=ch-32;float advance=fontAdvance[index]*scale;if(x+advance-start>maxW){if(maxW>30)text(x,y,"..",size,c,50);break;}float u=(float)((index%16)*32)/512,v=(float)((index/16)*40)/256;quad(x-2*scale,y-6*scale,32*scale,40*scale,c,font,u,v,32.0f/512,40.0f/256);x+=advance;}}
 void line(float x,float y,float x2,float y2,unsigned c,float width=2){float dx=x2-x,dy=y2-y;int steps=(int)std::max(fabs(dx),fabs(dy));for(int i=0;i<=steps;++i){float t=steps?(float)i/steps:0;quad(x+dx*t-width/2,y+dy*t-width/2,width,width,c,solid);}}
};
static void handleDirection(int d){Lock l(modelLock);if(navigate(model,d))saveLocked();}
static void buttons(WORD pressed){Model m;{Lock l(modelLock);m=model;}if(m.googleOverlay){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.googleOverlay=false;}else if((pressed&XINPUT_GAMEPAD_X)&&!m.busy)enqueueCommand(9);return;}if(m.quitConfirm){if(pressed&XINPUT_GAMEPAD_A)exitNow=true;if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.quitConfirm=false;}return;}
 if(m.keyboard){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.keyboard=0;return;}if(pressed&XINPUT_GAMEPAD_X){Lock l(modelLock);if(!model.input.empty())model.input.erase(model.input.size()-1);}if(pressed&XINPUT_GAMEPAD_Y&&m.keyboard==1){Lock l(modelLock);if(model.input.size()<30)model.input+='.';}if(pressed&XINPUT_GAMEPAD_A){const char*keys="123456789.0:";char ch=keys[m.keyIndex];Lock l(modelLock);if((model.keyboard==1||isdigit(ch))&&model.input.size()<(size_t)(model.keyboard==1?30:6))model.input+=ch;}if(pressed&XINPUT_GAMEPAD_START){if(m.keyboard==1){std::string host;int port;if(!validAddress(m.input,host,port)){status("Error: Enter an IPv4 address, for example 192.168.1.20:8100");return;}Lock l(modelLock);if(model.host!=host||model.port!=port){model.key="";model.paired=false;}model.host=host;model.port=port;model.keyboard=0;saveLocked();}else{if(m.input.size()!=6){status("Error: Pairing codes have six digits.");return;}{Lock l(modelLock);model.keyboard=0;}enqueueCommand(3,m.input);}}return;}
 if(pressed&XINPUT_GAMEPAD_BACK){Lock l(modelLock);model.quitConfirm=true;return;}if(pressed&XINPUT_GAMEPAD_LEFT_SHOULDER){Lock l(modelLock);model.sidebarFocus=!model.sidebarFocus;return;}
 if(m.sidebarFocus){if(pressed&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)){Lock l(modelLock);enterPage(model);}return;}
 if(m.tab==0){if(pressed&XINPUT_GAMEPAD_B){std::string path=m.pane?parent(m.localPath,'\\'):parent(m.remotePath);if(m.pane)enqueueCommand(6,path);else if(m.paired)enqueueCommand(2,path);}if(pressed&XINPUT_GAMEPAD_A){const std::vector<Entry>&v=m.pane?m.local:m.remote;int index=m.pane?m.localIndex:m.remoteIndex;if(index>=0&&index<(int)v.size()&&v[index].dir)enqueueCommand(m.pane?6:2,v[index].path);}if(pressed&XINPUT_GAMEPAD_X&&!m.busy)enqueueCommand(7);if(pressed&XINPUT_GAMEPAD_RIGHT_SHOULDER&&m.paired&&m.pane==0&&m.remoteIndex>=0&&m.remoteIndex<(int)m.remote.size()){const Entry&e=m.remote[m.remoteIndex];enqueueCommand(e.dir?5:4,e.path,e.name);}if(pressed&XINPUT_GAMEPAD_Y){if(m.localPath.empty()){status("Choose a storage drive in the right pane first.");return;}std::string dest=m.localPath;{Lock l(modelLock);model.destination=dest;saveLocked();}enqueueCommand(6,m.localPath);status("Download destination saved: "+dest);}}
 else if(m.tab==1){if((pressed&XINPUT_GAMEPAD_START)||(pressed&XINPUT_GAMEPAD_A&&m.queueIndex<0)){Lock l(modelLock);model.pauseAll=!model.pauseAll;saveLocked();}else if(pressed&XINPUT_GAMEPAD_A&&m.queueIndex>=0&&m.queueIndex<(int)m.jobs.size()){Lock l(modelLock);Job&j=model.jobs[m.queueIndex];if(j.state==0||j.state==1)j.state=2;else if(j.state==2||j.state==4){j.state=0;j.error="";}saveLocked();}if(pressed&XINPUT_GAMEPAD_X&&m.queueIndex>=0&&m.queueIndex<(int)m.jobs.size()){Lock l(modelLock);if(model.jobs[m.queueIndex].state!=3)model.jobs[m.queueIndex].state=5;saveLocked();}if(pressed&XINPUT_GAMEPAD_Y){Lock l(modelLock);for(int i=(int)model.jobs.size()-1;i>=0;--i)if(model.jobs[i].state==3||model.jobs[i].state==5)model.jobs.erase(model.jobs.begin()+i);model.queueIndex=std::min(model.queueIndex,(int)model.jobs.size()-1);saveLocked();}}
 else if(m.tab==2){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.tab=0;}if(pressed&XINPUT_GAMEPAD_A){if(m.connectionIndex==0&&!m.busy)enqueueCommand(1);else if(m.connectionIndex==1){Lock l(modelLock);model.keyboard=1;model.input=model.host.empty()?"":model.host+":"+num((U64)model.port);model.keyIndex=0;}else if(m.connectionIndex==2){if(m.host.empty()){status("Select your server first.");return;}Lock l(modelLock);model.keyboard=2;model.input="";model.keyIndex=0;}else if(m.connectionIndex==3&&!m.busy)enqueueCommand(8);}}
 else{if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.tab=0;}if(pressed&XINPUT_GAMEPAD_A){if(m.settingsIndex==0){Lock l(modelLock);model.accent=(model.accent+1)%4;saveLocked();}if(m.settingsIndex==1){enqueueCommand(6,m.localPath);if(m.paired)enqueueCommand(2,m.remotePath);}if(m.settingsIndex==2){Lock l(modelLock);model.tab=2;}if(m.settingsIndex==3&&!m.busy){if(m.paired)enqueueCommand(10);else status("Pair the companion before checking GitHub updates.");}}}}
static HANDLE startWorker(LPTHREAD_START_ROUTINE entry,DWORD processor){
 HANDLE h=CreateThread(NULL,256*1024,entry,NULL,CREATE_SUSPENDED,NULL);
 if(h){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);XSetThreadProcessor(h,processor);ResumeThread(h);}
 return h;
}
static bool running(HANDLE h){if(!h)return false;DWORD code=0;return GetExitCodeThread(h,&code)&&code==STILL_ACTIVE;}
static void renderShutdown(GPU&gpu){Model frame;{Lock l(modelLock);frame=makeFrameModel(model);}gpu.begin();draw(gpu,frame,GetTickCount());gpu.end();Sleep(1);}
extern "C" void __cdecl main(){InitializeCriticalSection(&modelLock);InitializeCriticalSection(&logLock);ioWake=CreateEvent(NULL,FALSE,FALSE,NULL);logText("Starting Transfer360 " TRANSFER360_VERSION);mountDrive("Hdd1:","\\Device\\Harddisk0\\Partition1");mountDrive("Usb0:","\\Device\\Mass0");mountDrive("Usb1:","\\Device\\Mass1");mountDrive("Usb2:","\\Device\\Mass2");load();if(model.destination.empty()){const char*roots[]={"Hdd1:","Usb0:","D:"};for(int i=0;i<3;++i)if(exists(std::string(roots[i])+"\\")){model.destination=std::string(roots[i])+"\\Transfers";break;}}localList("");XNetStartupParams params;ZeroMemory(&params,sizeof(params));params.cfgSizeOfStruct=sizeof(params);params.cfgFlags=XNET_STARTUP_BYPASS_SECURITY;params.cfgSockDefaultRecvBufsizeInK=128;params.cfgSockDefaultSendBufsizeInK=32;int rc=XNetStartup(&params);WSADATA wsa;if(rc||WSAStartup(MAKEWORD(2,2),&wsa))status("Error: Network startup failed. Check the Xbox network settings.");HANDLE io=startWorker(ioWorker,3);GPU gpu;if(!gpu.init()){logText("Fatal: could not initialize graphics or load assets");XLaunchNewImage(NULL,0);return;}HANDLE control=startWorker(controlWorker,2),transfers=startWorker(downloadWorker,4);if(!io||!control||!transfers)status("Error: Could not start background workers. Restart the app.");if(model.paired){enqueueCommand(2,"");enqueueCommand(10);}else if(model.host.empty())enqueueCommand(1);Stick stick;WORD old=0;int padIndex=0;DWORD repeat=0;WORD lastDpad=0;bool screenSaverBlocked=false;DWORD nextGooglePoll=0;while(!exitNow){XINPUT_STATE state;ZeroMemory(&state,sizeof(state));bool got=false;for(int i=0;i<4;++i)if(XInputGetState(i,&state)==ERROR_SUCCESS){padIndex=i;got=true;break;}WORD now=got?state.Gamepad.wButtons:0,pressed=now&~old;old=now;DWORD tick=GetTickCount();int d=stick.update(got?state.Gamepad.sThumbLX:0,got?state.Gamepad.sThumbLY:0,tick);WORD dp=now&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT);if(dp){if(dp!=lastDpad){repeat=tick+400;d=dp&XINPUT_GAMEPAD_DPAD_UP?1:dp&XINPUT_GAMEPAD_DPAD_DOWN?2:dp&XINPUT_GAMEPAD_DPAD_LEFT?3:4;}else if((LONG)(tick-repeat)>=0){repeat=tick+150;d=dp&XINPUT_GAMEPAD_DPAD_UP?1:dp&XINPUT_GAMEPAD_DPAD_DOWN?2:dp&XINPUT_GAMEPAD_DPAD_LEFT?3:4;}}lastDpad=dp;if(d)handleDirection(d);if(pressed)buttons(pressed);if((LONG)(tick-nextGooglePoll)>=0){bool poll=false;{Lock l(modelLock);poll=model.googleOverlay&&!model.busy;}if(poll)enqueueCommand(9);nextGooglePoll=tick+2500;}Model frame;{Lock l(modelLock);frame=makeFrameModel(model);}bool active=frame.totalActive>0;gpu.begin();draw(gpu,frame,tick);gpu.end();if(active!=screenSaverBlocked){XEnableScreenSaver(active?FALSE:TRUE);screenSaverBlocked=active;}}InterlockedExchange(&quitting,1);{Lock l(modelLock);model.status="Stopping downloads and saving partial files...";saveLocked();}
 DWORD stopping=GetTickCount();while((running(control)||running(transfers))&&GetTickCount()-stopping<10000)renderShutdown(gpu);
 logText("Returning to system dashboard");{Lock l(modelLock);saveLocked();}InterlockedExchange(&ioStopping,1);SetEvent(ioWake);
 stopping=GetTickCount();while(running(io)&&GetTickCount()-stopping<3000)renderShutdown(gpu);
 XEnableScreenSaver(TRUE);XLaunchNewImage(NULL,0);}

#endif // TRANSFER360_RUNTIME_TEST
