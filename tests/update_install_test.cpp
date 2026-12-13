#include "runtime/platform_shim.h"
#include "core.h"
#include "update_platform.h"
#include <cassert>
#include <iostream>
#include <sys/wait.h>
using namespace t360;
struct FaultFS:NativeUpdateFS{
 int at,count;bool crash;
 FaultFS(int n,bool c):at(n),count(0),crash(c){}
 void put(const std::string&p,const std::string&data){
  NativeUpdateFS::put(p,data);
  for(int i=0;i<6;++i)if(p==updateFiles[i]&&++count==at){if(crash)::_exit(99);throw std::runtime_error("Injected disk failure");}
 }
};
static std::string oldFile(int i){return std::string(i>=4?"XEX2old":"old")+num(i);}
static std::string newFile(int i){return std::string(i>=4?"XEX2new":"new")+num(i);}
static void fixture(const std::string&root){
 testRoot=root;mkdir(root.c_str(),0700);mkdir((root+"/D").c_str(),0700);
 NativeUpdateFS fs;std::string manifest="TRANSFER360_UPDATE_V1\t0.3.0-dev.1\n";
 for(int i=0;i<6;++i){fs.put(updateFiles[i],oldFile(i));fs.put("update-stage/"+std::string(updateFiles[i]),newFile(i));manifest+=std::string(updateFiles[i])+"\t"+num(newFile(i).size())+"\t"+sha256(newFile(i))+"\n";}
 fs.put("update-stage/manifest.txt",manifest);fs.put("transfer360.cfg","PRIVATE_PAIRING_KEY");fs.put("transfer360-queue.txt","USER_QUEUE");
}
static void checkOld(){NativeUpdateFS fs;for(int i=0;i<6;++i)assert(fs.read(updateFiles[i])==oldFile(i));assert(fs.read("transfer360.cfg")=="PRIVATE_PAIRING_KEY"&&fs.read("transfer360-queue.txt")=="USER_QUEUE");assert(!fs.has("update-stage/transaction.txt"));}
int main(int argc,char**argv){
 assert(argc==2);std::string root=argv[1];
 assert(sha256("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
 assert(sha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 assert(sha256(std::string(1000000,'a'))=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
 for(int i=1;i<=6;++i){fixture(root+"/fail"+num(i));FaultFS fs(i,false);bool failed=false;try{installUpdate(fs);}catch(const std::exception&){failed=true;}assert(failed);checkOld();}
 for(int i=1;i<=6;++i){fixture(root+"/crash"+num(i));pid_t child=fork();assert(child>=0);if(child==0){FaultFS fs(i,true);installUpdate(fs);::_exit(1);}int status;waitpid(child,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==99);NativeUpdateFS fs;assert(fs.has("update-stage/transaction.txt"));bool recovered=false;try{installUpdate(fs);}catch(const std::exception&e){recovered=std::string(e.what()).find("rolled back")!=std::string::npos;}assert(recovered);checkOld();}
 fixture(root+"/success");NativeUpdateFS fs;installUpdate(fs);for(int i=0;i<6;++i)assert(fs.read(updateFiles[i])==newFile(i));assert(fs.read("transfer360.cfg")=="PRIVATE_PAIRING_KEY");
 fixture(root+"/corrupt");fs.put("update-stage/default.xex","XEX2CORRUPT");bool rejected=false;try{installUpdate(fs);}catch(const std::exception&){rejected=true;}assert(rejected);checkOld();
 fixture(root+"/missing-old");fs.remove("assets/icon.svg");FaultFS missing(3,false);try{installUpdate(missing);}catch(const std::exception&){}assert(!fs.has("assets/icon.svg"));
 fixture(root+"/damaged-staging");installUpdate(fs);fs.put("update-stage/transaction.txt","INSTALLING\n");fs.remove("update-stage/manifest.txt");bool restored=false;try{installUpdate(fs);}catch(const std::exception&e){restored=std::string(e.what()).find("rolled back")!=std::string::npos;}assert(restored);checkOld();
 std::cout<<"SHA-256 vectors, real file installation, six write failures, six terminated installs, restart recovery, absent-file rollback, corrupt staging and settings preservation passed.\n";
}
