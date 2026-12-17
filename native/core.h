#ifndef TRANSFER360_CORE_H
#define TRANSFER360_CORE_H
#define TRANSFER360_VERSION "0.2.4-dev.1"
#include "xbbm.h"
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#ifdef TRANSFER360_HOST
typedef unsigned long long U64;
#else
typedef unsigned __int64 U64;
#endif
namespace t360 {
struct Entry { std::string name,path,etag; U64 size; bool dir; Entry():size(0),dir(false){} };
struct Job { std::string name,path,etag,dest,host,key,error,phase; int port,state; U64 size,done; double speed; Job():port(8100),state(0),size(0),done(0),speed(0){} };
// state: 0 queued, 1 downloading, 2 paused, 3 complete, 4 failed, 5 canceled.
struct Model {
 std::string host,key,remotePath,localPath,destination,status,serverName,localIP;
 std::vector<Entry> remote,local; std::vector<Job> jobs;
 int port,tab,pane,remoteIndex,localIndex,queueIndex,connectionIndex,settingsIndex,accent;
 int colorFocus;
 XBBM::State xbbm;
 bool busy,paired,pauseAll,quitConfirm,sidebarFocus; U64 freeBytes;
 int keyboard,keyIndex,totalJobs,totalActive; std::string input;
 std::string googleLink,googleStatus;
 std::string updateVersion;
 std::string updateProgress;
 int updateDialog;
 int updateState; // 0 unchecked, 1 checking, 2 current, 3 available, 4 failed.
 std::vector<std::string> googleQR;
 bool googleOverlay;
 std::string reportId,reportLink,reportNonce;
 std::string reportDate;
 std::string reportUpload;
 bool reportPhoneSaved,reportTxtSaved;
 std::vector<std::string> reportQR;
 int reportState; // 0 closed, 1 confirm, 2 sending, 3 waiting, 4 complete, 5 failed, 6 expired.
 Model():port(8100),tab(2),pane(0),remoteIndex(0),localIndex(0),queueIndex(0),connectionIndex(0),settingsIndex(0),accent(0),colorFocus(0),busy(false),paired(false),pauseAll(false),quitConfirm(false),sidebarFocus(false),freeBytes(0),keyboard(0),keyIndex(0),totalJobs(-1),totalActive(-1),googleOverlay(false),updateState(0),reportState(0),updateDialog(0),reportPhoneSaved(false),reportTxtSaved(false){xbbm.channel=std::string(TRANSFER360_VERSION).find('-')==std::string::npos?0:1;}
};
std::string num(U64 n);
std::string enc(const std::string& s);
std::string dec(const std::string& s);
int hex(char c);
std::vector<std::string> split(const std::string& s,char delimiter);
std::vector<Entry> parseEntries(const std::string& text);
std::string bytes(U64 n);
std::string parent(const std::string& path,char separator='/');
std::string safeName(const std::string& original);
std::string safeRelative(const std::string& path);
std::string partialName(const std::string& identity);
std::string jobLabel(int state);
bool validAddress(const std::string& text,std::string& host,int& port);
// Directions: 1 up, 2 down, 3 left, 4 right. Returns true when preferences change.
bool navigate(Model& model,int direction);
bool enterPage(Model& model);
bool applyAccent(Model& model);
int sidebarPosition(int tab);
int sidebarTab(int position);
struct Stick { int last; unsigned long since,next; Stick():last(0),since(0),next(0){} int update(int x,int y,unsigned long now); };
struct Painter {
 virtual ~Painter(){};
 virtual void box(float x,float y,float w,float h,unsigned color,float radius=0)=0;
 virtual void text(float x,float y,const std::string& s,float size,unsigned color,float maxWidth=10000)=0;
 virtual void line(float x,float y,float x2,float y2,unsigned color,float width=2)=0;
};
// Copy at most the visible rows; graphics never hold the runtime state lock.
Model makeFrameModel(const Model& source);
void draw(Painter& p,const Model& m,unsigned long tick);
}
#endif
