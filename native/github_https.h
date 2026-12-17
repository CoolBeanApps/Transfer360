#ifndef TRANSFER360_GITHUB_HTTPS_H
#define TRANSFER360_GITHUB_HTTPS_H
#include <string>

namespace t360 {
namespace GitHub {

// Called outside TLS library functions. The caller may throw to cancel.
typedef void (*Progress)(unsigned completed, unsigned expected);
void get(const std::string& url, unsigned limit, unsigned expected,
         std::string& output, Progress progress);

}
}
#endif
