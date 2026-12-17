#include "github_release.h"
#include "update_install.h"
#include <stdexcept>
#include <cctype>
#include <cstring>
extern "C" {
#include "../vendor/puff/puff.h"
}

namespace t360 {
namespace GitHub {
namespace {

bool digit(char ch) { return ch >= '0' && ch <= '9'; }

bool number(const std::string& value) {
    return !value.empty() && value.find_first_not_of("0123456789") == std::string::npos;
}

struct Version {
    std::vector<std::string> core, pre;
    explicit Version(const std::string& raw) {
        if (raw.empty() || raw.size() > 64) throw std::runtime_error("Invalid release version");
        const size_t dash = raw.find('-');
        core = split(raw.substr(0, dash), '.');
        if (core.size() != 3) throw std::runtime_error("Invalid release version");
        for (size_t i = 0; i < core.size(); ++i) {
            if (!number(core[i]) || (core[i].size() > 1 && core[i][0] == '0')) {
                throw std::runtime_error("Invalid release version");
            }
        }
        if (dash != std::string::npos) {
            pre = split(raw.substr(dash + 1), '.');
            for (size_t i = 0; i < pre.size(); ++i) {
                if (pre[i].empty() || pre[i].find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-") != std::string::npos ||
                    (number(pre[i]) && pre[i].size() > 1 && pre[i][0] == '0')) {
                    throw std::runtime_error("Invalid release prerelease identifier");
                }
            }
        }
    }
};

int compareNumber(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    return a.compare(b);
}

int compare(const Version& a, const Version& b) {
    for (size_t i = 0; i < 3; ++i) {
        int order = compareNumber(a.core[i], b.core[i]);
        if (order) return order;
    }
    if (a.pre.empty() != b.pre.empty()) return a.pre.empty() ? 1 : -1;
    for (size_t i = 0; i < std::min(a.pre.size(), b.pre.size()); ++i) {
        const bool an = number(a.pre[i]), bn = number(b.pre[i]);
        if (an != bn) return an ? -1 : 1;
        const int order = an ? compareNumber(a.pre[i], b.pre[i]) : a.pre[i].compare(b.pre[i]);
        if (order) return order;
    }
    if (a.pre.size() == b.pre.size()) return 0;
    return a.pre.size() < b.pre.size() ? -1 : 1;
}

// GitHub returns nested metadata we do not consume. Token ends let callers skip it.
struct Token {
    size_t start, end;
    unsigned next;
    char kind;
};

class Json {
public:
    explicit Json(const std::string& input) : input(input), at(0) {
        if (input.size() > MaxCatalogBytes) fail();
        parse(0);
        whitespace();
        if (at != input.size() || tokens[0].kind != '[') fail();
    }

    bool is(unsigned index, char kind) const {
        return index < tokens.size() && tokens[index].kind == kind;
    }

    unsigned end(unsigned index) const { return tokens[index].next; }

    unsigned field(unsigned index, const char* name) const {
        if (!is(index, '{')) return (unsigned)tokens.size();
        for (unsigned key = index + 1; key < end(index); key = end(key + 1)) {
            if (string(key, 128) == name) return key + 1;
        }
        return (unsigned)tokens.size();
    }

    std::string string(unsigned index, size_t limit) const {
        if (!is(index, '"')) return "";
        const Token& token = tokens[index];
        std::string output;
        for (size_t i = token.start + 1; i + 1 < token.end && output.size() < limit; ++i) {
            unsigned char ch = (unsigned char)input[i];
            if (ch == '\\') {
                ch = (unsigned char)input[++i];
                if (ch == 'u') {
                    unsigned code = 0;
                    for (int n = 0; n < 4; ++n) code = code * 16 + hex(input[++i]);
                    if (code <= 127) ch = (unsigned char)code;
                    else ch = code == 0x2013 || code == 0x2014 ? '-' : '?';
                } else if (ch == 'n' || ch == 'r' || ch == 't' || ch == 'b' || ch == 'f') {
                    ch = ' ';
                }
            }
            output += (char)ch;
        }
        return output;
    }

    unsigned size(unsigned index) const {
        if (!is(index, '0')) return 0;
        const Token& token = tokens[index];
        unsigned result = 0;
        for (size_t i = token.start; i < token.end; ++i) {
            if (!digit(input[i]) || result > MaxArchiveBytes / 10) return 0;
            result = result * 10 + input[i] - '0';
        }
        return result <= MaxArchiveBytes ? result : 0;
    }

private:
    const std::string& input;
    size_t at;
    std::vector<Token> tokens;

    static void fail() { throw std::runtime_error("GitHub returned an invalid release catalog"); }

    void whitespace() {
        while (at < input.size() && (input[at] == ' ' || input[at] == '\r' || input[at] == '\n' || input[at] == '\t')) ++at;
    }

    bool take(char ch) {
        if (at == input.size() || input[at] != ch) return false;
        ++at;
        return true;
    }

    void digits() {
        if (at == input.size() || !digit(input[at])) fail();
        while (at < input.size() && digit(input[at])) ++at;
    }

    void parseString() {
        ++at;
        while (at < input.size()) {
            const unsigned char ch = (unsigned char)input[at++];
            if (ch == '"') return;
            if (ch < 32) fail();
            if (ch != '\\') continue;
            if (at >= input.size()) fail();
            const char escape = input[at++];
            if (escape == 'u') {
                for (int i = 0; i < 4; ++i) if (at == input.size() || hex(input[at++]) < 0) fail();
            } else if (!strchr("\"\\/bfnrt", escape) || !escape) {
                fail();
            }
        }
        fail();
    }

    void parse(unsigned depth) {
        whitespace();
        if (at == input.size() || depth > 24 || tokens.size() >= 65536) fail();
        Token token = {at, 0, 0, input[at]};
        const unsigned index = (unsigned)tokens.size();
        tokens.push_back(token);
        if (token.kind == '[' || token.kind == '{') {
            ++at;
            const char close = token.kind == '[' ? ']' : '}';
            whitespace();
            if (!take(close)) {
                for (;;) {
                    if (token.kind == '{') {
                        if (at == input.size() || input[at] != '"') fail();
                        parse(depth + 1);
                        whitespace();
                        if (!take(':')) fail();
                    }
                    parse(depth + 1);
                    whitespace();
                    if (take(close)) break;
                    if (!take(',')) fail();
                    whitespace();
                }
            }
        } else if (token.kind == '"') {
            parseString();
        } else if (token.kind == 't' || token.kind == 'f' || token.kind == 'n') {
            const std::string literal = token.kind == 't' ? "true" : token.kind == 'f' ? "false" : "null";
            if (input.compare(at, literal.size(), literal) != 0) fail();
            at += literal.size();
        } else {
            token.kind = '0';
            take('-');
            if (!take('0')) digits();
            if (take('.')) digits();
            if (take('e') || take('E')) {
                if (!take('+')) take('-');
                digits();
            }
        }
        token.end = at;
        token.next = (unsigned)tokens.size();
        tokens[index] = token;
    }
};

bool newer(const Asset& a, const Asset& b) { return compareVersions(a.version, b.version) > 0; }

unsigned le16(const std::string& data, size_t at) {
    return (unsigned char)data[at] | ((unsigned)(unsigned char)data[at + 1] << 8);
}

unsigned le32(const std::string& data, size_t at) {
    return le16(data, at) | (le16(data, at + 2) << 16);
}

unsigned crc32(const std::string& data) {
    unsigned crc = 0xffffffffu;
    for (size_t i = 0; i < data.size(); ++i) {
        crc ^= (unsigned char)data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void requireZip(bool valid) {
    if (!valid) throw std::runtime_error("The GitHub ZIP does not contain a valid Transfer360 update");
}

}

std::string catalogUrl(const std::string& repository) {
    return "https://api.github.com/repos/" + repository + "/releases?per_page=100";
}

int compareVersions(const std::string& left, const std::string& right) {
    return compare(Version(left), Version(right));
}

std::vector<Asset> readCatalog(const std::string& body, const std::string& repository, bool developer) {
    const Json doc(body);
    const Version minimum("0.2.2-dev.1");
    const std::string downloads = "https://github.com/" + repository + "/releases/download/";
    std::vector<Asset> releases;
    for (unsigned row = 1; row < doc.end(0); row = doc.end(row)) {
        if (!doc.is(doc.field(row, "draft"), 'f') || !doc.is(doc.field(row, "prerelease"), developer ? 't' : 'f')) continue;
        const std::string tag = doc.string(doc.field(row, "tag_name"), 66);
        if (tag.empty() || tag[0] != 'v') continue;
        Asset release;
        release.version = tag.substr(1);
        try {
            const Version version(release.version);
            if (version.pre.empty() == developer || compare(version, minimum) < 0) continue;
        } catch (const std::runtime_error&) {
            continue;
        }
        const unsigned files = doc.field(row, "assets");
        if (!doc.is(files, '[')) continue;
        const std::string name = "Transfer360-" + tag + ".zip";
        const std::string url = downloads + tag + "/" + name;
        unsigned matches = 0;
        for (unsigned file = files + 1; file < doc.end(files); file = doc.end(file)) {
            if (doc.string(doc.field(file, "name"), 160) != name) continue;
            ++matches;
            if (doc.string(doc.field(file, "state"), 9) != "uploaded" || doc.string(doc.field(file, "browser_download_url"), 512) != url) continue;
            const unsigned size = doc.size(doc.field(file, "size"));
            std::string digest = doc.string(doc.field(file, "digest"), 72);
            if (!size || digest.size() != 71 || digest.compare(0, 7, "sha256:") != 0) continue;
            digest.erase(0, 7);
            if (digest.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) continue;
            for (size_t i = 0; i < digest.size(); ++i) digest[i] = (char)std::tolower((unsigned char)digest[i]);
            release.size = size;
            release.url = url;
            release.digest = digest;
        }
        if (matches != 1 || !release.size) continue;
        const std::string notes = doc.string(doc.field(row, "body"), 2000);
        for (size_t i = 0; i < notes.size(); ++i) {
            const unsigned char ch = (unsigned char)notes[i];
            if (ch == '*' || ch == '#' || (ch & 0xc0) == 0x80) continue;
            release.notes += ch < 32 ? ' ' : ch > 126 ? '?' : (char)ch;
        }
        releases.push_back(release);
    }
    std::sort(releases.begin(), releases.end(), newer);
    return releases;
}

Archive::Archive(const std::string& bytes, const std::string& version) : bytes(bytes) {
    requireZip(bytes.size() >= 22 && bytes.size() <= MaxArchiveBytes);
    const size_t earliest = bytes.size() > 65557 ? bytes.size() - 65557 : 0;
    size_t end = bytes.size() - 22;
    while (le32(bytes, end) != 0x06054b50u || end + 22 + le16(bytes, end + 20) != bytes.size()) {
        requireZip(end > earliest);
        --end;
    }
    const unsigned count = le16(bytes, end + 10);
    const size_t central = le32(bytes, end + 16);
    requireZip(!le16(bytes, end + 4) && !le16(bytes, end + 6) && le16(bytes, end + 8) == count &&
               count >= 6 && count <= 512 && central <= end && le32(bytes, end + 12) == end - central);
    const std::string prefix = "Transfer360-v" + version + "/USB/Transfer360/";
    size_t at = central;
    for (unsigned i = 0; i < count; ++i) {
        requireZip(end - at >= 46 && le32(bytes, at) == 0x02014b50u);
        const unsigned nameLength = le16(bytes, at + 28);
        const unsigned entryLength = 46 + nameLength + le16(bytes, at + 30) + le16(bytes, at + 32);
        requireZip(nameLength && nameLength <= 1024 && entryLength <= end - at);
        const std::string name = bytes.substr(at + 46, nameLength);
        if (name.compare(0, prefix.size(), prefix) == 0 && name[name.size() - 1] != '/') {
            unsigned file = 0;
            while (file < 6 && name != prefix + updateFiles[file]) ++file;
            requireZip(file < 6 && !files[file].size);
            Entry& entry = files[file];
            const unsigned flags = le16(bytes, at + 8);
            const unsigned mode = le32(bytes, at + 38) >> 16;
            const size_t local = le32(bytes, at + 42);
            entry.method = le16(bytes, at + 10);
            entry.crc = le32(bytes, at + 16);
            entry.compressed = le32(bytes, at + 20);
            entry.size = le32(bytes, at + 24);
            requireZip(!le16(bytes, at + 34) && !(flags & ~0x0808u) && (mode & 0170000) != 0120000 &&
                       (entry.method == 0 || entry.method == 8) && entry.size && entry.size <= 16u * 1024u * 1024u &&
                       local <= central && central - local >= 30 && le32(bytes, local) == 0x04034b50u &&
                       le16(bytes, local + 6) == flags && le16(bytes, local + 8) == entry.method &&
                       le16(bytes, local + 26) == nameLength && nameLength <= central - local - 30 &&
                       bytes.compare(local + 30, nameLength, name) == 0);
            const size_t offset = local + 30 + nameLength + le16(bytes, local + 28);
            requireZip(offset <= central && entry.compressed && entry.compressed <= central - offset);
            entry.offset = (unsigned)offset;
        }
        at += entryLength;
    }
    requireZip(at == end && unpackedSize() <= MaxArchiveBytes);
    for (unsigned i = 0; i < 6; ++i) requireZip(files[i].size != 0);
}

unsigned Archive::unpackedSize() const {
    unsigned total = 0;
    for (unsigned i = 0; i < 6; ++i) total += files[i].size;
    return total;
}

unsigned Archive::largestFile() const {
    unsigned size = 0;
    for (unsigned i = 0; i < 6; ++i) size = std::max(size, files[i].size);
    return size;
}

std::string Archive::extract(unsigned index) const {
    requireZip(index < 6);
    const Entry& file = files[index];
    std::string output(file.size, '\0');
    if (file.method == 0) {
        requireZip(file.compressed == file.size);
        memcpy(&output[0], bytes.data() + file.offset, file.size);
    } else {
        unsigned long outputSize = file.size, inputSize = file.compressed;
        const int result = puff((unsigned char*)&output[0], &outputSize,
                                (const unsigned char*)bytes.data() + file.offset, &inputSize);
        requireZip(result == 0 && outputSize == file.size && inputSize == file.compressed);
    }
    requireZip(crc32(output) == file.crc);
    if (index >= 4) requireZip(output.compare(0, 4, "XEX2") == 0);
    return output;
}

}
}
