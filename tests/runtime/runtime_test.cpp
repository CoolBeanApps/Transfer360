#include "platform_shim.h"
#include "core.h"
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
static bool serverIdle(){Lock l(modelLock);return !model.busy;}
static void testSmb(const char* port){
 const std::string password="Fixture-Smb!42";
 model=Model();
 model.destination="Hdd1:\\Direct";
 model.serverAddress=std::string("127.0.0.1:")+port;
 model.serverUser="transfer-test";
 draftPassword="incorrect";
 bool denied=false;
 try{connectSmb();}catch(const std::exception&){denied=true;}
 require(denied&&!model.smbConnected,"SMB rejects a wrong password without pairing");
 SMB::clearPassword(draftPassword);
 model.connectionIndex=PasswordField;
 buttons(XINPUT_GAMEPAD_A);
 for(size_t i=0;i<password.size();++i){
  for(int page=0;page<3;++page){
   const char* key=std::strchr(keyboardPages[page],password[i]);
   if(!key)continue;
   while(model.keyPage!=page)buttons(XINPUT_GAMEPAD_Y);
   model.keyIndex=(int)(key-keyboardPages[page]);
   buttons(XINPUT_GAMEPAD_A);
   break;
  }
 }
 require(model.input==std::string(password.size(),'*')&&makeFrameModel(model).input==model.input,
         "the controller accepts mixed-case passwords and only renders a mask");
 buttons(XINPUT_GAMEPAD_START);
 handleDirection(2);
 buttons(XINPUT_GAMEPAD_A);
 std::thread worker([]{controlWorker(NULL);});
 try{
  if(!waitFor(serverIdle,5000)||!model.smbConnected)throw std::runtime_error(model.status);
  require(model.direct&&!model.paired&&model.tab==0&&model.remotePath.empty()&&model.remote.size()==1,
          "Connect opens the visible SMB disk shares without a companion");
  if(model.remote.empty())throw std::runtime_error("SMB fixture share missing");
  buttons(XINPUT_GAMEPAD_A);
  if(!waitFor(serverIdle,5000)||model.remote.size()!=1||model.remote.front().name!="Media")throw std::runtime_error(model.status);
  buttons(XINPUT_GAMEPAD_RIGHT_SHOULDER);
  if(!waitFor(serverIdle,5000)||model.jobs.size()!=2)throw std::runtime_error(model.status);
  require(model.jobs[0].smb&&model.jobs[1].smb,"queueing an SMB folder finds its files recursively");
 }catch(...){InterlockedExchange(&quitting,1);worker.join();InterlockedExchange(&quitting,0);throw;}
 InterlockedExchange(&quitting,1);worker.join();InterlockedExchange(&quitting,0);
 for(size_t i=0;i<model.jobs.size();++i){
  model.jobs[i].state=1;
  const Job job=model.jobs[i];
  if(!job.size){download(job);require(exists(job.dest)&&diskFile(job.dest).empty(),"SMB downloads an empty file");continue;}
  writeGate.arm();
  bool paused=false;
  std::string error;
  std::thread transfer([&]{try{download(job);}catch(const TransferCanceled&){paused=true;}catch(const std::exception& e){error=e.what();}});
  const bool writing=writeGate.await(3000);
  {Lock l(modelLock);model.jobs[i].state=2;}
  writeGate.release();
  transfer.join();
  if(!error.empty())throw std::runtime_error(error);
  require(writing&&paused&&!exists(job.dest),"pausing an SMB download keeps its partial file");
  model.jobs[i].state=1;
  download(job);
  require(payloadMatches(job.dest,1048576),"resuming SMB at a saved byte offset downloads the exact file");
 }
 SMB::Login named=activeSmb;
 named.address.share=model.remotePath;
 require(SMB::list(named,named.address.share,checkSmb).size()==1,"an explicit share opens without share enumeration");
 require(persistState(model),"SMB settings and transfer queue save successfully");
 require(diskFile("D:\\transfer360.cfg").find(password)==std::string::npos&&
         diskFile("D:\\transfer360-queue.txt").find(password)==std::string::npos,
         "SMB password is absent from saved settings and queued jobs");
 model=Model();load();
 require(model.direct&&!model.smbConnected&&!model.passwordSet&&model.serverUser=="transfer-test"&&
         model.jobs.size()==2&&model.jobs.front().smb,"restart restores SMB settings and jobs and asks for the password");
 SMB::clearPassword(draftPassword);
 SMB::clearPassword(activeSmb.password);
}
int main(int argc,char**argv){
 if(argc<4){std::cerr<<"Usage: runtime_test WORKSPACE PORT TOKEN\n";return 2;}
 testRoot=argv[1];mkdir(testRoot.c_str(),0700);mkdir((testRoot+"/D").c_str(),0700);mkdir((testRoot+"/H").c_str(),0700);
 InitializeCriticalSection(&modelLock);InitializeCriticalSection(&logLock);
 model.host="127.0.0.1";model.port=atoi(argv[2]);model.key=argv[3];model.paired=true;model.direct=false;model.destination="Hdd1:\\Transfers";
 // Exercise the actual A/B handler along the reported Settings route.
 model.tab=3;model.colorFocus=0;model.accent=0;model.settingsIndex=0;
 handleDirection(4);require(model.accent==0&&model.colorFocus==1,"Right selects a color without applying it");
 buttons(XINPUT_GAMEPAD_A);require(model.accent==1,"A applies the highlighted accent color");
 handleDirection(3);handleDirection(3);require(!model.sidebarFocus&&model.colorFocus==0,"Left stays within the color picker at its boundary");
 buttons(XINPUT_GAMEPAD_B);require(model.sidebarFocus&&model.tab==3,"B returns from Settings to its sidebar item");buttons(XINPUT_GAMEPAD_A);
 handleDirection(2);handleDirection(2);handleDirection(2);require(model.settingsIndex==3,"three Down presses reach Application updates in visual order");
 buttons(XINPUT_GAMEPAD_A);require(model.xbbm.page==XBBM::Updates,"Settings opens the real XBBM update module");buttons(XINPUT_GAMEPAD_B);require(model.xbbm.page==XBBM::Closed&&model.settingsIndex==3,"B closes XBBM to the same Settings row");
 try{
  handleDirection(2);buttons(XINPUT_GAMEPAD_A);std::string first=model.reportId;
  require(model.xbbm.page==XBBM::Report&&first.size()==32&&!model.reportQR.empty()&&model.reportUpload.empty(),"Report a bug creates a private QR locally before any upload");
  checkXbbmReport();require(model.reportPhoneSaved&&!model.reportTxtSaved,"phone-first submission is shown independently from Xbox diagnostics");
  sendXbbmReport();require(model.reportPhoneSaved&&model.reportTxtSaved&&model.reportState==4,"explicit Xbox submission joins the phone report");
  require(model.reportUpload.find(model.key)==std::string::npos&&model.reportUpload.find(model.host)==std::string::npos,"XBBM payload excludes server addresses and credentials");
  std::string frozen=model.reportUpload;Sleep(10);sendXbbmReport();require(model.reportUpload==frozen,"report retries keep the original frozen diagnostic payload");
  buttons(XINPUT_GAMEPAD_B);handleDirection(1);require(model.settingsIndex==3,"closing a complete report restores working Settings navigation");
  model.paired=false;
  model.host.clear();
  model.key.clear();
  model.busy=true;  // A companion request is already in progress.
  buttons(XINPUT_GAMEPAD_A);
  model.xbbm.focus=1;
  const std::string fixtureCA=std::getenv("TRANSFER360_TEST_CA");
  unsetenv("TRANSFER360_TEST_CA");
  buttons(XINPUT_GAMEPAD_A);
  require(runPendingUpdate()&&model.updateState==4,"direct update check rejects an untrusted TLS certificate");
  setenv("TRANSFER360_TEST_CA",fixtureCA.c_str(),1);
  buttons(XINPUT_GAMEPAD_A);
  require(runPendingUpdate()&&model.updateState==3&&model.updateVersion=="0.4.0-dev.1"&&model.xbbm.history.size()==1,
          "Check for updates reads GitHub over verified TLS while unpaired and the companion worker is busy");
  require(model.xbbm.notes.find("Test notes")!=std::string::npos,"release notes arrive directly in the GitHub catalog");
  model.xbbm.focus=0;
  buttons(XINPUT_GAMEPAD_A);
  require(runPendingUpdate()&&model.updateVersion=="0.2.5","switching channels checks the Official catalog directly");
  model.xbbm.focus=0;
  buttons(XINPUT_GAMEPAD_A);
  require(runPendingUpdate()&&model.updateVersion=="0.4.0-dev.1","returning to Developer offers its latest release");
  model.xbbm.focus=2;
  buttons(XINPUT_GAMEPAD_A);
  require(model.updateDialog==1&&pendingUpdate==NoUpdateTask,"install asks for confirmation before downloading");
  buttons(XINPUT_GAMEPAD_B);
  require(model.updateDialog==0&&pendingUpdate==NoUpdateTask,"canceling confirmation queues no install");
  NativeUpdateFS fs;
  for(int i=0;i<6;++i)fs.put(updateFiles[i],i>=4?"XEX2old":"old");
  model.xbbm.focus=2;
  buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_A);
  std::thread stalledUpdate([]{runPendingUpdate();});
  DWORD updateStart=GetTickCount();
  while(!exists(testRoot+"/update-stalled")&&GetTickCount()-updateStart<5000)Sleep(5);
  require(exists(testRoot+"/update-stalled"),"direct GitHub download reached the deliberately stalled response");
  updateStart=GetTickCount();
  buttons(XINPUT_GAMEPAD_B);
  stalledUpdate.join();
  require(GetTickCount()-updateStart<1000&&model.updateDialog==0&&!launchInstaller&&!model.pauseAll,
          "B cancels a stalled HTTPS download promptly and restores the queue pause state");
  require(fs.read("default.xex")=="XEX2old"&&!fs.has("update-stage/manifest.txt"),"canceling leaves the app intact without an install marker");
  for(int attempt=0;attempt<2;++attempt){
   model.xbbm.focus=2;
   buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_A);
   runPendingUpdate();
   require(model.updateDialog==4&&!launchInstaller&&!model.pauseAll&&fs.read("default.xex")=="XEX2old",
           attempt==0?"a changed GitHub ZIP fails SHA-256 before staging":"a short GitHub response never starts the installer");
   buttons(XINPUT_GAMEPAD_B);
  }
  model.xbbm.focus=2;
  buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_A);
  require(runPendingUpdate()&&launchInstaller&&model.updateDialog==3&&!model.paired&&fs.read("default.xex")=="XEX2old",
          "verified GitHub ZIP stages all six files and starts installation without a companion");
  require(fs.read("install.xex")=="XEX2old","the current installer is copied to its separate launch file");
  installUpdate(fs);
  require(fs.read("default.xex")=="XEX2fixture"&&fs.read("updater.xex")=="XEX2fixture",
          "the same Xbox installer consumes the files extracted from the verified GitHub ZIP");
  launchInstaller=0;
  model.pauseAll=false;
  model.updateDialog=0;
  model.xbbm.page=XBBM::Closed;
  model.xbbm.working=false;
  model.reportState=0;
  model.host="127.0.0.1";model.key=argv[3];model.paired=true;model.busy=false;
 }catch(const std::exception&e){std::cerr<<"XBBM integration exception: "<<e.what()<<"\n";++failures;}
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
  if(const char* port=std::getenv("TRANSFER360_TEST_SMB_PORT"))testSmb(port);
 }catch(const std::exception&e){std::cerr<<"Runtime integration exception: "<<e.what()<<"\n";++failures;}
 if(writer.joinable()){InterlockedExchange(&ioStopping,1);SetEvent(ioWake);writer.join();}CloseHandle(ioWake);ioWake=NULL;
 return failures?1:0;
}
