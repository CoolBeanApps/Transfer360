#include "platform_shim.h"
#include "core.h"
#define TRANSFER360_RUNTIME_TEST
#include "../../native/main.cpp"
#include <iostream>
#include <fstream>
extern "C" int ObCreateSymbolicLink(KSTRING*,KSTRING*){return 0;}
static int failures=0;
static void require(bool value,const char*name){if(!value){std::cerr<<"FAIL: "<<name<<"\n";++failures;}else std::cout<<"PASS: "<<name<<"\n";}
static bool responsive(){if(!TryEnterCriticalSection(&modelLock))return false;Model frame=makeFrameModel(model);navigate(frame,3);LeaveCriticalSection(&modelLock);return true;}
static bool waitFor(bool(*fn)(),DWORD milliseconds){DWORD start=GetTickCount();while(GetTickCount()-start<milliseconds){if(fn())return true;Sleep(5);}return fn();}
static bool saved(){Lock l(modelLock);return saveRevision==completedSaveRevision;}
static std::string diskFile(const std::string&name){std::ifstream f(hostPath(name).c_str(),std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());}
static Job newJob(const std::string&name,const std::string&destination){
 Http h;h.open(model.host,model.port,"/api/list?path=local",model.key);std::vector<Entry>items=parseEntries(h.body());
 Job j;for(size_t i=0;i<items.size();++i)if(items[i].name==name){j.name=name;j.path=items[i].path;j.etag=items[i].etag;j.size=items[i].size;}
 if(j.path.empty())throw std::runtime_error("Fixture item missing: "+name);
 j.host=model.host;j.port=model.port;j.key=model.key;j.dest=destination;j.state=1;
 {Lock l(modelLock);model.jobs.push_back(j);saveLocked();}return j;
}
static bool payloadMatches(const std::string&path,size_t expected){std::string b=diskFile(path);if(b.size()!=expected)return false;for(size_t i=0;i<b.size();++i)if((unsigned char)b[i]!=(unsigned char)(i%256))return false;return true;}
int main(int argc,char**argv){
 if(argc<4){std::cerr<<"Usage: runtime_test WORKSPACE PORT TOKEN\n";return 2;}
 testRoot=argv[1];mkdir(testRoot.c_str(),0700);mkdir((testRoot+"/D").c_str(),0700);mkdir((testRoot+"/H").c_str(),0700);
 InitializeCriticalSection(&modelLock);InitializeCriticalSection(&logLock);
 model.host="127.0.0.1";model.port=atoi(argv[2]);model.key=argv[3];model.paired=true;model.destination="Hdd1:\\Transfers";
 try{checkUpdates();require(model.updateState==3&&model.updateVersion=="0.2.1-dev.2","native client receives a published update version from its paired companion");}
 catch(const std::exception&e){std::cerr<<"Update exception: "<<e.what()<<"\n";require(false,"native client receives a published update version from its paired companion");}
 ioWake=CreateEvent(NULL,FALSE,FALSE,NULL);std::thread writer([]{ioWorker(NULL);});
 settingsGate.arm();std::thread save([]{Lock l(modelLock);model.accent=2;saveLocked();});
 require(settingsGate.await(1500),"reached a deliberately stalled settings write");
 require(responsive(),"UI navigation/snapshot stays accessible while settings storage is stalled");
 remoteList("local");
 DWORD queueStart=GetTickCount();queueFiles("local/payload.bin","payload.bin",false);
 require(GetTickCount()-queueStart<500&&responsive(),"real download-enqueue path returns without waiting for the blocked settings writer");
 settingsGate.release();save.join();require(waitFor(saved,2000),"deferred settings and queue reach disk after the stall is released");
 try{
  Job complete=newJob("payload.bin","Hdd1:\\Transfers\\complete.bin");writeGate.arm();std::string failure;
  std::thread transfer([&]{try{download(complete);}catch(const std::exception&e){failure=e.what();}catch(...){failure="Unexpected cancellation";}});
  require(writeGate.await(2000),"real native transfer reached the deliberately blocked payload write");
  bool polls=true;for(int i=0;i<20;++i){polls=polls&&responsive();Sleep(2);}require(polls,"UI navigation/snapshots remain accessible while a payload write is stalled");
  writeGate.release();transfer.join();if(!failure.empty())std::cerr<<"Native download exception: "<<failure<<"\n";require(failure.empty(),"native HTTP-to-storage download completes without an exception");
  require(payloadMatches(complete.dest,1048576),"native download writes the exact 1 MiB payload");
  {Lock l(modelLock);require(model.jobs[jobIndex(complete)].state==3,"successful transfer becomes Complete");}
  bool refused=false;try{download(complete);}catch(const std::exception&e){refused=std::string(e.what()).find("already exists")!=std::string::npos;}
  require(refused&&payloadMatches(complete.dest,1048576),"retry never overwrites an existing completed destination");
  Job interrupted=newJob("restart.bin","Hdd1:\\Transfers\\resumed.bin");bool shortRead=false;
  try{download(interrupted);}catch(const std::exception&e){shortRead=std::string(e.what()).find("before the file was complete")!=std::string::npos;}
  require(shortRead&&!exists(interrupted.dest),"a deliberately truncated stream is rejected without finalizing the file");
  download(interrupted);require(payloadMatches(interrupted.dest,1048576),"native partial-file identity and HTTP Range resume reconstruct the exact payload");
  Job empty=newJob("empty.bin","Hdd1:\\Transfers\\empty.bin");download(empty);require(exists(empty.dest)&&diskFile(empty.dest).empty(),"zero-byte native download completes");
  Job stalled=newJob("stall.bin","Hdd1:\\Transfers\\stall.bin");std::atomic<bool>canceled(false);std::string unexpected;
  std::thread stalledRead([&]{try{Http h(&stalled);h.timeoutMs=3000;h.open(stalled.host,stalled.port,"/api/file?path="+enc(stalled.path),stalled.key);}catch(const TransferCanceled&){canceled=true;}catch(const std::exception&e){unexpected=e.what();}});
  DWORD start=GetTickCount();while(!exists(testRoot+"/stall-entered")&&GetTickCount()-start<2000)Sleep(5);
  require(exists(testRoot+"/stall-entered"),"server confirms it is withholding HTTP response headers");
  start=GetTickCount();{Lock l(modelLock);model.jobs[jobIndex(stalled)].state=2;}stalledRead.join();
  require(canceled&&unexpected.empty()&&GetTickCount()-start<700,"pausing cancels a stalled native HTTP header read promptly");
  require(responsive(),"UI remains accessible after the stalled network request is canceled");
  bool timedOut=false;start=GetTickCount();try{Http h;h.timeoutMs=180;h.open(model.host,model.port,"/api/file?path=local/timeout.bin",model.key);}catch(const std::exception&e){timedOut=std::string(e.what()).find("stopped responding")!=std::string::npos;}
  require(timedOut&&GetTickCount()-start<1000,"absolute native network deadline stops an unresponsive server");
  // Save pending states, then load them through the actual recovery code.
  {Lock l(modelLock);model.jobs[jobIndex(stalled)].state=1;saveLocked();}
  require(waitFor(saved,2000),"recovery queue is persisted");
  InterlockedExchange(&ioStopping,1);SetEvent(ioWake);writer.join();
  model=Model();load();bool pending=false,autoStart=false;for(size_t i=0;i<model.jobs.size();++i){if(model.jobs[i].state==2)pending=true;if(model.jobs[i].state==0||model.jobs[i].state==1)autoStart=true;}
  require(pending&&!autoStart&&model.paired,"restart preserves pairing and pauses unfinished jobs instead of auto-starting them");
  model.jobs.clear();require(persistState(model),"an intentionally empty queue saves successfully");model=Model();load();require(model.jobs.empty(),"an empty queue does not resurrect jobs from an older backup");
  std::string log=diskFile("D:\\transfer360.log");require(log.find("Writing data")!=std::string::npos&&log.find("Download complete")!=std::string::npos,"diagnostics record native transfer phases and completion");require(log.find(argv[3])==std::string::npos,"pairing key stays out of native logs");
 }catch(const std::exception&e){std::cerr<<"Runtime integration exception: "<<e.what()<<"\n";++failures;}
 if(writer.joinable()){InterlockedExchange(&ioStopping,1);SetEvent(ioWake);writer.join();}CloseHandle(ioWake);ioWake=NULL;
 return failures?1:0;
}
