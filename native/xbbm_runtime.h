// Transfer360 adapter. XBBM's layout/state/QR code is independent of this transport.
static const XBBM::Config xbbmConfig("Transfer360",TRANSFER360_VERSION,"CoolBeanApps/Transfer360","https://coolbeanapps.lol");
static bool bbmVersion(const std::string&s){return !s.empty()&&s.size()<=64&&s.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.-")==std::string::npos;}
static void openXbbmReport(){
 Model before;{Lock l(modelLock);before=model;}
 if(!before.reportId.empty()&&before.reportState!=4&&before.reportState!=6){Lock l(modelLock);model.xbbm.page=XBBM::Report;model.xbbm.focus=3;model.reportState=3;return;}
 BYTE random[16];if(XNetRandom(random,16)!=0)throw std::runtime_error("Could not create a private report ID. Try again.");
 const char*hex="0123456789abcdef";std::string id;for(int i=0;i<16;++i){id+=hex[random[i]>>4];id+=hex[random[i]&15];}
 SYSTEMTIME utc;GetSystemTime(&utc);char date[16];sprintf(date,"%04u-%02u-%02u",utc.wYear,utc.wMonth,utc.wDay);
 std::string link=XBBM::phoneUrl(xbbmConfig,id,date);std::vector<std::string>qr=XBBM::qr(link);if(qr.empty())throw std::runtime_error("Could not build the private report QR");
 Lock l(modelLock);model.reportId=id;model.reportNonce=id;model.reportDate=date;model.reportLink=link;model.reportQR=qr;model.reportUpload="";
 model.reportPhoneSaved=false;model.reportTxtSaved=false;model.reportState=3;model.xbbm.page=XBBM::Report;model.xbbm.focus=3;model.xbbm.frozen=false;model.xbbm.working=false;
 model.status=model.paired?"Scan the QR. Send the phone and Xbox parts in either order.":"Phone form ready. Pair the companion to send Xbox diagnostics or check status.";
}
static void applyXbbmReceipt(const std::string&body,const std::string&id){
 std::vector<std::string>v=split(body,'\t');if(v.size()!=4||v[0]!=id||v[3].empty()||v[3][v[3].size()-1]!='\n')throw std::runtime_error("Invalid report status response");
 v[3].erase(v[3].size()-1);if((v[1]!="ok"&&v[1]!="expired")||(v[2]!="0"&&v[2]!="1")||(v[3]!="0"&&v[3]!="1"))throw std::runtime_error("Invalid report receipt flags");
 Lock l(modelLock);if(model.reportId!=id)return;model.reportPhoneSaved=v[2]=="1";model.reportTxtSaved=v[3]=="1";
 model.reportState=v[1]=="expired"?6:model.reportPhoneSaved&&model.reportTxtSaved?4:3;model.xbbm.working=false;
 model.status=model.reportState==6?"This link expired. Close and reopen Report a bug.":model.reportState==4?"Report received. Thank you!":"Phone and Xbox parts can be sent in either order.";
}
static void checkXbbmReport(){Model m;{Lock l(modelLock);m=model;}if(!m.paired||m.reportId.empty())return;Http h;h.open(m.host,m.port,"/api/xbbm/report/status?id="+m.reportId,m.key);applyXbbmReceipt(h.body(256),m.reportId);}
static void sendXbbmReport(){
 Model m;{Lock l(modelLock);m=model;}
 if(!m.paired)throw std::runtime_error("Pair the local companion before sending diagnostics");
 std::string body=m.reportUpload;
 if(body.empty()){
  std::string local;body=reportPayload(m,local);body.erase(body.size()-1);
  body+=",\"id\":\""+m.reportId+"\",\"date\":\""+m.reportDate+"\",\"include_summary\":"+(m.xbbm.summary?"true":"false")+",\"events\":[";
  const char*events[]={"app_started","companion_found","paired","transfer_queued","transfer_complete","transfer_failed","update_checked","update_staged"};
  unsigned mask;{Lock l(logLock);mask=reportEventMask;}bool first=true;
  if(m.xbbm.events)for(int i=0;i<8;++i)if(mask&(1<<i)){if(!first)body+=",";body+="\""+std::string(events[i])+"\"";first=false;}
  body+="]}";{Lock l(modelLock);model.reportUpload=body;model.xbbm.frozen=true;}
 }
 Http h;h.open(m.host,m.port,"/api/xbbm/report/upload",m.key,0,"","POST",body);applyXbbmReceipt(h.body(256),m.reportId);
}
static void checkXbbmUpdates(){
 Model m;{Lock l(modelLock);m=model;model.updateState=1;model.updateProgress="";}
 if(!m.paired)throw std::runtime_error("Pair the companion before checking GitHub");
 std::string channel=m.xbbm.channel?"developer":"official";Http h;h.open(m.host,m.port,"/api/xbbm/releases?version=" TRANSFER360_VERSION "&channel="+channel,m.key);
 std::vector<std::string>rows=split(h.body(65536),'\n');if(rows.size()<3||rows.size()>16)throw std::runtime_error("Invalid XBBM release catalog");
 std::vector<std::string>head=split(rows[0],'\t');if(head.size()!=4||head[0]!="XBBM1"||head[1]!=channel||(head[2]!="available"&&head[2]!="current")||(head[2]=="available"&&!bbmVersion(head[3])))throw std::runtime_error("Invalid XBBM release metadata");
 std::string notes;std::vector<XBBM::Release>history;
 for(size_t i=1;i<rows.size();++i){std::vector<std::string>v=split(rows[i],'\t');if(v.size()==2&&v[0]=="notes")notes=dec(v[1]);else if(v.size()==3&&v[0]=="release"&&bbmVersion(v[1])){XBBM::Release r;r.version=v[1];r.notes=dec(v[2]);history.push_back(r);}else if(!rows[i].empty())throw std::runtime_error("Invalid XBBM history response");}
 {Lock l(modelLock);if(model.xbbm.channel!=m.xbbm.channel)return;model.updateState=head[2]=="available"?3:2;model.updateVersion=head[3];model.xbbm.notes=notes;model.xbbm.history=history;model.xbbm.previous=false;model.status=head[2]=="available"?"A GitHub update is available in XBBM.":"No newer compatible release in this channel.";}
}
