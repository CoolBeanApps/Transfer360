#ifndef T360_TEST_PLATFORM_H
#define T360_TEST_PLATFORM_H
// POSIX adapters for running the actual native runtime functions in host tests.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cerrno>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/random.h>
#include <ctime>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <dirent.h>
typedef uint32_t DWORD;typedef uint16_t WORD;typedef uint16_t USHORT;typedef char* PCHAR;
typedef int32_t LONG;typedef int BOOL;typedef unsigned char BYTE;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define SOCKET_ERROR -1
#define INVALID_SOCKET -1
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_SHARE_READ 1
#define GENERIC_WRITE 0x40000000
#define OPEN_ALWAYS 4
#define CREATE_ALWAYS 2
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
#define FILE_BEGIN 0
#define GetFileExInfoStandard 0
#define ERROR_ALREADY_EXISTS EEXIST
#define WSAETIMEDOUT ETIMEDOUT
#define WSAEWOULDBLOCK EAGAIN
#define WSAEINTR EINTR
#define SD_BOTH SHUT_RDWR
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define STILL_ACTIVE 259
#define INFINITE 0xffffffffu
#define ZeroMemory(p,n) memset(p,0,n)
typedef int SOCKET;
struct SYSTEMTIME{WORD wYear,wMonth,wDayOfWeek,wDay,wHour,wMinute,wSecond,wMilliseconds;};
inline int XNetRandom(BYTE*data,DWORD size){return getrandom(data,size,0)==(ssize_t)size?0:-1;}
inline void GetSystemTime(SYSTEMTIME*out){std::time_t now=std::time(NULL);std::tm utc;gmtime_r(&now,&utc);out->wYear=utc.tm_year+1900;out->wMonth=utc.tm_mon+1;out->wDay=utc.tm_mday;}
struct CRITICAL_SECTION {std::recursive_timed_mutex mutex;};
inline void InitializeCriticalSection(CRITICAL_SECTION*){}
inline void EnterCriticalSection(CRITICAL_SECTION*p){p->mutex.lock();}
inline void LeaveCriticalSection(CRITICAL_SECTION*p){p->mutex.unlock();}
inline BOOL TryEnterCriticalSection(CRITICAL_SECTION*p){return p->mutex.try_lock()?TRUE:FALSE;}
inline DWORD GetTickCount(){static const auto start=std::chrono::steady_clock::now();return (DWORD)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();}
inline void Sleep(DWORD ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
inline LONG InterlockedExchange(volatile LONG*p,LONG v){return __sync_lock_test_and_set(p,v);}
inline LONG InterlockedIncrement(volatile LONG*p){return __sync_add_and_fetch(p,1);}
inline int WSAGetLastError(){return errno;}
inline DWORD GetLastError(){return errno;}
inline int closesocket(SOCKET s){return close(s);}
inline int ioctlsocket(SOCKET s,long request,u_long*value){return ioctl(s,request,value);}
inline int hostSelect(int,fd_set*r,fd_set*w,fd_set*e,timeval*t){return ::select(FD_SETSIZE,r,w,e,t);}
inline int hostSetsockopt(int s,int level,int opt,const char*value,int size){
 if(opt==0x5801)return 0;
 if((opt==SO_RCVTIMEO||opt==SO_SNDTIMEO)&&size==(int)sizeof(int)){int ms=*(const int*)value;timeval t={ms/1000,(ms%1000)*1000};return ::setsockopt(s,level,opt,&t,sizeof(t));}
 return ::setsockopt(s,level,opt,value,size);
}
inline int hostRecvfrom(int s,char*b,int n,int f,sockaddr*a,int*size){socklen_t len=*size;int out=(int)::recvfrom(s,b,n,f,a,&len);*size=len;return out;}
#define select hostSelect
#define setsockopt hostSetsockopt
#define recvfrom hostRecvfrom
#define _strtoui64 strtoull
#define _stricmp strcasecmp
template<size_t N,typename... A>int sprintf_s(char(&b)[N],const char*f,A...a){return snprintf(b,N,f,a...);}
struct TestGate {
 std::mutex m;std::condition_variable cv;bool enabled=false,entered=false,released=false;
 void arm(){std::lock_guard<std::mutex>l(m);enabled=true;entered=false;released=false;}
 void block(){std::unique_lock<std::mutex>l(m);if(!enabled)return;entered=true;cv.notify_all();cv.wait(l,[this]{return released;});}
 bool await(int ms){std::unique_lock<std::mutex>l(m);return cv.wait_for(l,std::chrono::milliseconds(ms),[this]{return entered;});}
 void release(){std::lock_guard<std::mutex>l(m);released=true;enabled=false;cv.notify_all();}
};
static TestGate settingsGate,writeGate;
static std::string testRoot;
inline std::string hostPath(const std::string&p){size_t colon=p.find(':');if(colon!=std::string::npos){std::string out=testRoot+"/"+p.substr(0,1);for(size_t i=colon+1;i<p.size();++i)out+=p[i]=='\\'?'/':p[i];return out;}return p;}
inline FILE* hostFopen(const char*name,const char*mode){std::string p=name;if((p=="D:\\transfer360.cfg"||p=="D:\\transfer360.cfg.new")&&strchr(mode,'w'))settingsGate.block();return ::fopen(hostPath(p).c_str(),mode);}
#define fopen hostFopen
union ULARGE_INTEGER {uint64_t QuadPart;};union LARGE_INTEGER {int64_t QuadPart;};
struct TestHandle {int fd=-1;int kind=0;std::mutex m;std::condition_variable cv;bool signal=false,manual=false;DIR*dir=nullptr;std::string path;};
typedef TestHandle* HANDLE;
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
struct WIN32_FILE_ATTRIBUTE_DATA{DWORD dwFileAttributes,nFileSizeHigh,nFileSizeLow;};
struct WIN32_FIND_DATA{DWORD dwFileAttributes,nFileSizeHigh,nFileSizeLow;char cFileName[512];};
inline DWORD GetFileAttributes(const char*p){struct stat s;if(stat(hostPath(p).c_str(),&s))return INVALID_FILE_ATTRIBUTES;return S_ISDIR(s.st_mode)?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL;}
inline BOOL CreateDirectory(const char*p,void*){return mkdir(hostPath(p).c_str(),0700)==0;}
inline BOOL DeleteFile(const char*p){return unlink(hostPath(p).c_str())==0;}
inline BOOL MoveFile(const char*a,const char*b){struct stat st;if(!stat(hostPath(b).c_str(),&st)){errno=EEXIST;return FALSE;}return rename(hostPath(a).c_str(),hostPath(b).c_str())==0;}
inline BOOL MoveFileEx(const char*a,const char*b,DWORD){return rename(hostPath(a).c_str(),hostPath(b).c_str())==0;}
inline BOOL GetFileAttributesEx(const char*p,int,WIN32_FILE_ATTRIBUTE_DATA*out){struct stat s;if(stat(hostPath(p).c_str(),&s))return FALSE;out->dwFileAttributes=S_ISDIR(s.st_mode)?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL;out->nFileSizeHigh=(uint64_t)s.st_size>>32;out->nFileSizeLow=(DWORD)s.st_size;return TRUE;}
inline BOOL GetDiskFreeSpaceEx(const char*p,ULARGE_INTEGER*a,ULARGE_INTEGER*t,ULARGE_INTEGER*f){struct statvfs s;if(statvfs(hostPath(p).c_str(),&s))return FALSE;a->QuadPart=(uint64_t)s.f_bavail*s.f_frsize;t->QuadPart=(uint64_t)s.f_blocks*s.f_frsize;f->QuadPart=(uint64_t)s.f_bfree*s.f_frsize;return TRUE;}
inline HANDLE CreateFile(const char*p,DWORD,DWORD,void*,DWORD disposition,DWORD,void*){int fd=open(hostPath(p).c_str(),O_WRONLY|O_CREAT|(disposition==CREATE_ALWAYS?O_TRUNC:0),0600);if(fd<0)return INVALID_HANDLE_VALUE;auto*h=new TestHandle;h->fd=fd;return h;}
inline BOOL SetFilePointerEx(HANDLE h,LARGE_INTEGER p,void*,DWORD){return lseek(h->fd,p.QuadPart,SEEK_SET)>=0;}
inline BOOL WriteFile(HANDLE h,const void*b,DWORD n,DWORD*written,void*){writeGate.block();ssize_t out=write(h->fd,b,n);*written=out<0?0:(DWORD)out;return out>=0;}
inline BOOL FlushFileBuffers(HANDLE h){return fsync(h->fd)==0;}
inline BOOL CloseHandle(HANDLE h){if(!h||h==INVALID_HANDLE_VALUE)return FALSE;if(h->fd>=0)close(h->fd);if(h->dir)closedir(h->dir);delete h;return TRUE;}
inline BOOL FindNextFile(HANDLE h,WIN32_FIND_DATA*out){while(auto*e=readdir(h->dir)){struct stat s;std::string p=h->path+"/"+e->d_name;if(stat(p.c_str(),&s))continue;strncpy(out->cFileName,e->d_name,sizeof(out->cFileName));out->dwFileAttributes=S_ISDIR(s.st_mode)?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL;out->nFileSizeHigh=(uint64_t)s.st_size>>32;out->nFileSizeLow=(DWORD)s.st_size;return TRUE;}return FALSE;}
inline HANDLE FindFirstFile(const char*p,WIN32_FIND_DATA*out){std::string path=hostPath(p);if(path.size()>2&&path.substr(path.size()-2)=="/*")path.resize(path.size()-2);DIR*d=opendir(path.c_str());if(!d)return INVALID_HANDLE_VALUE;auto*h=new TestHandle;h->dir=d;h->path=path;if(!FindNextFile(h,out)){CloseHandle(h);return INVALID_HANDLE_VALUE;}return h;}
inline BOOL FindClose(HANDLE h){return CloseHandle(h);}
inline HANDLE CreateEvent(void*,BOOL manual,BOOL initial,const char*){auto*h=new TestHandle;h->kind=1;h->manual=manual;h->signal=initial;return h;}
inline BOOL SetEvent(HANDLE h){if(!h)return FALSE;std::lock_guard<std::mutex>l(h->m);h->signal=true;h->cv.notify_all();return TRUE;}
inline DWORD WaitForSingleObject(HANDLE h,DWORD ms){std::unique_lock<std::mutex>l(h->m);bool out=h->cv.wait_for(l,std::chrono::milliseconds(ms),[h]{return h->signal;});if(out&&!h->manual)h->signal=false;return out?WAIT_OBJECT_0:WAIT_TIMEOUT;}

// Standard XInput button masks, used by the real controller action handler.
enum {XINPUT_GAMEPAD_DPAD_UP=0x0001,XINPUT_GAMEPAD_DPAD_DOWN=0x0002,
 XINPUT_GAMEPAD_DPAD_LEFT=0x0004,XINPUT_GAMEPAD_DPAD_RIGHT=0x0008,
 XINPUT_GAMEPAD_START=0x0010,XINPUT_GAMEPAD_BACK=0x0020,
 XINPUT_GAMEPAD_LEFT_THUMB=0x0040,XINPUT_GAMEPAD_RIGHT_THUMB=0x0080,
 XINPUT_GAMEPAD_LEFT_SHOULDER=0x0100,XINPUT_GAMEPAD_RIGHT_SHOULDER=0x0200,
 XINPUT_GAMEPAD_A=0x1000,XINPUT_GAMEPAD_B=0x2000,XINPUT_GAMEPAD_X=0x4000,XINPUT_GAMEPAD_Y=0x8000};

#endif
