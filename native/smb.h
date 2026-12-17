#ifndef TRANSFER360_SMB_H
#define TRANSFER360_SMB_H
#include "core.h"

namespace t360 { namespace SMB {
struct Address {
 std::string host,share;
 int port;
 Address():port(445){}
};
// The legacy port option is for configurations already saved by older builds.
bool parseAddress(const std::string& text,Address& address,bool allowLegacyPort=false);
std::string formatAddress(const Address& address);
const char* addressError(const std::string& text);
bool validUser(const std::string& user);
void clearPassword(std::string& password);

struct Login {
 Address address;
 std::string user,password;
 ~Login(){clearPassword(password);}
};

// The caller can interrupt network waits by throwing from this callback.
typedef void (*Check)(const void*);
std::vector<Entry> list(const Login& login,const std::string& path,Check check);
std::vector<Entry> manifest(const Login& login,const std::string& path,Check check);

class Reader {
 struct OpenFile;
 OpenFile* file;
 Reader(const Reader&);
 Reader& operator=(const Reader&);
 public:
 Reader():file(NULL){}
 ~Reader();
 void open(const Login& login,const Job& job,Check check);
 int read(char* buffer,int size,U64 offset);
 void verify(const Job& job);
};
}}
#endif
