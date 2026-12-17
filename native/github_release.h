#ifndef TRANSFER360_GITHUB_RELEASE_H
#define TRANSFER360_GITHUB_RELEASE_H

#include "core.h"

namespace t360 {
namespace GitHub {

static const unsigned MaxArchiveBytes = 32u * 1024u * 1024u;
static const unsigned MaxCatalogBytes = 1024u * 1024u;

struct Asset {
    std::string version, notes, url, digest;
    unsigned size;
    Asset() : size(0) {}
};

std::string catalogUrl(const std::string& repository);
std::vector<Asset> readCatalog(const std::string& json, const std::string& repository, bool developer);
int compareVersions(const std::string& left, const std::string& right);

// Read a verified release ZIP using only the installer's six predefined paths.
class Archive {
public:
    Archive(const std::string& bytes, const std::string& version);
    std::string extract(unsigned index) const;
    unsigned unpackedSize() const;
    unsigned largestFile() const;

private:
    struct Entry {
        unsigned offset, compressed, size, method, crc;
        Entry() : offset(0), compressed(0), size(0), method(0), crc(0) {}
    };
    const std::string& bytes;
    Entry files[6];
};

}
}
#endif
