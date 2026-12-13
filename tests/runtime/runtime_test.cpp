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
 // Exercise the actual A/B handler along the reported Settings route.
 model.tab=3;model.colorFocus=0;model.accent=0;model.settingsIndex=0;
 handleDirection(4);require(model.accent==0&&model.colorFocus==1,"Right selects a color without applying it");
 buttons(XINPUT_GAMEPAD_A);require(model.accent==1,"A applies the highlighted accent color");
 handleDirection(3);handleDirection(3);require(!model.sidebarFocus&&model.colorFocus==0,"Left stays within the color picker at its boundary");
 buttons(XINPUT_GAMEPAD_B);require(model.sidebarFocus&&model.tab==3,"B returns from Settings to its sidebar item");buttons(XINPUT_GAMEPAD_A);
 handleDirection(2);handleDirection(2);handleDirection(2);require(model.settingsIndex==3,"three Down presses reach Application updates in visual order");
 buttons(XINPUT_GAMEPAD_A);require(model.xbbm.page==XBBM::Updates,"Settings opens the real XBBM update module");buttons(XINPUT_GAMEPAD_B);require(model.xbbm.page==XBBM::Closed&&model.settingsIndex==3,"B closes XBBM to the same Settings row");
 try{
  checkXbbmUpdates();require(model.updateState==3&&model.updateVersion=="0.3.0-dev.1","XBBM parses the Transfer360 GitHub channel catalog");
  handleDirection(2);buttons(XINPUT_GAMEPAD_A);std::string first=model.reportId;
  require(model.xbbm.page==XBBM::Report&&first.size()==32&&!model.reportQR.empty()&&model.reportUpload.empty(),"Report a bug creates a private QR locally before any upload");
  checkXbbmReport();require(model.reportPhoneSaved&&!model.reportTxtSaved,"phone-first submission is shown independently from Xbox diagnostics");
  sendXbbmReport();require(model.reportPhoneSaved&&model.reportTxtSaved&&model.reportState==4,"explicit Xbox submission joins the phone report");
  require(model.reportUpload.find(model.key)==std::string::npos&&model.reportUpload.find(model.host)==std::string::npos,"XBBM payload excludes server addresses and credentials");
  std::string frozen=model.reportUpload;Sleep(10);sendXbbmReport();require(model.reportUpload==frozen,"report retries keep the original frozen diagnostic payload");
  buttons(XINPUT_GAMEPAD_B);handleDirection(1);require(model.settingsIndex==3,"closing a complete report restores working Settings navigation");
  buttons(XINPUT_GAMEPAD_A);model.xbbm.focus=2;buttons(XINPUT_GAMEPAD_A);require(model.updateDialog==1&&commands.empty(),"selecting install asks for confirmation before downloading");
  buttons(XINPUT_GAMEPAD_B);require(model.updateDialog==0&&commands.empty(),"canceling confirmation queues no install");
  model.xbbm.working=true;model.updateDialog=2;model.xbbm.focus=5;buttons(XINPUT_GAMEPAD_A);require(cancelUpdate==1,"the visible Cancel download button reaches the native cancellation flag");
  NativeUpdateFS cancelFs;cancelFs.put("updater.xex","XEX2old");bool canceled=false;try{downloadUpdate();}catch(const UpdateCanceled&){canceled=true;}
  require(canceled&&!launchInstaller&&model.updateDialog==0&&!model.pauseAll,"canceling preparation restores transfer state and never starts installation");
  cancelUpdate=0;model.xbbm.page=XBBM::Closed;model.updateDialog=0;model.reportState=0;
 }catch(const std::exception&e){std::cerr<<"XBBM integration exception: "<<e.what()<<"\n";++failures;}
 try{checkUpdates();require(model.updateState==3&&model.updateVersion=="0.3.0-dev.1","native client receives a published update version from its paired companion");}
 catch(const std::exception&e){std::cerr<<"Update exception: "<<e.what()<<"\n";require(false,"native client receives a published update version from its paired companion");}
 try{
  model.reportNonce="987654";model.reportState=2;startBugReport();require(model.reportState==3&&model.reportId.size()==32&&model.reportQR.size()>=21,"native report POST sends allowlisted diagnostics and renders a matching private QR");
  std::string diagnostic=diskFile("D:\\transfer360-report.txt");require(diagnostic.find(model.key)==std::string::npos&&diagnostic.find(model.host)==std::string::npos,"native diagnostic TXT excludes pairing credentials and server addresses");
  checkBugReport();require(model.reportState==4,"native report status detects phone submission");model.reportState=0;
  NativeUpdateFS fs;for(int i=0;i<6;++i)fs.put(updateFiles[i],i>=4?"XEX2old":"old");
  bool rejected=false;try{downloadUpdate();}catch(const std::exception&){rejected=true;}
  require(rejected&&!launchInstaller&&fs.read("default.xex")=="XEX2old"&&!model.pauseAll,"corrupt update payload is rejected before installed files change and previous pause setting is restored");
  downloadUpdate();require(launchInstaller&&model.updateDialog==3&&fs.read("default.xex")=="XEX2old","native updater stages and verifies all six files before requesting the separate installer");
  require(fs.read("install.xex")=="XEX2old","the current installer is copied to a separate launch file");
  installUpdate(fs);require(fs.read("default.xex")=="XEX2fixture"&&fs.read("updater.xex")=="XEX2fixture","staged GitHub update installs through the same routine used by the Xbox helper");
  require(model.paired&&model.key==argv[3],"update leaves current pairing and transfer configuration intact");
  launchInstaller=0;model.pauseAll=false;model.updateDialog=0;
 }catch(const std::exception&e){std::cerr<<"Support integration exception: "<<e.what()<<"\n";++failures;}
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
  {Lock l(modelLock);model.jobs[jobIndex(stalled)].state=1;model.xbbm.channel=0;model.xbbm.automatic=false;saveLocked();}
  require(waitFor(saved,2000),"recovery queue is persisted");
  InterlockedExchange(&ioStopping,1);SetEvent(ioWake);writer.join();
  model=Model();load();bool pending=false,autoStart=false;for(size_t i=0;i<model.jobs.size();++i){if(model.jobs[i].state==2)pending=true;if(model.jobs[i].state==0||model.jobs[i].state==1)autoStart=true;}
  require(!model.xbbm.automatic&&model.xbbm.channel==0,"XBBM channel and automatic-check preferences survive restart");
  require(pending&&!autoStart&&model.paired,"restart preserves pairing and pauses unfinished jobs instead of auto-starting them");
  model.jobs.clear();require(persistState(model),"an intentionally empty queue saves successfully");model=Model();load();require(model.jobs.empty(),"an empty queue does not resurrect jobs from an older backup");
  std::string log=diskFile("D:\\transfer360.log");require(log.find("Writing data")!=std::string::npos&&log.find("Download complete")!=std::string::npos,"diagnostics record native transfer phases and completion");require(log.find(argv[3])==std::string::npos,"pairing key stays out of native logs");
 }catch(const std::exception&e){std::cerr<<"Runtime integration exception: "<<e.what()<<"\n";++failures;}
 if(writer.joinable()){InterlockedExchange(&ioStopping,1);SetEvent(ioWake);writer.join();}CloseHandle(ioWake);ioWake=NULL;
 return failures?1:0;
}
