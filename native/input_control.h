// Controller actions shared by the console and runtime integration checks.
static void handleDirection(int d){Lock l(modelLock);if(navigate(model,d))saveLocked();}
static void closeXbbm(){Lock l(modelLock);if(model.xbbm.page==XBBM::History){model.xbbm.page=XBBM::Updates;model.xbbm.focus=4;return;}model.settingsIndex=model.xbbm.page==XBBM::Report?4:3;model.xbbm.page=XBBM::Closed;model.tab=3;model.sidebarFocus=false;}
static void beginKeyboard(int kind,const std::string& value=""){
 Lock l(modelLock);
 model.keyboard=kind;
 model.keyboardError.clear();
 model.keyPage=0;
 model.keyIndex=0;
 SMB::clearPassword(editPassword);
 if(kind==ServerPassword){
  editPassword=draftPassword;
  model.input=std::string(editPassword.size(),'*');
 }else model.input=value;
}
static void keyboardButtons(WORD pressed){
 Lock l(modelLock);
 const int kind=model.keyboard;
 if(pressed&XINPUT_GAMEPAD_B){
  model.keyboard=NoKeyboard;
  model.input.clear();
  SMB::clearPassword(editPassword);
  return;
 }
 std::string& value=kind==ServerPassword?editPassword:model.input;
 if(pressed&XINPUT_GAMEPAD_X){
  if(!value.empty()){value[value.size()-1]=0;value.erase(value.size()-1);}
  model.keyboardError.clear();
 }
 const bool code=kind==PairingCode;
 if((pressed&XINPUT_GAMEPAD_Y)&&!code)model.keyPage=(model.keyPage+1)%3;
 const char* numeric="123456789 0 ";
 char ch=0;
 if(pressed&XINPUT_GAMEPAD_A)ch=code?numeric[model.keyIndex]:keyboardPages[model.keyPage][model.keyIndex];
 if((pressed&XINPUT_GAMEPAD_RIGHT_SHOULDER)&&!code)ch=' ';
 if(ch&&value.size()<(code?6u:128u)&&(!code||ch!=' ')){
  value+=ch;
  model.keyboardError.clear();
 }
 if(kind==ServerPassword)model.input=std::string(editPassword.size(),'*');
 if(!(pressed&XINPUT_GAMEPAD_START))return;
 if(kind==ServerAddress){
  SMB::Address address;
  if(!value.empty()&&!SMB::parseAddress(value,address)){
   model.keyboardError="Enter an IPv4 address, such as 192.168.1.20";
   return;
  }
  if(model.serverAddress!=value){SMB::clearPassword(draftPassword);model.passwordSet=false;}
  model.serverAddress=value;
 }else if(kind==ServerUser){
  if(model.serverUser!=value){SMB::clearPassword(draftPassword);model.passwordSet=false;}
  model.serverUser=value;
 }else if(kind==ServerPassword){
  SMB::clearPassword(draftPassword);
  draftPassword.swap(editPassword);
  model.passwordSet=!draftPassword.empty();
 }else if(kind==CompanionAddress){
  std::string host;int port;
  if(!validAddress(value,host,port)){
   model.keyboardError="Enter an IPv4 address, such as 192.168.1.20:8100";
   return;
  }
  if(model.host!=host||model.port!=port){
   model.key.clear();
   model.paired=false;
   if(!model.direct){
    model.remote.clear();
    model.remotePath.clear();
    model.remoteIndex=0;
   }
  }
  model.host=host;
  model.port=port;
 }else if(code){
  if(value.size()!=6){model.keyboardError="Enter the six digits from the companion dashboard";return;}
  enqueueCommand(3,value);
 }
 model.status.clear();
 model.keyboard=NoKeyboard;
 model.input.clear();
 if(kind!=ServerPassword&&!code)saveLocked();
}
static void companionButtons(const Model& m,WORD pressed){
 if(pressed&XINPUT_GAMEPAD_B){
  Lock l(modelLock);model.companionOpen=false;model.status.clear();return;
 }
 if(!(pressed&XINPUT_GAMEPAD_A)||m.busy)return;
 switch(m.companionIndex){
 case BridgeAddressField:beginKeyboard(CompanionAddress,m.host.empty()?"":m.host+":"+num(m.port));break;
 case PairButton:
  if(m.host.empty())status("Enter the companion IP address first.");
  else beginKeyboard(PairingCode);
  break;
 case BridgeBrowseButton:enqueueCommand(OpenCompanion);break;
 case GoogleButton:enqueueCommand(8);break;
 }
}
static void browseButtons(const Model& m,WORD pressed){
 if(m.busy)return;
 if(pressed&XINPUT_GAMEPAD_B){
  if(m.pane)enqueueCommand(6,parent(m.localPath,'\\'));
  else if(!m.remotePath.empty()&&m.serverReady())enqueueCommand(2,parent(m.remotePath));
  else{Lock l(modelLock);model.sidebarFocus=true;}
  return;
 }
 if(pressed&XINPUT_GAMEPAD_X){enqueueCommand(7);return;}
 if((pressed&XINPUT_GAMEPAD_Y)&&m.pane){
  if(m.localPath.empty()){status("Open an Xbox drive first.");return;}
  {Lock l(modelLock);model.destination=m.localPath;saveLocked();}
  enqueueCommand(6,m.localPath);
  status("Download folder saved.");
  return;
 }
 const std::vector<Entry>& entries=m.pane?m.local:m.remote;
 const int index=m.pane?m.localIndex:m.remoteIndex;
 if(index<0||index>=(int)entries.size())return;
 const Entry& entry=entries[index];
 if((pressed&XINPUT_GAMEPAD_A)&&entry.dir)enqueueCommand(m.pane?6:2,entry.path);
 else if((pressed&XINPUT_GAMEPAD_RIGHT_SHOULDER)&&!m.pane&&m.serverReady())enqueueCommand(entry.dir?5:4,entry.path,entry.name);
}
static void transferButtons(const Model& m,WORD pressed){
 Lock l(modelLock);
 if(pressed&XINPUT_GAMEPAD_B){model.sidebarFocus=true;return;}
 if((pressed&XINPUT_GAMEPAD_START)||((pressed&XINPUT_GAMEPAD_A)&&m.queueIndex<0)){
  model.pauseAll=!model.pauseAll;saveLocked();return;
 }
 if(pressed&XINPUT_GAMEPAD_Y){
  for(int i=(int)model.jobs.size()-1;i>=0;--i)
   if(model.jobs[i].state==3||model.jobs[i].state==5)model.jobs.erase(model.jobs.begin()+i);
  model.queueIndex=std::min(model.queueIndex,(int)model.jobs.size()-1);
  saveLocked();
  return;
 }
 if(m.queueIndex<0||m.queueIndex>=(int)model.jobs.size())return;
 Job& job=model.jobs[m.queueIndex];
 if(pressed&XINPUT_GAMEPAD_A){
  if(job.state==0||job.state==1)job.state=2;
  else if(job.state==2||job.state==4){
   if(job.smb&&!hasSmbLogin(job)){model.status="Sign in to this SMB server to resume.";return;}
   job.state=0;
   job.error.clear();
   model.status.clear();
  }
  saveLocked();
 }else if((pressed&XINPUT_GAMEPAD_X)&&job.state!=3){job.state=5;saveLocked();}
}
static void buttons(WORD pressed){Model m;{Lock l(modelLock);m=model;}
 if(m.updateDialog==1||m.updateDialog==4){
  if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.updateDialog=0;model.updateProgress="";}
  else if((pressed&XINPUT_GAMEPAD_A)&&m.updateDialog==1)queueGitHubInstall();
  return;
 }
 if(m.xbbm.page){
  if(pressed&XINPUT_GAMEPAD_B){if(m.xbbm.page==XBBM::Updates&&m.xbbm.working){cancelGitHubDownload();}else closeXbbm();return;}
  if((pressed&XINPUT_GAMEPAD_X)&&m.xbbm.page==XBBM::Report&&m.paired&&!m.busy)enqueueCommand(16);
  if(pressed&XINPUT_GAMEPAD_A){
   if(m.xbbm.page==XBBM::Updates&&m.updateState==1&&(m.xbbm.focus<=2||m.xbbm.focus==4))return;
   XBBM::Action action;{Lock l(modelLock);action=XBBM::activate(model.xbbm);}
   if(action==XBBM::CloseModule)closeXbbm();
   else if(action==XBBM::CancelDownload){cancelGitHubDownload();}
   else if(action==XBBM::ChannelChanged){
    {Lock l(modelLock);saveLocked();}
    queueGitHubCheck();
   }else if(action==XBBM::AutomaticChanged){Lock l(modelLock);saveLocked();}
   else if(action==XBBM::CheckUpdates)queueGitHubCheck();
   else if(action==XBBM::InstallUpdate){if(m.updateState==3&&!m.updateVersion.empty()){Lock l(modelLock);model.updateDialog=1;}}
   else if(action==XBBM::OpenHistory){Lock l(modelLock);model.xbbm.page=XBBM::History;model.xbbm.focus=0;}
   else if(action==XBBM::PreviousSelected){Lock l(modelLock);const XBBM::Release&release=model.xbbm.history[model.xbbm.focus];model.updateVersion=release.version;model.xbbm.notes=release.notes;model.updateState=3;model.xbbm.page=XBBM::Updates;model.xbbm.focus=2;model.updateDialog=1;}
   else if(action==XBBM::SendDiagnostics&&!m.busy&&m.paired&&!m.reportTxtSaved&&m.reportState!=6){{Lock l(modelLock);model.xbbm.working=true;model.xbbm.frozen=true;model.reportState=2;}enqueueCommand(15);}
   else if(action==XBBM::SendDiagnostics&&!m.paired)status("Scan the QR now. Pair the companion to send Xbox diagnostics.");
  }
  return;
 }
 if(m.updateDialog)return;
 if(m.googleOverlay){
  if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.googleOverlay=false;}
  else if((pressed&XINPUT_GAMEPAD_X)&&!m.busy)enqueueCommand(9);
  return;
 }
 if(m.quitConfirm){
  if(pressed&XINPUT_GAMEPAD_A)exitNow=true;
  if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.quitConfirm=false;}
  return;
 }
 if(m.keyboard){keyboardButtons(pressed);return;}
 if(m.companionOpen){companionButtons(m,pressed);return;}
 if(pressed&XINPUT_GAMEPAD_BACK){Lock l(modelLock);model.quitConfirm=true;return;}
 if(pressed&XINPUT_GAMEPAD_LEFT_SHOULDER){Lock l(modelLock);model.sidebarFocus=!model.sidebarFocus;return;}
 if(m.sidebarFocus){
  if(pressed&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)){Lock l(modelLock);enterPage(model);}
  return;
 }
 if(m.tab==0){browseButtons(m,pressed);return;}
 if(m.tab==1){transferButtons(m,pressed);return;}
 if(pressed&XINPUT_GAMEPAD_B){Lock l(modelLock);model.sidebarFocus=true;return;}
 if(!(pressed&XINPUT_GAMEPAD_A))return;
 if(m.tab==2){
  if(m.busy)return;
  switch(m.connectionIndex){
  case AddressField:beginKeyboard(ServerAddress,m.serverAddress);break;
  case UserField:beginKeyboard(ServerUser,m.serverUser);break;
  case PasswordField:beginKeyboard(ServerPassword);break;
  case ConnectButton:
   {Lock l(modelLock);model.status="Connecting over SMB...";}
   enqueueCommand(ConnectSMB);
   break;
  }
  return;
 }
 switch(m.settingsIndex){
 case Appearance:{Lock l(modelLock);if(applyAccent(model))saveLocked();break;}
 case Refresh:if(!m.busy)enqueueCommand(7);break;
 case ConnectionSettings:{Lock l(modelLock);model.tab=2;model.connectionIndex=AddressField;model.status.clear();break;}
 case AppUpdates:{Lock l(modelLock);model.xbbm.page=XBBM::Updates;model.xbbm.focus=0;model.xbbm.working=false;break;}
 case BugReport:try{openXbbmReport();}catch(const std::exception&e){status(e.what());}break;
 case CompanionSettings:{Lock l(modelLock);model.companionOpen=true;model.companionIndex=BridgeAddressField;model.status.clear();break;}
 }
}
