#define NOMINMAX
#ifdef TRANSFER360_HOST
#include <arpa/inet.h>
#include <chrono>
#include <cstdint>
#include <netdb.h>
#include <poll.h>
#else
#include <xtl.h>
#endif
#include <fcntl.h>
#include "compat.h"
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-share-enum.h>
#include <smb2/smb2-errors.h>
#include "smb.h"

namespace t360 { namespace SMB {
static const size_t maxEntries=10000;
static const unsigned long timeoutMs=15000;

static bool component(const std::string& name){
 if(name.empty()||name=="."||name==".."||name.size()>768)return false;
 for(size_t i=0;i<name.size();++i){
  unsigned char ch=name[i];
  if(ch<32||ch=='/'||ch=='\\'||ch==':'||ch=='?'||ch=='*')return false;
 }
 return true;
}

static bool shareName(const std::string& name){
 if(!component(name))return false;
 if(name.size()!=4||name[3]!='$')return true;
 return !((name[0]=='i'||name[0]=='I')&&(name[1]=='p'||name[1]=='P')&&(name[2]=='c'||name[2]=='C'));
}

static char lowerAscii(char ch){return ch>='A'&&ch<='Z'?(char)(ch-'A'+'a'):ch;}

static std::string trimmedAddress(const std::string& text){
 const size_t first=text.find_first_not_of(" \t\r\n");
 return first==std::string::npos?"":text.substr(first,text.find_last_not_of(" \t\r\n")-first+1);
}

const char* addressError(const std::string& text){
 std::string scheme=trimmedAddress(text);
 std::transform(scheme.begin(),scheme.end(),scheme.begin(),lowerAscii);
 if(scheme.find("http://")==0||scheme.find("https://")==0)
  return "Use the SMB address, such as nas.home or smb://nas.home/Downloads.";
 return "Enter a server name or IPv4 address. You can add /Share.";
}

bool parseAddress(const std::string& text,Address& address,bool allowLegacyPort){
 std::string path=trimmedAddress(text);
 std::string prefix=path.substr(0,6);
 std::transform(prefix.begin(),prefix.end(),prefix.begin(),lowerAscii);
 const bool uri=prefix=="smb://";
 if(uri)path.erase(0,6);
 else if(path.compare(0,2,"\\\\")==0){
  path.erase(0,2);
  std::replace(path.begin(),path.end(),'\\','/');
 }
 if(!path.empty()&&path[path.size()-1]=='/')path.erase(path.size()-1);
 const size_t slash=path.find('/');
 const std::string endpoint=path.substr(0,slash);
 const size_t colon=endpoint.find(':');
 Address result;
 if(slash!=std::string::npos){
  result.share=path.substr(slash+1);
  if(uri)result.share=dec(result.share);
  if(!shareName(result.share))return false;
 }
 if(colon!=std::string::npos){
  const std::string port=endpoint.substr(colon+1);
  if(port.empty()||port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos)return false;
  result.port=atoi(port.c_str());
  if(result.port<1||result.port>65535||(!allowLegacyPort&&result.port!=445))return false;
 }
 std::string host=endpoint.substr(0,colon);
 if(!host.empty()&&host[host.size()-1]=='.')host.erase(host.size()-1);
 if(host.empty()||host.size()>253)return false;
 const std::vector<std::string> labels=split(host,'.');
 const bool numeric=host.find_first_not_of("0123456789.")==std::string::npos;
 if(numeric&&labels.size()!=4)return false;
 for(size_t i=0;i<labels.size();++i){
  const std::string& label=labels[i];
  if(label.empty()||label.size()>63||label[0]=='-'||label[label.size()-1]=='-'||
     label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=std::string::npos)return false;
  if(i)result.host+='.';
  if(numeric){
   if(label.size()>3||atoi(label.c_str())>255)return false;
   result.host+=num((U64)atoi(label.c_str()));
  }else result.host+=label;
 }
 std::transform(result.host.begin(),result.host.end(),result.host.begin(),lowerAscii);
 address=result;
 return true;
}

std::string formatAddress(const Address& address){
 return address.host+(address.port==445?"":":"+num(address.port))+(address.share.empty()?"":"/"+address.share);
}

bool validUser(const std::string& user){
 const size_t slash=user.find('\\');
 return !user.empty()&&user.size()<=128&&user.find_first_of("\t\r\n")==std::string::npos&&
     (slash==std::string::npos||(slash>0&&slash+1<user.size()&&user.find('\\',slash+1)==std::string::npos));
}

void clearPassword(std::string& password){
 if(!password.empty()){
  volatile char* bytes=&password[0];
  for(size_t i=0;i<password.size();++i)bytes[i]=0;
 }
 password.clear();
}

static unsigned long ticks(){
#ifdef TRANSFER360_HOST
 return (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(
     std::chrono::steady_clock::now().time_since_epoch()).count();
#else
 return GetTickCount();
#endif
}

static std::string resolveHost(const std::string& host,Check check,const void* owner){
 if(inet_addr(host.c_str())!=INADDR_NONE)return host;
 in_addr resolved;
#ifdef TRANSFER360_HOST
 addrinfo hints;
 std::memset(&hints,0,sizeof(hints));
 hints.ai_family=AF_INET;
 hints.ai_socktype=SOCK_STREAM;
 addrinfo* result=NULL;
 if(getaddrinfo(host.c_str(),NULL,&hints,&result)!=0||!result)
  throw std::runtime_error("Server name could not be resolved. Try its local IP address.");
 resolved=reinterpret_cast<sockaddr_in*>(result->ai_addr)->sin_addr;
 freeaddrinfo(result);
#else
 XNDNS* dns=NULL;
 if(XNetDnsLookup(host.c_str(),NULL,&dns)!=0||!dns)
  throw std::runtime_error("Server name could not be resolved. Try its local IP address.");
 try{
  const unsigned long started=ticks();
  while(dns->iStatus==WSAEINPROGRESS&&ticks()-started<10000){
   if(check)check(owner);
   Sleep(50);
  }
  if(dns->iStatus!=0||!dns->cina)
   throw std::runtime_error("Server name could not be resolved. Try its local IP address.");
  resolved=dns->aina[0];
 }catch(...){XNetDnsRelease(dns);throw;}
 XNetDnsRelease(dns);
#endif
 const unsigned long ip=ntohl(resolved.s_addr);
 return num((ip>>24)&255)+"."+num((ip>>16)&255)+"."+num((ip>>8)&255)+"."+num(ip&255);
}

static std::string fileIdentity(const smb2_stat_64& st){
 // Use fields supplied consistently by QUERY_DIRECTORY and QUERY_INFO.
 return num(st.smb2_mtime)+"."+num(st.smb2_mtime_nsec)+"."
     +num(st.smb2_ctime)+"."+num(st.smb2_ctime_nsec)+"."
     +num(st.smb2_btime)+"."+num(st.smb2_btime_nsec);
}

static bool usable(const smb2_stat_64& st){
 return !(st.smb2_attributes&SMB2_FILE_ATTRIBUTE_REPARSE_POINT)&&
     (st.smb2_type==SMB2_TYPE_FILE||st.smb2_type==SMB2_TYPE_DIRECTORY);
}

struct Reply {
 int status;
 void* data;
 bool ready;
 Reply():status(0),data(NULL),ready(false){}
};

static void completed(smb2_context*,int status,void* data,void* opaque){
 Reply& reply=*static_cast<Reply*>(opaque);
 reply.status=status;
 reply.data=data;
 reply.ready=true;
}

static void sharesCompleted(smb2_context* ctx,int status,void* data,void* opaque){
 if(status!=0&&data){
  smb2_free_data(ctx,data);
  data=NULL;
 }
 completed(ctx,status,data,opaque);
}

class Session {
 smb2_context* ctx;
 Reply reply;
 Check check;
 const void* owner;
 Session(const Session&);
 Session& operator=(const Session&);

 enum Request { FileRequest, ConnectRequest, ShareListRequest, ReadRequest };
 const char* connectFailure(bool timedOut) const {
  switch(smb2_get_connect_stage(ctx)){
   case SMB2_CONNECT_NEGOTIATE:
    return timedOut?"SMB2/3 handshake timed out.":"SMB2/3 handshake failed. Check the server's SMB settings.";
   case SMB2_CONNECT_SIGN_IN:
    return timedOut?"SMB sign-in timed out.":"SMB sign-in failed after connecting to the server.";
   case SMB2_CONNECT_SHARE:
    return timedOut?"SMB share did not respond in time.":"Signed in, but could not open the SMB share.";
   default:
    return timedOut?"TCP connection to the SMB server timed out.":"SMB TCP connection failed. Check the Xbox network and file sharing.";
  }
 }
 void fail(Request request,const char* fallback){
  const uint32_t nt=(uint32_t)smb2_get_nterror(ctx);
  if(request==ShareListRequest)throw std::runtime_error("Could not list shares. Add /Share to the server address.");
  if(request==ConnectRequest){
   if(nt==SMB2_STATUS_LOGON_FAILURE||nt==SMB2_STATUS_WRONG_PASSWORD||nt==SMB2_STATUS_NO_SUCH_USER||
      nt==SMB2_STATUS_ACCOUNT_RESTRICTION||nt==SMB2_STATUS_ACCOUNT_DISABLED||
      nt==SMB2_STATUS_PASSWORD_EXPIRED||nt==SMB2_STATUS_ACCOUNT_EXPIRED||nt==SMB2_STATUS_ACCOUNT_LOCKED_OUT)
    throw std::runtime_error("Server rejected the SMB sign-in. Check the username and password.");
   if(nt==SMB2_STATUS_BAD_NETWORK_NAME||nt==SMB2_STATUS_OBJECT_NAME_NOT_FOUND||nt==SMB2_STATUS_OBJECT_PATH_NOT_FOUND)
    throw std::runtime_error("SMB share not found. Check its name.");
   const char* detail=smb2_get_error(ctx);
   if(std::strstr(detail,"signing")||std::strstr(detail,"Signing")||std::strstr(detail,"signature"))
    throw std::runtime_error("SMB signing failed. Check the server's SMB settings and account.");
   if(nt==SMB2_STATUS_ACCESS_DENIED||nt==SMB2_STATUS_NETWORK_ACCESS_DENIED){
    if(smb2_get_connect_stage(ctx)==SMB2_CONNECT_SHARE)
     throw std::runtime_error("SMB share access denied. Give your account read access to the share.");
    if(smb2_get_connect_stage(ctx)==SMB2_CONNECT_SIGN_IN)
     throw std::runtime_error("SMB sign-in denied. Check the account's access on the server.");
   }
   throw std::runtime_error(connectFailure(false));
  }else if(reply.status==-EACCES||reply.status==-EPERM)
   throw std::runtime_error("SMB access denied. Check the account's share permissions.");
  throw std::runtime_error(fallback);
 }

 int wait(int started,const char* failure,Request request=FileRequest){
  try{
   if(started!=0)fail(request,failure);
   const unsigned long start=ticks();
   while(!reply.ready){
    if(check)check(owner);
    if(ticks()-start>=timeoutMs)throw std::runtime_error(request==ConnectRequest?connectFailure(true):
         "SMB server timed out. Check the server and the Xbox network.");
    const t_socket fd=smb2_get_fd(ctx);
    if(!SMB2_VALID_SOCKET(fd))fail(request,failure);
    pollfd ready;
    ready.fd=fd;
    ready.events=(short)smb2_which_events(ctx);
    ready.revents=0;
    const int polled=poll(&ready,1,100);
    if(polled<0){
#ifdef TRANSFER360_HOST
     if(errno==EINTR)continue;
#else
     if(WSAGetLastError()==WSAEINTR)continue;
#endif
     fail(request,failure);
    }
    const int serviced=smb2_service(ctx,ready.revents);
    if(serviced<0&&(!reply.ready||reply.status>=0))fail(request,failure);
   }
   if(reply.status<0||(request!=ReadRequest&&reply.status!=0))fail(request,failure);
   return reply.status;
  }catch(...){
   // Complete outstanding callbacks while their buffers still exist.
   smb2_destroy_context(ctx);
   ctx=NULL;
   throw;
  }
 }

 public:
 Session(Check check,const void* owner=NULL):ctx(NULL),check(check),owner(owner){}
 ~Session(){smb2_destroy_context(ctx);}

 void connect(const Login& login,const std::string& share){
  if(check)check(owner);
  const std::string ip=resolveHost(login.address.host,check,owner);
  ctx=smb2_init_context();
  if(!ctx)throw std::runtime_error("Could not start SMB");
  smb2_set_authentication(ctx,SMB2_SEC_NTLMSSP);
  smb2_set_security_mode(ctx,SMB2_NEGOTIATE_SIGNING_ENABLED|SMB2_NEGOTIATE_SIGNING_REQUIRED);
  smb2_set_sign(ctx,1);
  const size_t slash=login.user.find('\\');
  if(slash!=std::string::npos)smb2_set_domain(ctx,login.user.substr(0,slash).c_str());
  smb2_set_user(ctx,login.user.substr(slash==std::string::npos?0:slash+1).c_str());
  smb2_set_password(ctx,login.password.c_str());
  const std::string server=ip+(login.address.port==445?"":":"+num(login.address.port));
  reply=Reply();
  wait(smb2_connect_share_async(ctx,server.c_str(),share.c_str(),NULL,completed,&reply),NULL,ConnectRequest);
 }

 std::vector<Entry> shares(){
  reply=Reply();
  wait(smb2_share_enum_async(ctx,SMB2_SHARE_INFO_1,sharesCompleted,&reply),
       "Could not list shares.",ShareListRequest);
  smb2_share_enum_reply* shares=static_cast<smb2_share_enum_reply*>(reply.data);
  std::vector<Entry> entries;
  if(!shares)throw std::runtime_error("SMB server returned no share list");
  try{
   for(uint32_t i=0;i<shares->entries_read&&entries.size()<maxEntries;++i){
    const smb2_share_info_1& share=shares->share_info.info_1[i];
    if(!share.netname||(share.type&3)!=SMB2_SHARE_TYPE_DISKTREE||(share.type&SMB2_SHARE_TYPE_HIDDEN))continue;
    Entry entry;
    entry.name=share.netname;
    if(!shareName(entry.name)||entry.name[entry.name.size()-1]=='$')continue;
    entry.path=entry.name;
    entry.dir=true;
    entries.push_back(entry);
   }
  }catch(...){smb2_free_data(ctx,shares);throw;}
  smb2_free_data(ctx,shares);
  return entries;
 }

 std::vector<Entry> directory(const std::string& relative,const std::string& prefix){
  reply=Reply();
  wait(smb2_opendir_async(ctx,relative.c_str(),completed,&reply),"Could not open this SMB folder");
  smb2dir* dir=static_cast<smb2dir*>(reply.data);
  if(!dir)throw std::runtime_error("SMB server returned no folder data");
  std::vector<Entry> entries;
  while(smb2dirent* item=smb2_readdir(ctx,dir)){
   if(check)check(owner);
   Entry entry;
   if(!item->name||!usable(item->st))continue;
   entry.name=item->name;
   if(!component(entry.name))continue;
   if(entries.size()>=maxEntries)throw std::runtime_error("This SMB folder has more than 10,000 items");
   entry.dir=item->st.smb2_type==SMB2_TYPE_DIRECTORY;
   entry.path=prefix+"/"+entry.name;
   entry.size=item->st.smb2_size;
   entry.etag=fileIdentity(item->st);
   entries.push_back(entry);
  }
  smb2_closedir(ctx,dir);
  return entries;
 }

 smb2fh* open(const std::string& relative){
  reply=Reply();
  wait(smb2_open_async(ctx,relative.c_str(),O_RDONLY|O_NOFOLLOW,completed,&reply),"Could not open this SMB file");
  smb2fh* handle=static_cast<smb2fh*>(reply.data);
  if(!handle)throw std::runtime_error("SMB server returned no file handle");
  return handle;
 }

 smb2_stat_64 stat(smb2fh* handle){
  smb2_stat_64 st;
  std::memset(&st,0,sizeof(st));
  reply=Reply();
  wait(smb2_fstat_async(ctx,handle,&st,completed,&reply),"Could not check the SMB file");
  return st;
 }

 int read(smb2fh* handle,char* buffer,int size,U64 offset){
  reply=Reply();
  return wait(smb2_pread_async(ctx,handle,(uint8_t*)buffer,size,offset,completed,&reply),"Could not read the SMB file",ReadRequest);
 }
};

static std::string shareOf(const Login& login,const std::string& path){
 if(path.empty()||path.size()>2048)throw std::runtime_error("Choose an SMB share");
 const std::vector<std::string> parts=split(path,'/');
 for(size_t i=0;i<parts.size();++i)
  if(!component(parts[i]))throw std::runtime_error("Invalid SMB path");
 if(!shareName(parts[0])||(!login.address.share.empty()&&parts[0]!=login.address.share))
  throw std::runtime_error("Choose a share on the signed-in server");
 return parts[0];
}

static std::string relativeToShare(const std::string& path){
 const size_t slash=path.find('/');
 return slash==std::string::npos?"":path.substr(slash+1);
}

std::vector<Entry> list(const Login& login,const std::string& path,Check check){
 Session session(check);
 if(path.empty()){
  if(!login.address.share.empty()){
   Entry entry;
   entry.name=entry.path=login.address.share;
   entry.dir=true;
   return std::vector<Entry>(1,entry);
  }
  session.connect(login,"IPC$");
  return session.shares();
 }
 session.connect(login,shareOf(login,path));
 return session.directory(relativeToShare(path),path);
}

std::vector<Entry> manifest(const Login& login,const std::string& path,Check check){
 Session session(check);
 session.connect(login,shareOf(login,path));
 const std::string base=parent(path);
 const size_t trim=base.empty()?0:base.size()+1;
 std::vector<Entry> files;
 std::vector<std::string> pending(1,path);
 size_t examined=0;
 while(!pending.empty()){
  const std::string next=pending.back();
  pending.pop_back();
  if(next.size()>2048||std::count(next.begin(),next.end(),'/')>32)
   throw std::runtime_error("This SMB folder is nested too deeply");
  const std::vector<Entry> entries=session.directory(relativeToShare(next),next);
  examined+=entries.size();
  if(examined>maxEntries)throw std::runtime_error("Choose an SMB folder with at most 10,000 items");
  for(size_t i=0;i<entries.size();++i){
   Entry entry=entries[i];
   if(entry.dir)pending.push_back(entry.path);
   else{
    entry.name=entry.path.substr(trim);
    files.push_back(entry);
   }
  }
 }
 return files;
}

struct Reader::OpenFile {
 Session session;
 smb2fh* handle;
 OpenFile(const Login& login,const Job& job,Check check):session(check,&job),handle(NULL){
  session.connect(login,shareOf(login,job.path));
  handle=session.open(relativeToShare(job.path));
 }
};

Reader::~Reader(){delete file;}

void Reader::open(const Login& login,const Job& job,Check check){
 file=new OpenFile(login,job,check);
 verify(job);
}

int Reader::read(char* buffer,int size,U64 offset){return file->session.read(file->handle,buffer,size,offset);}

void Reader::verify(const Job& job){
 const smb2_stat_64 st=file->session.stat(file->handle);
 if(!usable(st)||st.smb2_type!=SMB2_TYPE_FILE||st.smb2_size!=job.size||fileIdentity(st)!=job.etag)
  throw std::runtime_error("The SMB file changed. Refresh and queue it again.");
}
}}
