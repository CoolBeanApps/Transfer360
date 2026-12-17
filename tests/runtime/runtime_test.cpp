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
static void typeKey(char ch){
 if(ch==' '){buttons(XINPUT_GAMEPAD_Y);return;}
 const char* key=std::strchr(keyboardKeys(model),ch);
 if(!key&&model.keyLayout==Symbols){buttons(0,true);key=std::strchr(keyboardKeys(model),ch);}
 if(!key&&((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z'))){
  buttons(XINPUT_GAMEPAD_LEFT_THUMB);
  key=std::strchr(keyboardKeys(model),ch);
 }
 if(!key){buttons(0,true);key=std::strchr(keyboardKeys(model),ch);}
 if(!key)throw std::runtime_error("Missing keyboard character");
 model.keyIndex=(int)(key-keyboardKeys(model));
 buttons(XINPUT_GAMEPAD_A);
}
static void testSmb(const char* port){
 const std::string password="Fixture-Smb!42";
 const std::string original=std::string("localhost:")+port;
 SMB::Address address;
 require(SMB::parseAddress(" smb://NAS.Home/Downloads ",address)&&address.host=="nas.home"&&
         address.port==445&&address.share=="Downloads","SMB accepts a hostname and share URI on its default port");
 require(SMB::parseAddress("\\\\192.168.1.20\\Shared Files",address)&&address.host=="192.168.1.20"&&
         address.share=="Shared Files","SMB accepts a copied UNC share path with a space");
 require(SMB::parseAddress("nas.home/Share%20Name",address)&&address.share=="Share%20Name"&&
         !SMB::parseAddress("smb://nas.home/Share%2FChild",address),
         "only SMB URIs decode percent escapes and decoded slashes are rejected");
 require(!SMB::parseAddress("https://nas.home",address)&&!SMB::parseAddress("nas.home:1445",address)&&
         !SMB::parseAddress("999.1.2.3",address)&&!SMB::parseAddress("smb://user:password@nas.home",address),
         "SMB rejects web URLs, malformed IPs, newly entered custom ports and URL credentials");
 model=Model();
 model.destination="Hdd1:\\Direct";
 model.serverAddress=original;
 model.serverUser="transfer-test";
 model.sidebarFocus=true;
 buttons(XINPUT_GAMEPAD_X);
 require(model.panel==SmbHelp,"X opens SMB help from the Connection sidebar");
 buttons(XINPUT_GAMEPAD_B);buttons(XINPUT_GAMEPAD_A);
 buttons(XINPUT_GAMEPAD_A);
 require(model.keyboard==ServerAddress&&model.keyLayout==NumberPad,"the address editor starts on the number pad");
 buttons(XINPUT_GAMEPAD_BACK);
 require(model.keyLayout==Letters,"Back switches from the number pad to the full keyboard");
 buttons(XINPUT_GAMEPAD_B);
 draftPassword="incorrect";
 bool denied=false;
 try{connectSmb();}catch(const std::exception& e){denied=std::string(e.what()).find("rejected the SMB sign-in")!=std::string::npos;}
 require(denied&&!model.smbConnected,"SMB reports a rejected login separately from a network failure");
 SMB::clearPassword(draftPassword);
 model.connectionIndex=PasswordField;
 buttons(XINPUT_GAMEPAD_A);
 for(size_t i=0;i<password.size();++i)typeKey(password[i]);
 buttons(XINPUT_GAMEPAD_LEFT_SHOULDER);
 typeKey(' ');
 buttons(XINPUT_GAMEPAD_X);
 buttons(XINPUT_GAMEPAD_RIGHT_SHOULDER);
 require(editPassword==password&&model.cursor==password.size(),"bumpers move the insertion point and X deletes before it");
 buttons(XINPUT_GAMEPAD_RIGHT_THUMB);
 require(model.passwordVisible&&editPassword==password&&
         model.input==std::string(password.size(),'*')&&makeFrameModel(model).input==model.input,
         "password reveal is limited to the editor and the UI model stays masked");
 buttons(XINPUT_GAMEPAD_START);
 require(model.keyboard==NoKeyboard&&!model.passwordVisible&&editPassword.empty()&&model.input.empty()&&model.passwordSet,
         "Done closes the reveal and clears the edit buffer");

 model.connectionIndex=SaveServerButton;buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_A);
 require(model.servers.size()==1&&model.servers[0].address==original,"Save server stores one profile per address and username");
 model.connectionIndex=ConnectButton;buttons(XINPUT_GAMEPAD_A);
 std::thread worker([]{controlWorker(NULL);});
 try{
  if(!waitFor(serverIdle,5000)||!model.smbConnected)throw std::runtime_error(model.status);
  require(model.direct&&!model.paired&&model.tab==0&&model.remotePath.empty()&&model.remote.size()==1&&
          model.remote.front().name=="SHARED FILES",
          "a DNS hostname opens the visible SMB disk shares without a companion");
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
 require(SMB::parseAddress(original+"/Shared Files",named.address,true)&&
         SMB::list(named,named.address.share,checkSmb).size()==1,"an explicit share with a literal space opens directly");
 require(SMB::parseAddress("smb://"+original+"/Shared%20Files",named.address,true)&&
         named.address.share=="Shared Files"&&SMB::list(named,named.address.share,checkSmb).size()==1,
         "a percent-encoded SMB URL opens the same share");
 named.address.share="Missing share";
 bool missing=false;
 try{SMB::list(named,named.address.share,checkSmb);}catch(const std::exception& e){missing=std::string(e.what()).find("share not found")!=std::string::npos;}
 require(missing,"a missing share gets a distinct error");
 named.address.share="Private";
 bool shareDenied=false;
 try{SMB::list(named,named.address.share,checkSmb);}catch(const std::exception& e){shareDenied=std::string(e.what()).find("share access denied")!=std::string::npos;}
 require(shareDenied,"an SMB share permission error is distinct from a rejected sign-in");
 named.address.share="Shared Files";
 const char* closedPort=std::getenv("TRANSFER360_TEST_CLOSED_SMB_PORT");
 const char* httpsPort=std::getenv("TRANSFER360_TEST_HTTPS_PORT");
 if(!closedPort||!httpsPort)throw std::runtime_error("SMB diagnostic fixtures are missing");
 named.address.port=atoi(closedPort);
 bool unreachable=false;
 try{SMB::list(named,named.address.share,checkSmb);}catch(const std::exception& e){unreachable=std::string(e.what()).find("SMB TCP connection failed")!=std::string::npos;}
 require(unreachable,"a closed TCP port reports a network connection failure");
 named.address.port=atoi(httpsPort);
 bool handshakeFailed=false;
 try{SMB::list(named,named.address.share,checkSmb);}catch(const std::exception& e){handshakeFailed=std::string(e.what()).find("SMB2/3 handshake failed")!=std::string::npos;}
 require(handshakeFailed,"a reachable port that does not speak SMB reports a handshake failure");
 model.tab=2;model.connectionIndex=SaveServerButton;
 model.serverAddress="nas.home/Family";model.serverUser="guest-downloads";
 buttons(XINPUT_GAMEPAD_A);
 require(persistState(model),"SMB settings, multiple server profiles and the transfer queue save successfully");
 require(diskFile("D:\\transfer360.cfg").find(password)==std::string::npos&&
         diskFile("D:\\transfer360-queue.txt").find(password)==std::string::npos,
         "SMB password is absent from saved settings and queued jobs");
 SMB::clearPassword(draftPassword);
 model=Model();load();
 require(model.direct&&!model.smbConnected&&!model.passwordSet&&model.servers.size()==2&&
         model.jobs.size()==2&&model.jobs.front().smb,"restart restores both profiles and the SMB queue");
 model.connectionIndex=SavedServersButton;buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_A);
 require(model.serverUser=="transfer-test"&&model.serverAddress==original&&model.connectionIndex==PasswordField&&
         !model.passwordSet,"selecting a saved server restores its fields and focuses the password");
 model.connectionIndex=SavedServersButton;buttons(XINPUT_GAMEPAD_A);buttons(XINPUT_GAMEPAD_X);
 require(model.servers.size()==1&&model.serverAddress.empty(),"forgetting the selected profile clears its last-used fields");
 require(writeSmall("D:\\transfer360.cfg","\t8100\t\tHdd1%3A%5CTransfers\t0\t1\t1\t0.3.0-dev.1\t192.168.1.20\tmedia\t1\n"),
         "write a previous-version settings fixture");
 model=Model();load();
 require(model.servers.size()==1&&model.servers.front().address=="192.168.1.20"&&
         model.servers.front().user=="media"&&model.accent==Mint,"migration saves the previously entered server and keeps its accent");
 SMB::clearPassword(activeSmb.password);
}
int main(int argc,char**argv){
 if(argc<4){std::cerr<<"Usage: runtime_test WORKSPACE PORT TOKEN\n";return 2;}
 testRoot=argv[1];mkdir(testRoot.c_str(),0700);mkdir((testRoot+"/D").c_str(),0700);mkdir((testRoot+"/H").c_str(),0700);
 InitializeCriticalSection(&modelLock);InitializeCriticalSection(&logLock);
 model.host="127.0.0.1";model.port=atoi(argv[2]);model.key=argv[3];model.paired=true;model.direct=false;model.destination="Hdd1:\\Transfers";
 // Exercise the actual Settings controls across both columns and the accent dialog.
 model.tab=3;model.settingsIndex=Appearance;
 require(model.accent==Ocean,"Ocean is the default accent");
 buttons(XINPUT_GAMEPAD_A);require(model.panel==AccentPicker,"Accent color opens a separate picker");
 handleDirection(2);require(model.accent==Ocean&&model.colorFocus==Violet,"the picker highlights a color before applying it");
 buttons(XINPUT_GAMEPAD_A);require(model.accent==Violet&&model.panel==NoPanel,"A applies the selected color and closes the picker");
 buttons(XINPUT_GAMEPAD_B);require(model.sidebarFocus&&model.tab==3,"B returns from Settings to its sidebar item");buttons(XINPUT_GAMEPAD_A);
 handleDirection(4);require(model.settingsIndex==CompanionSettings,"Right moves to the matching Settings row");
 handleDirection(1);handleDirection(1);require(model.settingsIndex==AppUpdates,"Up moves within the second Settings column");
 buttons(XINPUT_GAMEPAD_A);require(model.xbbm.page==XBBM::Updates,"Settings opens the real XBBM update module");buttons(XINPUT_GAMEPAD_B);require(model.xbbm.page==XBBM::Closed&&model.settingsIndex==AppUpdates,"B closes XBBM to the same Settings row");
 try{
  handleDirection(2);buttons(XINPUT_GAMEPAD_A);std::string first=model.reportId;
  require(model.xbbm.page==XBBM::Report&&first.size()==32&&!model.reportQR.empty()&&model.reportUpload.empty(),"Report a bug creates a private QR locally before any upload");
  checkXbbmReport();require(model.reportPhoneSaved&&!model.reportTxtSaved,"phone-first submission is shown independently from Xbox diagnostics");
  sendXbbmReport();require(model.reportPhoneSaved&&model.reportTxtSaved&&model.reportState==4,"explicit Xbox submission joins the phone report");
  require(model.reportUpload.find(model.key)==std::string::npos&&model.reportUpload.find(model.host)==std::string::npos,"XBBM payload excludes server addresses and credentials");
  std::string frozen=model.reportUpload;Sleep(10);sendXbbmReport();require(model.reportUpload==frozen,"report retries keep the original frozen diagnostic payload");
  buttons(XINPUT_GAMEPAD_B);handleDirection(1);require(model.settingsIndex==AppUpdates,"closing a complete report restores working Settings navigation");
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
