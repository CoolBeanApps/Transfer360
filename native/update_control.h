#include "update_platform.h"
static volatile LONG launchInstaller=0;
static void downloadUpdate(){
 Model m;{Lock l(modelLock);m=model;model.pauseAll=true;model.xbbm.working=true;model.updateDialog=2;model.updateProgress="Downloading from GitHub...";saveLocked();}
 try{
  if(!m.paired||m.updateState!=3||m.updateVersion.empty())throw std::runtime_error("Check for an available update first");
  NativeUpdateFS fs;if(fs.has("update-stage/transaction.txt"))throw std::runtime_error("An interrupted update needs recovery. Restart Transfer360.");
  std::string request="{\"installed\":\"" TRANSFER360_VERSION "\",\"target\":\""+m.updateVersion+"\"}";
  if(m.xbbm.page==XBBM::Updates){request.erase(request.size()-1);request+=",\"channel\":\""+std::string(m.xbbm.channel?"developer":"official")+"\",\"previous\":"+(m.xbbm.previous?"true":"false")+"}";}
  Http prepare(NULL,true);prepare.timeoutMs=120000;prepare.open(m.host,m.port,"/api/update/prepare",m.key,0,"","POST",request);
  std::string manifest=prepare.body(8192),version;std::vector<UpdateFile>files=updateManifest(manifest,version);
  if(version!=m.updateVersion)throw std::runtime_error("The update version changed. Check again.");
  std::string helper=fs.read("updater.xex");if(helper.compare(0,4,"XEX2")!=0)throw std::runtime_error("The app's installer is missing or damaged. Reinstall this package.");
  U64 needed=(U64)helper.size()+4*1024*1024,maxFile=0;
  for(size_t i=0;i<files.size();++i){needed+=files[i].size;maxFile=std::max(maxFile,files[i].size);if(fs.has(files[i].path))needed+=fs.read(files[i].path).size();}
  ULARGE_INTEGER free,total,left;if(!GetDiskFreeSpaceEx("D:\\",&free,&total,&left)||free.QuadPart<needed+maxFile)throw std::runtime_error("Not enough free space beside the app for the update and backup");
  fs.remove("update-stage/manifest.txt");
  for(size_t i=0;i<files.size();++i){
   {Lock l(modelLock);model.updateProgress="Downloading file "+num((U64)i+1)+" of 6...";}
   if(cancelUpdate)throw UpdateCanceled();Http h(NULL,true);h.timeoutMs=60000;h.open(m.host,m.port,"/api/update/file?version="+enc(version)+"&path="+enc(files[i].path),m.key);
   std::string data=h.body(16*1024*1024);
   if((U64)data.size()!=files[i].size||sha256(data)!=files[i].digest)throw std::runtime_error("Update checksum mismatch. The current app was left unchanged.");
   if(files[i].path.find(".xex")!=std::string::npos&&data.compare(0,4,"XEX2")!=0)throw std::runtime_error("Invalid Xbox executable in update");
   fs.put("update-stage/"+files[i].path,data);
  }
  if(cancelUpdate)throw UpdateCanceled();fs.put("update-stage/manifest.txt",manifest);fs.put("install.xex",helper);if(cancelUpdate){fs.remove("update-stage/manifest.txt");throw UpdateCanceled();}
  {Lock l(modelLock);model.updateDialog=3;model.updateProgress="Update verified. Saving transfers and starting the installer...";saveLocked();}
  InterlockedExchange(&launchInstaller,1);
 }catch(const UpdateCanceled&){Lock l(modelLock);model.pauseAll=m.pauseAll;model.xbbm.working=false;model.updateDialog=0;model.updateProgress="";saveLocked();throw;}catch(...){Lock l(modelLock);model.pauseAll=m.pauseAll;model.xbbm.working=false;model.updateDialog=4;saveLocked();throw;}
}
