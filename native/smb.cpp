#define NOMINMAX
#ifdef TRANSFER360_HOST
#include <chrono>
#include <cstdint>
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

bool parseAddress(const std::string& text,Address& address){
 const size_t slash=text.find('/');
 const std::string endpoint=text.substr(0,slash);
 const size_t colon=endpoint.find(':');
 Address result;
 if(slash!=std::string::npos){
  result.share=text.substr(slash+1);
  if(!shareName(result.share))return false;
 }
 if(colon!=std::string::npos){
  const std::string port=endpoint.substr(colon+1);
  if(port.empty()||port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos)return false;
  result.port=atoi(port.c_str());
  if(result.port<1||result.port>65535)return false;
 }
 const std::vector<std::string> octets=split(endpoint.substr(0,colon),'.');
 if(octets.size()!=4)return false;
 for(size_t i=0;i<octets.size();++i){
  const std::string& octet=octets[i];
  if(octet.empty()||octet.size()>3||octet.find_first_not_of("0123456789")!=std::string::npos)return false;
  const int value=atoi(octet.c_str());
  if(value>255)return false;
  if(i)result.host+='.';
  result.host+=num((U64)value);
 }
 address=result;
 return true;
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

 int wait(int started,const char* failure,bool byteResult=false){
  try{
   if(started!=0)throw std::runtime_error(failure);
   const unsigned long start=ticks();
   while(!reply.ready){
    if(check)check(owner);
    if(ticks()-start>=timeoutMs)throw std::runtime_error("SMB server timed out");
    const t_socket fd=smb2_get_fd(ctx);
    if(!SMB2_VALID_SOCKET(fd))throw std::runtime_error(failure);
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
     throw std::runtime_error(failure);
    }
    const int serviced=smb2_service(ctx,ready.revents);
    if(serviced<0&&(!reply.ready||reply.status>=0))throw std::runtime_error(failure);
   }
   if(reply.status==-EACCES||reply.status==-EPERM)throw std::runtime_error("SMB access denied. Check your sign-in and share permissions.");
   if(reply.status<0||(!byteResult&&reply.status!=0))throw std::runtime_error(failure);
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
  ctx=smb2_init_context();
  if(!ctx)throw std::runtime_error("Could not start SMB");
  smb2_set_authentication(ctx,SMB2_SEC_NTLMSSP);
  smb2_set_security_mode(ctx,SMB2_NEGOTIATE_SIGNING_ENABLED|SMB2_NEGOTIATE_SIGNING_REQUIRED);
  smb2_set_sign(ctx,1);
  const size_t slash=login.user.find('\\');
  if(slash!=std::string::npos)smb2_set_domain(ctx,login.user.substr(0,slash).c_str());
  smb2_set_user(ctx,login.user.substr(slash==std::string::npos?0:slash+1).c_str());
  smb2_set_password(ctx,login.password.c_str());
  const std::string server=login.address.host+(login.address.port==445?"":":"+num(login.address.port));
  reply=Reply();
  wait(smb2_connect_share_async(ctx,server.c_str(),share.c_str(),NULL,completed,&reply),
       "Could not connect over SMB. Check the address and sign-in.");
 }

 std::vector<Entry> shares(){
  reply=Reply();
  wait(smb2_share_enum_async(ctx,SMB2_SHARE_INFO_1,sharesCompleted,&reply),
       "Could not list shares. Try an address like 192.168.1.20/Share.");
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
  return wait(smb2_pread_async(ctx,handle,(uint8_t*)buffer,size,offset,completed,&reply),"Could not read the SMB file",true);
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
