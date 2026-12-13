#ifndef TRANSFER360_UPDATE_PLATFORM_H
#define TRANSFER360_UPDATE_PLATFORM_H
#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif
#include "update_install.h"
static std::string updatePath(const std::string&relative){std::string path="D:\\"+relative;std::replace(path.begin(),path.end(),'/','\\');return path;}
struct NativeUpdateFS:t360::UpdateFS{
 bool has(const std::string&path){return GetFileAttributes(updatePath(path).c_str())!=INVALID_FILE_ATTRIBUTES;}
 std::string read(const std::string&path){
  FILE*f=fopen(updatePath(path).c_str(),"rb");if(!f)throw std::runtime_error("Cannot read update file");
  std::string data;char buffer[8192];size_t n;bool failed=false;
  while((n=fread(buffer,1,sizeof(buffer),f))>0){if(data.size()+n>16*1024*1024){failed=true;break;}data.append(buffer,n);}
  if(ferror(f))failed=true;fclose(f);if(failed)throw std::runtime_error("Cannot read complete update file");return data;
 }
 void put(const std::string&relative,const std::string&data){
  std::string path=updatePath(relative),tmp=path+".t3new";
  for(size_t i=3;i<path.size();++i)if(path[i]=='\\'){std::string dir=path.substr(0,i);if(!CreateDirectory(dir.c_str(),NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)throw std::runtime_error("Cannot create update folder");}
  HANDLE f=CreateFile(tmp.c_str(),GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
  if(f==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot write update file. Check free space.");
  DWORD n=0;bool ok=WriteFile(f,data.data(),(DWORD)data.size(),&n,NULL)&&n==(DWORD)data.size();
  if(ok)ok=FlushFileBuffers(f)!=0;CloseHandle(f);
  if(!ok){DeleteFile(tmp.c_str());throw std::runtime_error("Could not save the complete update file");}
  if(!MoveFileEx(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFile(tmp.c_str());throw std::runtime_error("Could not replace an app file");}
 }
 void remove(const std::string&relative){if(has(relative)&&!DeleteFile(updatePath(relative).c_str()))throw std::runtime_error("Could not remove update marker");}
};
#endif
