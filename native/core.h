#ifndef TRANSFER360_CORE_H
#define TRANSFER360_CORE_H
#define TRANSFER360_VERSION "0.3.2-dev.1"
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
struct Job {
 std::string name,path,etag,dest,host,key,user,error,phase;
 int port,state;
 U64 size,done;
 double speed;
 bool smb;
 Job():port(8100),state(0),size(0),done(0),speed(0),smb(false){}
};
// state: 0 queued, 1 downloading, 2 paused, 3 complete, 4 failed, 5 canceled.
enum Keyboard { NoKeyboard, ServerAddress, ServerUser, ServerPassword, CompanionAddress, PairingCode };
enum KeyboardLayout { Letters, Symbols, NumberPad };
enum Setting { ConnectionSettings, Refresh, Appearance, AppUpdates, BugReport, CompanionSettings };
enum ConnectionField { AddressField, UserField, PasswordField, ConnectButton, SaveServerButton, SavedServersButton };
enum CompanionField { BridgeAddressField, PairButton, BridgeBrowseButton, GoogleButton };
enum Panel { NoPanel, SavedServers, SmbHelp, AccentPicker };
enum Accent { Mint, Ocean, Violet, Amber, AccentCount };
extern const char* const accentNames[AccentCount];
struct ServerProfile {
 std::string address,user;
 ServerProfile(const std::string& a,const std::string& u):address(a),user(u){}
};
enum ControllerButton { PadA, PadB, PadX, PadY, PadLB, PadRB, PadLT, PadStart, PadBack, PadLS, PadRS };
extern const int fileRows, transferRows;
struct Model {
 std::string host,key,remotePath,localPath,destination,status,serverAddress,serverUser;
 std::string signedInAddress,signedInUser,keyboardError;
 std::vector<Entry> remote,local; std::vector<Job> jobs;
 std::vector<ServerProfile> servers;
 int port,tab,pane,remoteIndex,localIndex,queueIndex,connectionIndex,settingsIndex,accent;
 int colorFocus,companionIndex,serverIndex,panel;
 XBBM::State xbbm;
 bool busy,paired,pauseAll,quitConfirm,sidebarFocus; U64 freeBytes;
 bool direct,smbConnected,passwordSet,companionOpen;
 int keyboard,keyIndex,keyLayout,totalJobs,totalActive;
 bool keyCaps,passwordVisible;
 size_t cursor;
 std::string input; // Password input here is masked.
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
 Model():port(8100),tab(2),pane(0),remoteIndex(0),localIndex(0),queueIndex(0),connectionIndex(AddressField),settingsIndex(ConnectionSettings),accent(Ocean),colorFocus(Ocean),companionIndex(0),serverIndex(0),panel(NoPanel),busy(false),paired(false),pauseAll(false),quitConfirm(false),sidebarFocus(false),freeBytes(0),direct(true),smbConnected(false),passwordSet(false),companionOpen(false),keyboard(NoKeyboard),keyIndex(0),keyLayout(Letters),totalJobs(-1),totalActive(-1),keyCaps(false),passwordVisible(false),cursor(0),updateDialog(0),updateState(0),googleOverlay(false),reportPhoneSaved(false),reportTxtSaved(false),reportState(0){xbbm.channel=std::string(TRANSFER360_VERSION).find('-')==std::string::npos?0:1;}
 bool serverReady() const {return direct?smbConnected:paired;}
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
int keyboardColumns(const Model& model);
const char* keyboardKeys(const Model& model);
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
float controllerIcon(Painter& painter,float x,float y,ControllerButton button);
void controllerHint(Painter& painter,float x,float y,ControllerButton button,const std::string& label);
// Copy at most the visible rows; graphics never hold the runtime state lock.
Model makeFrameModel(const Model& source);
void draw(Painter& p,const Model& m,unsigned long tick,const std::string* revealedPassword=NULL);
}
#endif
