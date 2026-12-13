// Controller actions shared by the console and runtime integration checks.
static void handleDirection(int d){Lock l(modelLock);if(navigate(model,d))saveLocked();}
static void closeXbbm(){Lock l(modelLock);if(model.xbbm.page==XBBM::History){model.xbbm.page=XBBM::Updates;model.xbbm.focus=4;return;}model.settingsIndex=model.xbbm.page==XBBM::Report?4:3;model.xbbm.page=XBBM::Closed;model.tab=3;model.sidebarFocus=false;}
static void buttons(WORD pressed){Model m;{Lock l(modelLock);m=model;}
 if(m.updateDialog==1||m.updateDialog==4){
  if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.updateDialog=0;model.updateProgress="";}
  else if((pressed&XINPUT_GAMEPAD_A)&&m.updateDialog==1&&!m.busy){InterlockedExchange(&cancelUpdate,0);{Lock l(modelLock);model.updateDialog=2;model.xbbm.working=true;model.xbbm.focus=5;}enqueueCommand(13);}
  return;
 }
 if(m.xbbm.page){
  if(pressed&XINPUT_GAMEPAD_B){if(m.xbbm.page==XBBM::Updates&&m.xbbm.working){InterlockedExchange(&cancelUpdate,1);status("Canceling update download...");}else closeXbbm();return;}
  if((pressed&XINPUT_GAMEPAD_X)&&m.xbbm.page==XBBM::Report&&m.paired&&!m.busy)enqueueCommand(16);
  if(pressed&XINPUT_GAMEPAD_A){
   XBBM::Action action;{Lock l(modelLock);action=XBBM::activate(model.xbbm);}
   if(action==XBBM::CloseModule)closeXbbm();
   else if(action==XBBM::CancelDownload){InterlockedExchange(&cancelUpdate,1);status("Canceling update download...");}
   else if(action==XBBM::ChannelChanged){
    {Lock l(modelLock);model.updateState=0;model.updateVersion="";model.updateProgress="";model.xbbm.notes="";model.xbbm.history.clear();saveLocked();}
    if(m.paired&&!m.busy)enqueueCommand(14);else status(m.paired?"Channel changed. Check again when the current request finishes.":"Pair the companion to check this GitHub channel.");
   }else if(action==XBBM::AutomaticChanged){Lock l(modelLock);saveLocked();}
   else if(action==XBBM::CheckUpdates){if(!m.busy&&m.paired)enqueueCommand(14);else if(!m.paired)status("Pair the companion to check GitHub updates.");}
   else if(action==XBBM::InstallUpdate){if(!m.busy&&m.updateState==3&&!m.updateVersion.empty()){Lock l(modelLock);model.updateDialog=1;}}
   else if(action==XBBM::OpenHistory){Lock l(modelLock);model.xbbm.page=XBBM::History;model.xbbm.focus=0;}
   else if(action==XBBM::PreviousSelected&&!m.busy){Lock l(modelLock);const XBBM::Release&release=model.xbbm.history[model.xbbm.focus];model.updateVersion=release.version;model.xbbm.notes=release.notes;model.updateState=3;model.xbbm.previous=true;model.xbbm.page=XBBM::Updates;model.xbbm.focus=2;model.updateDialog=1;}
   else if(action==XBBM::SendDiagnostics&&!m.busy&&m.paired&&!m.reportTxtSaved&&m.reportState!=6){{Lock l(modelLock);model.xbbm.working=true;model.xbbm.frozen=true;model.reportState=2;}enqueueCommand(15);}
   else if(action==XBBM::SendDiagnostics&&!m.paired)status("Scan the QR now. Pair the companion to send Xbox diagnostics.");
  }
  return;
 }
 if(m.updateDialog)return;
if(m.googleOverlay){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.googleOverlay=false;}else if((pressed&XINPUT_GAMEPAD_X)&&!m.busy)enqueueCommand(9);return;}if(m.quitConfirm){if(pressed&XINPUT_GAMEPAD_A)exitNow=true;if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.quitConfirm=false;}return;}
 if(m.keyboard){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.keyboard=0;return;}if(pressed&XINPUT_GAMEPAD_X){Lock l(modelLock);if(!model.input.empty())model.input.erase(model.input.size()-1);}if(pressed&XINPUT_GAMEPAD_Y&&m.keyboard==1){Lock l(modelLock);if(model.input.size()<30)model.input+='.';}if(pressed&XINPUT_GAMEPAD_A){const char*keys="123456789.0:";char ch=keys[m.keyIndex];Lock l(modelLock);if((model.keyboard==1||isdigit(ch))&&model.input.size()<(size_t)(model.keyboard==1?30:6))model.input+=ch;}if(pressed&XINPUT_GAMEPAD_START){if(m.keyboard==1){std::string host;int port;if(!validAddress(m.input,host,port)){status("Error: Enter an IPv4 address, for example 192.168.1.20:8100");return;}Lock l(modelLock);if(model.host!=host||model.port!=port){model.key="";model.paired=false;}model.host=host;model.port=port;model.keyboard=0;saveLocked();}else{if(m.input.size()!=6){status("Error: Pairing codes have six digits.");return;}{Lock l(modelLock);model.keyboard=0;}enqueueCommand(3,m.input);}}return;}
 if(pressed&XINPUT_GAMEPAD_BACK){Lock l(modelLock);model.quitConfirm=true;return;}if(pressed&XINPUT_GAMEPAD_LEFT_SHOULDER){Lock l(modelLock);model.sidebarFocus=!model.sidebarFocus;return;}
 if(m.sidebarFocus){if(pressed&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)){Lock l(modelLock);enterPage(model);}return;}
 if(m.tab==0){if(pressed&XINPUT_GAMEPAD_B){std::string path=m.pane?parent(m.localPath,'\\'):parent(m.remotePath);if(m.pane)enqueueCommand(6,path);else if(m.paired)enqueueCommand(2,path);}if(pressed&XINPUT_GAMEPAD_A){const std::vector<Entry>&v=m.pane?m.local:m.remote;int index=m.pane?m.localIndex:m.remoteIndex;if(index>=0&&index<(int)v.size()&&v[index].dir)enqueueCommand(m.pane?6:2,v[index].path);}if(pressed&XINPUT_GAMEPAD_X&&!m.busy)enqueueCommand(7);if(pressed&XINPUT_GAMEPAD_RIGHT_SHOULDER&&m.paired&&m.pane==0&&m.remoteIndex>=0&&m.remoteIndex<(int)m.remote.size()){const Entry&e=m.remote[m.remoteIndex];enqueueCommand(e.dir?5:4,e.path,e.name);}if(pressed&XINPUT_GAMEPAD_Y){if(m.localPath.empty()){status("Choose a storage drive in the right pane first.");return;}std::string dest=m.localPath;{Lock l(modelLock);model.destination=dest;saveLocked();}enqueueCommand(6,m.localPath);status("Download destination saved: "+dest);}}
 else if(m.tab==1){if((pressed&XINPUT_GAMEPAD_START)||(pressed&XINPUT_GAMEPAD_A&&m.queueIndex<0)){Lock l(modelLock);model.pauseAll=!model.pauseAll;saveLocked();}else if(pressed&XINPUT_GAMEPAD_A&&m.queueIndex>=0&&m.queueIndex<(int)m.jobs.size()){Lock l(modelLock);Job&j=model.jobs[m.queueIndex];if(j.state==0||j.state==1)j.state=2;else if(j.state==2||j.state==4){j.state=0;j.error="";}saveLocked();}if(pressed&XINPUT_GAMEPAD_X&&m.queueIndex>=0&&m.queueIndex<(int)m.jobs.size()){Lock l(modelLock);if(model.jobs[m.queueIndex].state!=3)model.jobs[m.queueIndex].state=5;saveLocked();}if(pressed&XINPUT_GAMEPAD_Y){Lock l(modelLock);for(int i=(int)model.jobs.size()-1;i>=0;--i)if(model.jobs[i].state==3||model.jobs[i].state==5)model.jobs.erase(model.jobs.begin()+i);model.queueIndex=std::min(model.queueIndex,(int)model.jobs.size()-1);saveLocked();}}
 else if(m.tab==2){if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.sidebarFocus=true;}if(pressed&XINPUT_GAMEPAD_A){if(m.connectionIndex==0&&!m.busy)enqueueCommand(1);else if(m.connectionIndex==1){Lock l(modelLock);model.keyboard=1;model.input=model.host.empty()?"":model.host+":"+num((U64)model.port);model.keyIndex=0;}else if(m.connectionIndex==2){if(m.host.empty()){status("Select your ZimaOS server first.");return;}Lock l(modelLock);model.keyboard=2;model.input="";model.keyIndex=0;}else if(m.connectionIndex==3&&!m.busy)enqueueCommand(8);}}
 else{
  if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.sidebarFocus=true;}
  if(pressed&XINPUT_GAMEPAD_A){
   if(m.settingsIndex==0){Lock l(modelLock);applyAccent(model);saveLocked();}
   else if(m.settingsIndex==1&&!m.busy)enqueueCommand(7);
   else if(m.settingsIndex==2){Lock l(modelLock);model.tab=2;model.connectionIndex=0;}
   else if(m.settingsIndex==3){Lock l(modelLock);model.xbbm.page=XBBM::Updates;model.xbbm.focus=0;model.xbbm.working=false;}
   else if(m.settingsIndex==4){try{openXbbmReport();}catch(const std::exception&e){status(e.what());}}
  }
 }
}
