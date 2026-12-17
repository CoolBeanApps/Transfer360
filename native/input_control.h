// Controller actions shared by the console and runtime integration checks.
static void handleDirection(int d){Lock l(modelLock);if(navigate(model,d))saveLocked();}
static void closeXbbm(){Lock l(modelLock);if(model.xbbm.page==XBBM::History){model.xbbm.page=XBBM::Updates;model.xbbm.focus=4;return;}model.settingsIndex=model.xbbm.page==XBBM::Report?BugReport:AppUpdates;model.xbbm.page=XBBM::Closed;model.tab=3;model.sidebarFocus=false;}
static void beginKeyboard(int kind,const std::string& value=""){
 Lock l(modelLock);
 model.keyboard=kind;
 model.keyboardError.clear();
 model.keyLayout=kind==ServerAddress||kind==CompanionAddress?NumberPad:Letters;
 model.keyCaps=false;
 model.keyIndex=0;
 model.passwordVisible=false;
 SMB::clearPassword(editPassword);
 if(kind==ServerPassword){
  editPassword=draftPassword;
  model.input=std::string(editPassword.size(),'*');
 }else model.input=value;
 model.cursor=model.input.size();
}
static void closeKeyboardLocked(){
 model.keyboard=NoKeyboard;
 model.input.clear();
 model.passwordVisible=false;
 SMB::clearPassword(editPassword);
}
static void keyboardButtons(WORD pressed,bool symbolsPressed){
 Lock l(modelLock);
 const int kind=model.keyboard;
 if(pressed&XINPUT_GAMEPAD_B){closeKeyboardLocked();return;}
 std::string& value=kind==ServerPassword?editPassword:model.input;
 const bool code=kind==PairingCode;
 if((pressed&XINPUT_GAMEPAD_LEFT_SHOULDER)&&model.cursor>0)--model.cursor;
 if((pressed&XINPUT_GAMEPAD_RIGHT_SHOULDER)&&model.cursor<value.size())++model.cursor;
 if(pressed&XINPUT_GAMEPAD_X){
  if(model.cursor>0){
   --model.cursor;
   value[model.cursor]=0;
   value.erase(model.cursor,1);
  }
  model.keyboardError.clear();
 }
 if(!code){
  if(pressed&XINPUT_GAMEPAD_BACK){
   model.keyLayout=model.keyLayout==NumberPad?Letters:NumberPad;
   model.keyIndex=0;
  }
  if(symbolsPressed){
   model.keyLayout=model.keyLayout==Symbols?Letters:Symbols;
   model.keyIndex=0;
  }
  if(pressed&XINPUT_GAMEPAD_LEFT_THUMB){
   if(model.keyLayout!=Letters){model.keyLayout=Letters;model.keyIndex=0;}
   model.keyCaps=!model.keyCaps;
  }
 }
 if(kind==ServerPassword&&(pressed&XINPUT_GAMEPAD_RIGHT_THUMB))model.passwordVisible=!model.passwordVisible;
 char ch=0;
 if(pressed&XINPUT_GAMEPAD_A){
  ch=keyboardKeys(model)[model.keyIndex];
  if(code&&ch==' ')ch=0;
 }
 if((pressed&XINPUT_GAMEPAD_Y)&&!code)ch=' ';
 const size_t limit=code?6u:kind==ServerAddress?256u:128u;
 if(ch&&value.size()<limit){
  value.insert(model.cursor,1,ch);
  ++model.cursor;
  model.keyboardError.clear();
 }
 if(kind==ServerPassword)model.input=std::string(editPassword.size(),'*');
 if(!(pressed&XINPUT_GAMEPAD_START))return;
 if(kind==ServerAddress){
  SMB::Address address;
  if(!value.empty()&&!SMB::parseAddress(value,address,value==model.serverAddress)){
   model.keyboardError=SMB::addressError(value);
   return;
  }
  const std::string canonical=value.empty()?"":SMB::formatAddress(address);
  if(model.serverAddress!=canonical){SMB::clearPassword(draftPassword);model.passwordSet=false;}
  model.serverAddress=canonical;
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
   model.keyboardError="Enter your companion's IPv4 address.";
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
 closeKeyboardLocked();
 if(kind!=ServerPassword&&!code)saveLocked();
}
static void saveCurrentServer(){
 Lock l(modelLock);
 SMB::Address address;
 if(!SMB::parseAddress(model.serverAddress,address,true)||!SMB::validUser(model.serverUser)){
  model.status="Enter a server address and SMB username to save this connection.";
  return;
 }
 if(!rememberServer(model.servers,SMB::formatAddress(address),model.serverUser)){
  model.status="Remove a saved server to make room.";
  return;
 }
 saveLocked();
 model.status="Server saved.";
}
static void panelButtons(WORD pressed){
 Lock l(modelLock);
 if(pressed&XINPUT_GAMEPAD_B){model.panel=NoPanel;return;}
 if(model.panel==SmbHelp){
  if(pressed&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_X))model.panel=NoPanel;
  return;
 }
 if(model.panel==AccentPicker){
  if((pressed&XINPUT_GAMEPAD_A)&&applyAccent(model))saveLocked();
  return;
 }
 if(model.servers.empty()||model.busy)return;
 const ServerProfile profile=model.servers[model.serverIndex];
 if(pressed&XINPUT_GAMEPAD_A){
  if(model.serverAddress!=profile.address||model.serverUser!=profile.user){
   SMB::clearPassword(draftPassword);
   if(model.smbConnected&&model.signedInAddress==profile.address&&model.signedInUser==profile.user)
    draftPassword=activeSmb.password;
  }
  model.serverAddress=profile.address;
  model.serverUser=profile.user;
  model.passwordSet=!draftPassword.empty();
  model.connectionIndex=model.passwordSet?ConnectButton:PasswordField;
  model.panel=NoPanel;
  model.status.clear();
  saveLocked();
 }else if(pressed&XINPUT_GAMEPAD_X){
  model.servers.erase(model.servers.begin()+model.serverIndex);
  model.serverIndex=std::max(0,std::min(model.serverIndex,(int)model.servers.size()-1));
  if(model.serverAddress==profile.address&&model.serverUser==profile.user){
   model.serverAddress.clear();
   model.serverUser.clear();
   model.passwordSet=false;
   SMB::clearPassword(draftPassword);
  }
  saveLocked();
 }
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
static void buttons(WORD pressed,bool symbolsPressed=false){Model m;{Lock l(modelLock);m=model;}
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
 if(m.keyboard){keyboardButtons(pressed,symbolsPressed);return;}
 if(m.panel!=NoPanel){panelButtons(pressed);return;}
 if(m.companionOpen){companionButtons(m,pressed);return;}
 if(m.tab==2&&(pressed&XINPUT_GAMEPAD_X)){Lock l(modelLock);model.panel=SmbHelp;return;}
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
  case SaveServerButton:saveCurrentServer();break;
  case SavedServersButton:{
   Lock l(modelLock);
   model.panel=SavedServers;
   model.serverIndex=0;
   break;
  }
  }
  return;
 }
 switch(m.settingsIndex){
 case Appearance:{Lock l(modelLock);model.panel=AccentPicker;model.colorFocus=model.accent;break;}
 case Refresh:if(!m.busy)enqueueCommand(7);break;
 case ConnectionSettings:{Lock l(modelLock);model.tab=2;model.connectionIndex=AddressField;model.status.clear();break;}
 case AppUpdates:{Lock l(modelLock);model.xbbm.page=XBBM::Updates;model.xbbm.focus=0;model.xbbm.working=false;break;}
 case BugReport:try{openXbbmReport();}catch(const std::exception&e){status(e.what());}break;
 case CompanionSettings:{Lock l(modelLock);model.companionOpen=true;model.companionIndex=BridgeAddressField;model.status.clear();break;}
 }
}
