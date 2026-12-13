#ifndef XBOX_BIG_BEAN_MODULE_H
#define XBOX_BIG_BEAN_MODULE_H
#include <string>
#include <vector>
namespace t360 { struct Painter; }
namespace XBBM {
enum Page { Closed, Updates, Report, History };
enum Action { NoAction, ChannelChanged, CheckUpdates, InstallUpdate, AutomaticChanged,
 OpenHistory, CancelDownload, CloseModule, SummaryChanged, EventsChanged, SendDiagnostics, PreviousSelected };
struct Config {
 const char* application;const char* version;const char* repository;const char* reportSite;
 Config(const char*a,const char*v,const char*r,const char*s):application(a),version(v),repository(r),reportSite(s){}
};
struct Release {std::string version,notes;};
struct State {
 int page,focus,channel;bool automatic,summary,events,frozen,working,previous;
 std::string notes;std::vector<Release>history;
 State():page(Closed),focus(0),channel(1),automatic(true),summary(true),events(false),frozen(false),working(false),previous(false){}
};
struct View {
 std::string available,status,progress,reportId,reportStatus;
 int updateState,reportState;bool paired,phoneSaved,txtSaved;
 std::vector<std::string>qr;
 View():updateState(0),reportState(0),paired(false),phoneSaved(false),txtSaved(false){}
};
bool navigate(State&state,int direction);
Action activate(State&state);
std::vector<std::string> qr(const std::string&url);
std::string phoneUrl(const Config&config,const std::string&id,const std::string&date);
void draw(t360::Painter&p,const Config&config,const State&state,const View&view,unsigned accent);
}
#endif
