// Included after the LAN HTTP client. Network/storage runs on the control worker.
#include "support_qr.h"
static void phoneOnlyReport(){Lock l(modelLock);model.reportState=3;model.reportId="";model.reportLink=phoneReportLink;model.reportQR.clear();for(size_t i=0;i<sizeof(phoneReportQR)/sizeof(phoneReportQR[0]);++i)model.reportQR.push_back(phoneReportQR[i]);}
static std::string reportPayload(const Model&m,std::string&local){
 const char*names[]={"uptime_seconds","paired","menu","queued","downloading","paused","complete","failed","canceled","free_bytes","update_state"};
 U64 counters[]={GetTickCount()/1000,(U64)(m.paired?1:0),(U64)m.tab,0,0,0,0,0,0,m.freeBytes,(U64)m.updateState};
 for(size_t i=0;i<m.jobs.size();++i)if(m.jobs[i].state>=0&&m.jobs[i].state<6)++counters[3+m.jobs[i].state];
 std::string body="{\"version\":\"" TRANSFER360_VERSION "\",\"request_id\":\""+m.reportNonce+"\",\"counters\":{";
 local="TRANSFER360 BUG REPORT\nApplication: Transfer360\nVersion: " TRANSFER360_VERSION "\n\nAnonymous diagnostic counters\n";
 for(int i=0;i<11;++i){if(i)body+=",";body+="\""+std::string(names[i])+"\":"+num(counters[i]);local+=std::string(names[i])+": "+num(counters[i])+"\n";}
 local+="\nNo credentials, filenames, paths, addresses, or raw logs are included.\n";
 return body+"}}";
}
static void startBugReport(){
 Model m;{Lock l(modelLock);m=model;}
 if(!m.paired)throw std::runtime_error("Pair the companion before sending diagnostics");
 std::string local,body=reportPayload(m,local);
 writeSmall("D:\\transfer360-report.txt",local);
 Http h;h.open(m.host,m.port,"/api/report/start",m.key,0,"","POST",body);
 std::vector<std::string>rows=split(h.body(32768),'\n');
 if(rows.size()<24||rows[0].size()!=32||rows[0].find_first_not_of("0123456789abcdef")!=std::string::npos)throw std::runtime_error("Invalid report ID response");
 const std::string prefix="https://coolbeanapps.lol/submit-bug-report-xbox-360/?id="+rows[0]+"&";
 if(rows[1].compare(0,prefix.size(),prefix)!=0||rows[1].size()>512)throw std::runtime_error("Invalid bug-report link");
 std::vector<std::string>qr(rows.begin()+2,rows.end()-1);
 if(qr.size()<21||qr.size()>85)throw std::runtime_error("Invalid report QR size");
 for(size_t i=0;i<qr.size();++i)if(qr[i].size()!=qr.size()||qr[i].find_first_not_of("01")!=std::string::npos)throw std::runtime_error("Invalid report QR data");
 Lock l(modelLock);model.reportId=rows[0];model.reportLink=rows[1];model.reportQR=qr;
 if(model.reportState)model.reportState=3;
 model.status="Diagnostic TXT received. Scan the QR to describe the problem.";
}
static void checkBugReport(){
 Model m;{Lock l(modelLock);m=model;}
 if(m.reportId.empty()||!m.paired)return;
 Http h;h.open(m.host,m.port,"/api/report/status?id="+enc(m.reportId),m.key);
 std::string state=h.body(64);
 if(state!="complete"&&state!="waiting"&&state!="expired")throw std::runtime_error("Invalid report status");
 Lock l(modelLock);if(model.reportState){model.reportState=state=="complete"?4:state=="expired"?6:3;}
 if(state=="complete")model.status="Bug report received. Thank you!";
}
