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
#include "smb.h"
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
static SMB::Login activeSmb;
static std::string draftPassword,editPassword;
static const size_t maxServers=32;
static volatile LONG quitting=0;
static bool exitNow=false;
static HANDLE ioWake=NULL;
static volatile LONG ioStopping=0;
static unsigned long saveRevision=0,completedSaveRevision=0;
static std::vector<std::string> pendingLogs;
static unsigned reportEventMask=0;
static volatile LONG cancelUpdate=0;
struct Command {int type;std::string value,extra;Command(int t,const std::string&v="",const std::string&e=""):type(t),value(v),extra(e){} };
enum ServerCommand { ConnectSMB=17, OpenCompanion=18 };
static std::vector<Command> commands;
static void logText(const std::string&s){
 // Producers only append to memory. The I/O worker owns all log-file access.
 {Lock l(logLock);
 const char*events[]={"Starting Transfer360 ","Server found.","Paired."," files queued","Download complete:","Download failure:","Transfer360 is up to date.","Update verified."};
 for(int i=0;i<8;++i)if(s.find(events[i])!=std::string::npos)reportEventMask|=1<<i;
 if(pendingLogs.size()>=256)pendingLogs.erase(pendingLogs.begin());pendingLogs.push_back(num((U64)GetTickCount())+" "+s+"\r\n");}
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
 std::string cfg=enc(m.host)+"\t"+num((U64)m.port)+"\t"+enc(m.key)+"\t"+enc(m.destination)+"\t"+num((U64)m.accent)+"\t"+num((U64)m.xbbm.channel)+"\t"+(m.xbbm.automatic?"1":"0")+"\t"+TRANSFER360_VERSION
     +"\t"+enc(m.serverAddress)+"\t"+enc(m.serverUser)+"\t"+(m.direct?"1":"0")+"\t";
 for(size_t i=0;i<m.servers.size();++i){
  if(i)cfg+=';';
  cfg+=enc(m.servers[i].address)+","+enc(m.servers[i].user);
 }
 cfg+='\n';
 if(!writeSmall("D:\\transfer360.cfg.new",cfg)||!replaceStateFile("D:\\transfer360.cfg.new","D:\\transfer360.cfg","D:\\transfer360.cfg.backup"))return false;
 std::string queue;
 for(size_t i=0;i<m.jobs.size();++i){
  const Job&j=m.jobs[i];
  queue+=enc(j.name)+"\t"+enc(j.path)+"\t"+j.etag+"\t"+num(j.size)+"\t"+enc(j.dest)+"\t"+enc(j.host)+"\t"+num((U64)j.port)+"\t"+enc(j.key)+"\t"+num((U64)j.state);
  if(j.smb)queue+="\tsmb\t"+enc(j.user);
  queue+="\n";
 }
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
  {Lock l(modelLock);revision=saveRevision;dirty=revision!=completedSaveRevision;if(dirty){saved.host=model.host;saved.port=model.port;saved.key=model.key;saved.destination=model.destination;saved.accent=model.accent;saved.xbbm=model.xbbm;saved.jobs=model.jobs;saved.serverAddress=model.serverAddress;saved.serverUser=model.serverUser;saved.direct=model.direct;saved.servers=model.servers;}}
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
static bool rememberServer(std::vector<ServerProfile>& servers,const std::string& address,const std::string& user){
 for(size_t i=0;i<servers.size();++i)
  if(servers[i].address==address&&servers[i].user==user)return true;
 if(servers.size()>=maxServers)return false;
 servers.push_back(ServerProfile(address,user));
 return true;
}
static void loadServers(const std::vector<std::string>& config){
 if(config.size()>=12){
  const std::vector<std::string> entries=split(config[11].substr(0,config[11].find_first_of("\r\n")),';');
  for(size_t i=0;i<entries.size()&&model.servers.size()<maxServers;++i){
   const std::vector<std::string> profile=split(entries[i],',');
   if(profile.size()!=2)continue;
   SMB::Address address;
   const std::string user=dec(profile[1]);
   if(SMB::validUser(user)&&SMB::parseAddress(dec(profile[0]),address,true))
    rememberServer(model.servers,SMB::formatAddress(address),user);
  }
 }else{
  // The previous build remembered one server in the connection form.
  SMB::Address address;
  if(SMB::validUser(model.serverUser)&&SMB::parseAddress(model.serverAddress,address,true))
   rememberServer(model.servers,SMB::formatAddress(address),model.serverUser);
 }
}
static void load(){
 std::string cfg=readSmall("D:\\transfer360.cfg");
 std::vector<std::string>v=split(cfg,'\t');
 if(v.size()<5)v=split(readSmall("D:\\transfer360.cfg.backup"),'\t');
 if(v.size()>=5){model.host=dec(v[0]);model.port=atoi(v[1].c_str());model.key=dec(v[2]);model.destination=dec(v[3]);model.accent=std::max(0,atoi(v[4].c_str()))%4;model.paired=!model.key.empty();model.colorFocus=model.accent;
 if(v.size()>=8){model.xbbm.automatic=atoi(v[6].c_str())!=0;std::string old=v[7];if(!old.empty()&&old[old.size()-1]=='\n')old.erase(old.size()-1);if(old==TRANSFER360_VERSION)model.xbbm.channel=atoi(v[5].c_str())?1:0;}
 model.direct=!model.paired;
 if(v.size()>=11){model.serverAddress=dec(v[8]);model.serverUser=dec(v[9]);model.direct=atoi(v[10].c_str())!=0;}
 loadServers(v);
 }
 // An empty existing queue is valid. Do not resurrect its older backup.
 std::string saved=GetFileAttributes("D:\\transfer360-queue.txt")!=INVALID_FILE_ATTRIBUTES?readSmall("D:\\transfer360-queue.txt"):readSmall("D:\\transfer360-queue.backup");
 std::vector<std::string>lines=split(saved,'\n');int recovered=0;
 for(size_t i=0;i<lines.size()&&i<10000;++i){
  v=split(lines[i],'\t');
  if(v.size()!=9&&(v.size()!=11||v[9]!="smb"))continue;
  Job j;j.name=dec(v[0]);j.path=dec(v[1]);j.etag=v[2];j.size=uint64(v[3]);j.dest=dec(v[4]);j.host=dec(v[5]);j.port=atoi(v[6].c_str());j.key=dec(v[7]);j.state=atoi(v[8].c_str());
  if(v.size()==11){j.smb=true;j.user=dec(v[10]);j.key.clear();}
  if(j.state==0||j.state==1){j.state=2;++recovered;}
  if(j.state==3)j.done=j.size;
  model.jobs.push_back(j);
 }
 if(recovered){model.status="Recovered downloads are paused. Open Transfers to resume them.";logText("Recovery: paused "+num((U64)recovered)+" unfinished downloads");}
}
static int jobIndex(const Job&j){
 for(size_t i=0;i<model.jobs.size();++i){
  const Job& other=model.jobs[i];
  if(other.path==j.path&&other.dest==j.dest&&other.host==j.host&&other.port==j.port&&other.smb==j.smb&&other.user==j.user)return (int)i;
 }
 return -1;
}
// Called with modelLock held. The browse source may differ from a queued job's source.
static bool hasSmbLogin(const Job& j){
 return model.smbConnected&&activeSmb.address.host==j.host&&activeSmb.address.port==j.port&&activeSmb.user==j.user&&
     (activeSmb.address.share.empty()||j.path.substr(0,j.path.find('/'))==activeSmb.address.share);
}
static std::string winError(const char*what){return std::string(what)+" (error "+num((U64)GetLastError())+")";}
static void makeDirs(const std::string&path){for(size_t i=path.find(':')+2;i<=path.size();++i)if(i==path.size()||path[i]=='\\'){std::string sub=path.substr(0,i);if(!CreateDirectory(sub.c_str(),NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)throw std::runtime_error(winError("Cannot create destination folder"));}}
static bool exists(const std::string&p){return GetFileAttributes(p.c_str())!=INVALID_FILE_ATTRIBUTES;}
static void mountDrive(const char*name,const char*target){std::string alias=std::string("\\??\\")+name;KSTRING a={(USHORT)alias.size(),(USHORT)(alias.size()+1),(PCHAR)alias.c_str()};KSTRING b={(USHORT)strlen(target),(USHORT)(strlen(target)+1),(PCHAR)target};ObCreateSymbolicLink(&a,&b);}
static bool entryOrder(const Entry&a,const Entry&b){if(a.dir!=b.dir)return a.dir;return _stricmp(a.name.c_str(),b.name.c_str())<0;}
static void localList(const std::string&path){std::vector<Entry> v;if(path.empty()){const char*drives[]={"Hdd1:","Usb0:","Usb1:","Usb2:","D:"};const char*names[]={"Internal hard drive","USB storage 1","USB storage 2","USB storage 3","App storage"};for(int i=0;i<5;++i){std::string root=std::string(drives[i])+"\\";if(exists(root)){Entry e;e.name=names[i];e.path=drives[i];e.dir=true;v.push_back(e);}}}else{WIN32_FIND_DATA d;HANDLE f=FindFirstFile((path+"\\*").c_str(),&d);if(f!=INVALID_HANDLE_VALUE){do{if(!strcmp(d.cFileName,".")||!strcmp(d.cFileName,".."))continue;Entry e;e.name=d.cFileName;e.path=path+"\\"+e.name;e.dir=(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;e.size=((U64)d.nFileSizeHigh<<32)|d.nFileSizeLow;v.push_back(e);}while(FindNextFile(f,&d)&&v.size()<10000);FindClose(f);}std::sort(v.begin(),v.end(),entryOrder);}std::string destination;{Lock l(modelLock);destination=model.destination;}ULARGE_INTEGER free,total,left;bool haveFree=!destination.empty()&&GetDiskFreeSpaceEx((destination.substr(0,destination.find(':')+1)+"\\").c_str(),&free,&total,&left);{Lock l(modelLock);model.local=v;model.localPath=path;model.localIndex=0;if(haveFree)model.freeBytes=free.QuadPart;}}
static bool transferAllowed(const Job&j);
struct TransferCanceled {};
struct UpdateCanceled:std::runtime_error{UpdateCanceled():std::runtime_error("Update canceled. The current app was left unchanged."){} };
struct Http {
 SOCKET sock;int code;U64 length;std::string etag,range;const Job*owner;DWORD timeoutMs;
 Http(const Job*j=NULL):sock(INVALID_SOCKET),code(0),length(0),owner(j),timeoutMs(20000){}
 ~Http(){if(sock!=INVALID_SOCKET)closesocket(sock);}
 void check(){if(quitting||(owner&&!transferAllowed(*owner)))throw TransferCanceled();}
 void waitReady(bool writing,DWORD started){
  for(;;){check();if(GetTickCount()-started>=timeoutMs)throw std::runtime_error(writing?"Network send timed out":"Server stopped responding. Try again.");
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
 void open(const std::string&host,int port,const std::string&path,const std::string&key="",U64 offset=0,const std::string&expected="",const std::string&method="GET",const std::string&payload=""){
  check();sock=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(sock==INVALID_SOCKET)throw std::runtime_error("Cannot create network socket");BOOL insecure=TRUE;if(setsockopt(sock,SOL_SOCKET,0x5801,(const char*)&insecure,sizeof(insecure))==SOCKET_ERROR)throw std::runtime_error("Cannot enable LAN socket");
  int receiveBuffer=32*1024;setsockopt(sock,SOL_SOCKET,SO_RCVBUF,(const char*)&receiveBuffer,sizeof(receiveBuffer));
  u_long nonblock=1;if(ioctlsocket(sock,FIONBIO,&nonblock)==SOCKET_ERROR)throw std::runtime_error("Cannot enable nonblocking network I/O");
  sockaddr_in addr;ZeroMemory(&addr,sizeof(addr));addr.sin_family=AF_INET;addr.sin_port=htons((u_short)port);addr.sin_addr.s_addr=inet_addr(host.c_str());
  int connected=connect(sock,(sockaddr*)&addr,sizeof(addr));
  if(connected==SOCKET_ERROR)waitReady(true,GetTickCount());
  std::string request=method+" "+path+" HTTP/1.1\r\nHost: "+host+":"+num((U64)port)+"\r\nConnection: close\r\nUser-Agent: Transfer360/" TRANSFER360_VERSION "\r\n";
  if(!key.empty())request+="X-Transfer360-Key: "+key+"\r\n";
  if(offset)request+="Range: bytes="+num(offset)+"-\r\n";
  if(!expected.empty()&&expected!="-")request+="If-Match: "+expected+"\r\n";
  if(method=="POST")request+="Content-Type: application/json\r\nContent-Length: "+num((U64)payload.size())+"\r\n";
  request+="\r\n"+payload;size_t sent=0;DWORD started=GetTickCount();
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
static void enqueueCommand(int t,const std::string&v="",const std::string&e=""){Lock l(modelLock);commands.push_back(Command(t,v,e));model.busy=true;}
static void checkSmb(const void* owner){
 if(quitting||(owner&&!transferAllowed(*static_cast<const Job*>(owner))))throw TransferCanceled();
}
static void showRemoteLocked(std::vector<Entry>& entries,const std::string& path){
 model.remote.swap(entries);
 model.remotePath=path;
 model.remoteIndex=0;
 model.status.clear();
}
static std::vector<Entry> companionList(const std::string& host,int port,const std::string& key,const std::string& path){
 Http h;
 h.open(host,port,"/api/list?path="+enc(path),key);
 return parseEntries(h.body());
}
static void remoteList(const std::string& path){
 SMB::Login login;
 std::string host,key;
 int port;
 bool direct;
 {Lock l(modelLock);
  if(!model.serverReady())throw std::runtime_error("Sign in under Connection");
  direct=model.direct;
  if(direct)login=activeSmb;
  host=model.host;key=model.key;port=model.port;
 }
 std::vector<Entry> entries=direct?SMB::list(login,path,checkSmb):companionList(host,port,key,path);
 if(direct)std::sort(entries.begin(),entries.end(),entryOrder);
 Lock l(modelLock);
 showRemoteLocked(entries,path);
}
static void connectSmb(){
 SMB::Login login;
 {Lock l(modelLock);
  if(!SMB::parseAddress(model.serverAddress,login.address,true))throw std::runtime_error(SMB::addressError(model.serverAddress));
  login.user=model.serverUser;
  login.password=draftPassword;
 }
 if(!SMB::validUser(login.user))throw std::runtime_error("Enter your SMB username");
 if(login.password.empty())throw std::runtime_error("Enter your server password");
 const std::string path=login.address.share;
 std::vector<Entry> entries=SMB::list(login,path,checkSmb);
 if(path.empty()&&entries.empty())throw std::runtime_error("No shares found. Try an address like 192.168.1.20/Share.");
 std::sort(entries.begin(),entries.end(),entryOrder);
 {Lock l(modelLock);
  SMB::clearPassword(activeSmb.password);
  activeSmb=login;
  model.direct=true;
  model.smbConnected=true;
  model.signedInAddress=model.serverAddress=SMB::formatAddress(login.address);
  model.signedInUser=login.user;
  model.companionOpen=false;
  model.tab=0;
  model.pane=0;
  model.sidebarFocus=false;
  showRemoteLocked(entries,path);
  saveLocked();
 }
 logText("Signed in over SMB");
}
static void selectCompanion(){
 std::string host,key;
 int port;
 {Lock l(modelLock);
  if(!model.paired)throw std::runtime_error("Pair the companion first");
  host=model.host;key=model.key;port=model.port;
 }
 std::vector<Entry> entries=companionList(host,port,key,"");
 Lock l(modelLock);
 model.direct=false;
 model.companionOpen=false;
 model.tab=0;
 model.pane=0;
 model.sidebarFocus=false;
 showRemoteLocked(entries,"");
 saveLocked();
}
static void refreshFiles(){
 Model before;{Lock l(modelLock);before=model;}
 std::string selectedRemote,selectedLocal;
 if(before.remoteIndex>=0&&before.remoteIndex<(int)before.remote.size())selectedRemote=before.remote[before.remoteIndex].path;
 if(before.localIndex>=0&&before.localIndex<(int)before.local.size())selectedLocal=before.local[before.localIndex].path;
 localList(before.localPath);
 if(before.serverReady())remoteList(before.remotePath);
 Lock l(modelLock);
 if(model.remotePath==before.remotePath)for(size_t i=0;i<model.remote.size();++i)if(model.remote[i].path==selectedRemote){model.remoteIndex=(int)i;break;}
 if(model.localPath==before.localPath)for(size_t i=0;i<model.local.size();++i)if(model.local[i].path==selectedLocal){model.localIndex=(int)i;break;}
 model.status="Files and storage refreshed.";
}
static void queueFiles(const std::string&path,const std::string&name,bool folder){
 Model before;SMB::Login login;{Lock l(modelLock);before=model;if(before.direct&&before.smbConnected)login=activeSmb;}
 if(!before.serverReady())throw std::runtime_error("Sign in under Connection");
 if(before.destination.empty())throw std::runtime_error("Set a download destination in the Xbox storage pane.");
 std::vector<Entry>list;
 if(folder&&before.direct)list=SMB::manifest(login,path,checkSmb);
 else if(folder){Http h;h.open(before.host,before.port,"/api/manifest?path="+enc(path),before.key);list=parseEntries(h.body());}
 else for(size_t i=0;i<before.remote.size();++i)if(before.remote[i].path==path){list.push_back(before.remote[i]);break;}
 int added=0,unsupported=0;
 for(size_t i=0;i<list.size();++i){
  if(quitting)throw TransferCanceled();
  if(i&&i%16==0)Sleep(1);
  const Entry&e=list[i];if(e.dir)continue;
  if(e.size>0xffffffffULL){++unsupported;continue;}
  Job j;j.name=e.name;j.path=e.path;j.etag=e.etag;j.size=e.size;j.smb=before.direct;
  if(j.smb){j.host=login.address.host;j.port=login.address.port;j.user=login.user;}
  else{j.host=before.host;j.port=before.port;j.key=before.key;}
  std::string relative=safeRelative(e.name);if(relative.empty()){++unsupported;continue;}
  j.dest=before.destination+"\\"+relative;if(j.dest.size()>235){++unsupported;continue;}
  // Commit one entry at a time so large folder jobs cannot monopolize UI state.
  Lock l(modelLock);int prior=jobIndex(j);
  if(prior>=0){if(model.jobs[prior].state==4||model.jobs[prior].state==5){model.jobs[prior]=j;++added;}continue;}
  if(model.jobs.size()>=10000){unsupported+=(int)(list.size()-i);break;}
  bool collision=false;for(size_t k=0;k<model.jobs.size();++k)if(!_stricmp(model.jobs[k].dest.c_str(),j.dest.c_str())){collision=true;break;}
  if(collision){++unsupported;continue;}
  model.jobs.push_back(j);++added;
 }
 {Lock l(modelLock);saveLocked();model.status=num((U64)added)+" files queued"+(unsupported?". "+num((U64)unsupported)+" skipped: size, path, name conflict, or 10000-entry queue limit.":".");}
}
#include "reporting.h"
#include "xbbm_runtime.h"
#include "update_control.h"
static DWORD WINAPI controlWorker(void*){while(!quitting){Command c(0);bool got=false;{Lock l(modelLock);if(!commands.empty()){c=commands.front();commands.erase(commands.begin());got=true;}}if(!got){Sleep(40);continue;}try{if(c.type==ConnectSMB)connectSmb();else if(c.type==OpenCompanion)selectCompanion();else if(c.type==2)remoteList(c.value);else if(c.type==3){Model m;{Lock l(modelLock);m=model;}Http h;h.open(m.host,m.port,"/api/pair?code="+enc(c.value));std::string token=h.body(256);if(token.size()!=48||token.find_first_not_of("0123456789abcdef")!=std::string::npos)throw std::runtime_error("Invalid pairing response");{Lock l(modelLock);model.key=token;model.paired=true;saveLocked();}selectCompanion();status("Paired. Your files are ready.");}else if(c.type==4)queueFiles(c.value,c.extra,false);else if(c.type==5)queueFiles(c.value,c.extra,true);else if(c.type==6)localList(c.value);else if(c.type==7)refreshFiles();
 else if(c.type==8){Model m;{Lock l(modelLock);m=model;}if(!m.paired)throw std::runtime_error("Pair a local bridge before connecting Google Drive");Http h;h.open(m.host,m.port,"/api/google-qr",m.key);std::vector<std::string> rows=split(h.body(32768),'\n');if(rows.size()<23||rows[0].compare(0,7,"http://")!=0)throw std::runtime_error("Invalid Google QR response");std::vector<std::string> qr(rows.begin()+1,rows.end()-1);if(qr.size()>65||qr.size()<21)throw std::runtime_error("Invalid QR size");for(size_t i=0;i<qr.size();++i)if(qr[i].size()!=qr.size()||qr[i].find_first_not_of("01")!=std::string::npos)throw std::runtime_error("Invalid QR data");Lock l(modelLock);model.googleLink=rows[0];model.googleQR=qr;model.googleStatus="Waiting for approval on your phone...";model.googleOverlay=true;}
 else if(c.type==9){Model m;{Lock l(modelLock);m=model;}if(m.googleOverlay&&m.paired){Http h;h.open(m.host,m.port,"/api/google-status",m.key);std::string state=h.body(64);if(state=="connected"){selectCompanion();Lock l(modelLock);model.googleOverlay=false;model.googleStatus="Connected";model.status="Google Drive connected. Choose it from All sources.";}else{Lock l(modelLock);model.googleStatus=state=="error"?"Sign-in failed. Close and try again.":state=="expired"?"Sign-in expired. Close and try again.":"Waiting for approval on your phone...";}}}
 else if(c.type==11)startBugReport();else if(c.type==12)checkBugReport();else if(c.type==15)sendXbbmReport();else if(c.type==16)checkXbbmReport();}
 catch(const TransferCanceled&){status("Request canceled.");}catch(const std::exception&e){if(c.type==15){Lock l(modelLock);model.xbbm.working=false;model.reportState=5;}if(c.type==11){Lock l(modelLock);if(model.reportState)model.reportState=5;}status(std::string("Error: ")+e.what());}{Lock l(modelLock);model.busy=!commands.empty();}}return 0;}
static bool transferAllowed(const Job&j){Lock l(modelLock);int i=jobIndex(j);return !quitting&&!model.pauseAll&&i>=0&&model.jobs[i].state==1;}
static void progress(const Job&j,U64 done,double speed){Lock l(modelLock);int i=jobIndex(j);if(i>=0){model.jobs[i].done=done;model.jobs[i].speed=speed;}}
static void phase(const Job&j,const std::string&name){
 {Lock l(modelLock);int i=jobIndex(j);if(i>=0)model.jobs[i].phase=name;}
 logText("Transfer phase: "+name+" | "+j.name);
}
static void download(const Job&j){
 SMB::Login login;
 if(j.smb){
  Lock l(modelLock);
  if(!hasSmbLogin(j))throw std::runtime_error("Sign in to this SMB server to resume");
  login=activeSmb;
 }
 phase(j,"Preparing storage");
 std::string directory=parent(j.dest,'\\');makeDirs(directory);
 if(exists(j.dest))throw std::runtime_error("Destination already exists. It was left unchanged.");
 const std::string source=j.smb?"smb:"+enc(j.user)+"@":"";
 std::string part=directory+"\\"+partialName(source+j.host+":"+num((U64)j.port)+"/"+j.path+"/"+j.dest),meta=part+".id";
 std::string identity=source+enc(j.host)+"\t"+num((U64)j.port)+"\t"+enc(j.path)+"\t"+enc(j.dest)+"\t"+num(j.size)+"\t"+j.etag;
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
 Http h(&j);
 SMB::Reader smb;
 if(j.smb)smb.open(login,j,checkSmb);
 else{
  U64 requested=offset<j.size?offset:0;
  h.open(j.host,j.port,"/api/file?path="+enc(j.path),j.key,requested,j.etag);
  if((requested&&h.code!=206)||h.length!=j.size-requested)throw std::runtime_error("Source size or resume response changed. Refresh and queue again.");
  if(j.etag!="-"&&h.etag!=j.etag)throw std::runtime_error("Source identity changed. Refresh and queue again.");
  if(requested&&h.range!="bytes "+num(requested)+"-"+num(j.size-1)+"/"+num(j.size))throw std::runtime_error("Invalid resume range from server");
 }
 logText("Transfer source confirmed: "+num(j.size)+" bytes; resume "+num(offset));
 phase(j,"Opening storage");
 // Allocate before opening the destination so allocation failure cannot leak its handle.
 std::vector<char>buffer((j.smb?64:16)*1024);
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
   const int wanted=(int)std::min((U64)buffer.size(),j.size-written);
   const int n=j.smb?smb.read(&buffer[0],wanted,written):h.read(&buffer[0],wanted);
   if(n>wanted)throw std::runtime_error("Server returned more data than requested");
   if(n<=0)throw std::runtime_error("Connection ended before the file was complete. Resume it in Transfers.");
   if(first)phase(j,"Writing data");
   DWORD count=0;
   if(!WriteFile(file,&buffer[0],n,&count,NULL)||count!=(DWORD)n)throw std::runtime_error(winError("Storage write failed"));
   if(first){phase(j,"Downloading");first=false;}
   written+=count;DWORD now=GetTickCount();
   if(now-last>=200){progress(j,written,(double)(written-lastBytes)*1000/(now-last));last=now;lastBytes=written;}
   if(now-lastLogged>=5000){logText("Transfer progress: "+num(written)+" / "+num(j.size)+" | "+j.name);lastLogged=now;}
   Sleep(1); // Yield between storage chunks so title/system work can run.
  }
  if(j.smb)smb.verify(j);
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
#include "input_control.h"
#ifndef TRANSFER360_RUNTIME_TEST

#include "gpu.h"
static HANDLE startWorker(LPTHREAD_START_ROUTINE entry,DWORD processor){
 HANDLE h=CreateThread(NULL,256*1024,entry,NULL,CREATE_SUSPENDED,NULL);
 if(h){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);XSetThreadProcessor(h,processor);ResumeThread(h);}
 return h;
}
static bool running(HANDLE h){if(!h)return false;DWORD code=0;return GetExitCodeThread(h,&code)&&code==STILL_ACTIVE;}
static void renderShutdown(GPU&gpu){Model frame;{Lock l(modelLock);frame=makeFrameModel(model);}gpu.begin();draw(gpu,frame,GetTickCount());gpu.end();Sleep(1);}
extern "C" void __cdecl main(){if(GetFileAttributes("D:\\update-stage\\transaction.txt")!=INVALID_FILE_ATTRIBUTES&&GetFileAttributes("D:\\install.xex")!=INVALID_FILE_ATTRIBUTES){XLaunchNewImage("D:\\install.xex",0);return;}InitializeCriticalSection(&modelLock);InitializeCriticalSection(&logLock);ioWake=CreateEvent(NULL,FALSE,FALSE,NULL);logText("Starting Transfer360 " TRANSFER360_VERSION);mountDrive("Hdd1:","\\Device\\Harddisk0\\Partition1");mountDrive("Usb0:","\\Device\\Mass0");mountDrive("Usb1:","\\Device\\Mass1");mountDrive("Usb2:","\\Device\\Mass2");load();if(model.destination.empty()){const char*roots[]={"Hdd1:","Usb0:","D:"};for(int i=0;i<3;++i)if(exists(std::string(roots[i])+"\\")){model.destination=std::string(roots[i])+"\\Transfers";break;}}localList("");XNetStartupParams params;ZeroMemory(&params,sizeof(params));params.cfgSizeOfStruct=sizeof(params);params.cfgFlags=XNET_STARTUP_BYPASS_SECURITY;params.cfgSockDefaultRecvBufsizeInK=128;params.cfgSockDefaultSendBufsizeInK=32;int rc=XNetStartup(&params);WSADATA wsa;if(rc||WSAStartup(MAKEWORD(2,2),&wsa))status("Error: Network startup failed. Check the Xbox network settings.");HANDLE io=startWorker(ioWorker,3);GPU gpu;if(!gpu.init()){logText("Fatal: could not initialize graphics or load assets");XLaunchNewImage(NULL,0);return;}HANDLE control=startWorker(controlWorker,2),transfers=startWorker(downloadWorker,4),updates=startWorker(updateWorker,5);if(!io||!control||!transfers||!updates)status("Error: Could not start background workers. Restart the app.");if(model.xbbm.automatic&&updates)queueGitHubCheck();if(!model.direct&&model.paired)enqueueCommand(2,"");Stick stick;WORD old=0;bool leftTrigger=false;int padIndex=0;DWORD repeat=0;WORD lastDpad=0;bool screenSaverBlocked=false;DWORD nextGooglePoll=0,nextReportPoll=0;while(!exitNow&&!launchInstaller){XINPUT_STATE state;ZeroMemory(&state,sizeof(state));bool got=false;for(int i=0;i<4;++i)if(XInputGetState(i,&state)==ERROR_SUCCESS){padIndex=i;got=true;break;}WORD now=got?state.Gamepad.wButtons:0,pressed=now&~old;old=now;DWORD tick=GetTickCount();int d=stick.update(got?state.Gamepad.sThumbLX:0,got?state.Gamepad.sThumbLY:0,tick);WORD dp=now&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT);if(dp){if(dp!=lastDpad){repeat=tick+400;d=dp&XINPUT_GAMEPAD_DPAD_UP?1:dp&XINPUT_GAMEPAD_DPAD_DOWN?2:dp&XINPUT_GAMEPAD_DPAD_LEFT?3:4;}else if((LONG)(tick-repeat)>=0){repeat=tick+150;d=dp&XINPUT_GAMEPAD_DPAD_UP?1:dp&XINPUT_GAMEPAD_DPAD_DOWN?2:dp&XINPUT_GAMEPAD_DPAD_LEFT?3:4;}}lastDpad=dp;if(d)handleDirection(d);bool trigger=got&&state.Gamepad.bLeftTrigger>30;if(pressed||(trigger&&!leftTrigger))buttons(pressed,trigger&&!leftTrigger);leftTrigger=trigger;if((LONG)(tick-nextGooglePoll)>=0){bool poll=false;{Lock l(modelLock);poll=model.googleOverlay&&!model.busy;}if(poll)enqueueCommand(9);nextGooglePoll=tick+2500;}if((LONG)(tick-nextReportPoll)>=0){bool poll=false;{Lock l(modelLock);poll=model.xbbm.page==XBBM::Report&&model.reportState!=6&&!model.reportId.empty()&&model.paired&&!model.busy;}if(poll)enqueueCommand(16);nextReportPoll=tick+10000;}Model frame;{Lock l(modelLock);frame=makeFrameModel(model);}bool active=frame.totalActive>0||frame.updateDialog==2;gpu.begin();draw(gpu,frame,tick,frame.passwordVisible?&editPassword:NULL);gpu.end();if(active!=screenSaverBlocked){XEnableScreenSaver(active?FALSE:TRUE);screenSaverBlocked=active;}}InterlockedExchange(&quitting,1);{Lock l(modelLock);model.status="Stopping downloads and saving partial files...";saveLocked();}
 DWORD stopping=GetTickCount();while((running(control)||running(transfers)||running(updates))&&GetTickCount()-stopping<10000)renderShutdown(gpu);
 logText("Returning to system dashboard");{Lock l(modelLock);saveLocked();}InterlockedExchange(&ioStopping,1);SetEvent(ioWake);
 stopping=GetTickCount();while(running(io)&&GetTickCount()-stopping<3000)renderShutdown(gpu);
 SMB::clearPassword(draftPassword);SMB::clearPassword(editPassword);SMB::clearPassword(activeSmb.password);
 XEnableScreenSaver(TRUE);if(launchInstaller&&!running(control)&&!running(transfers)&&!running(updates)&&!running(io))XLaunchNewImage("D:\\install.xex",0);XLaunchNewImage(NULL,0);}

#endif // TRANSFER360_RUNTIME_TEST
