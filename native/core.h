#ifndef TRANSFER360_CORE_H
#define TRANSFER360_CORE_H
#define TRANSFER360_VERSION "0.2.1-dev.1"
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
 bool busy,paired,pauseAll,quitConfirm,sidebarFocus; U64 freeBytes;
 int keyboard,keyIndex,totalJobs,totalActive; std::string input;
 std::string googleLink,googleStatus;
 std::string updateVersion;
 int updateState; // 0 unchecked, 1 checking, 2 current, 3 available, 4 failed.
 std::vector<std::string> googleQR;
 bool googleOverlay;
 Model():port(8100),tab(2),pane(0),remoteIndex(0),localIndex(0),queueIndex(0),connectionIndex(0),settingsIndex(0),accent(0),busy(false),paired(false),pauseAll(false),quitConfirm(false),sidebarFocus(false),freeBytes(0),keyboard(0),keyIndex(0),totalJobs(-1),totalActive(-1),googleOverlay(false),updateState(0){}
};
std::string num(U64 n);
std::string enc(const std::string& s);
std::string dec(const std::string& s);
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
