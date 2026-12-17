// Xbox TLS setup follows Browser360 and the MIT-licensed x360-homebrew-libs port.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef TRANSFER360_RUNTIME_TEST
#include "../tests/runtime/platform_shim.h"
#include <fstream>
#else
#include <xtl.h>
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "github_https.h"
#include "core.h"
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/x509_crt.h>
#include "../vendor/mbedtls/CaCerts.inc"
#include <stdexcept>
#include <cctype>

extern "C" int mbedtls_hardware_poll(void*, unsigned char* output, size_t size, size_t* written) {
    *written = 0;
    if (XNetRandom(output, (unsigned)size) != 0) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    *written = size;
    return 0;
}

namespace t360 {
namespace GitHub {
namespace {

const unsigned MaxHeader = 16384;
const unsigned IdleTimeout = 30000;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Address {
    std::string host, path;
    explicit Address(const std::string& url) {
        require(url.size() <= 8192 && url.compare(0, 8, "https://") == 0, "GitHub returned an invalid download link");
        for (size_t i = 8; i < url.size(); ++i) {
            const unsigned char ch = (unsigned char)url[i];
            require(ch > 32 && ch < 127 && ch != '\\' && ch != '#', "GitHub returned an invalid download link");
        }
        const size_t slash = url.find('/', 8);
        require(slash != std::string::npos, "GitHub returned an invalid download link");
        host = url.substr(8, slash - 8);
        path = url.substr(slash);
        const bool api = host == "api.github.com" && path == "/repos/CoolBeanApps/Transfer360/releases?per_page=100";
        const bool release = host == "github.com" && path.find("/CoolBeanApps/Transfer360/releases/download/") == 0;
        const bool asset = (host == "release-assets.githubusercontent.com" || host == "objects.githubusercontent.com") &&
                           path.find("/github-production-release-asset") == 0;
        require(api || release || asset, "GitHub redirected to an unsupported download address");
    }
};

std::string trustedRoots() {
#ifdef TRANSFER360_RUNTIME_TEST
    // The host fixture substitutes only the connection and its test root.
    const char* path = std::getenv("TRANSFER360_TEST_CA");
    if (path) {
        std::ifstream file(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }
#endif
    return g_caPem;
}

class Connection {
public:
    Connection(unsigned expected, Progress progress, DWORD started)
        : socketFd(INVALID_SOCKET), expected(expected), completed(0), progress(progress), started(started), lastByte(GetTickCount()) {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&random);
        mbedtls_x509_crt_init(&roots);
        mbedtls_ssl_config_init(&config);
        mbedtls_ssl_init(&tls);
    }

    ~Connection() {
        mbedtls_ssl_free(&tls);
        mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&roots);
        mbedtls_ctr_drbg_free(&random);
        mbedtls_entropy_free(&entropy);
        if (socketFd != INVALID_SOCKET) closesocket(socketFd);
    }

    void open(const Address& url) {
        SYSTEMTIME now;
        GetSystemTime(&now);
        require(now.wYear >= 2020 && now.wYear <= 2099, "Set the Xbox date and time for GitHub HTTPS");
        const sockaddr_in address = resolve(url.host);
        socketFd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        require(socketFd != INVALID_SOCKET, "Could not open a GitHub socket");
        BOOL internetSocket = TRUE;
        require(setsockopt(socketFd, SOL_SOCKET, 0x5801, (const char*)&internetSocket, sizeof(internetSocket)) == 0,
                "Could not enable the Xbox Internet socket");
        u_long nonblocking = 1;
        require(ioctlsocket(socketFd, FIONBIO, &nonblocking) == 0, "Could not configure the GitHub connection");
        if (connect(socketFd, (const sockaddr*)&address, sizeof(address)) == SOCKET_ERROR) {
            wait(true);
#ifdef TRANSFER360_RUNTIME_TEST
            int error = 0;
            socklen_t length = sizeof(error);
            require(getsockopt(socketFd, SOL_SOCKET, SO_ERROR, (char*)&error, &length) == 0 && !error,
                    "Could not reach GitHub. Check the Xbox Internet connection");
#endif
        }
        lastByte = GetTickCount();
        const std::string ca = trustedRoots();
        const unsigned char name[] = "Transfer360 GitHub updates";
        require(mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, name, sizeof(name) - 1) == 0,
                "Could not initialize Xbox HTTPS randomness");
        require(!ca.empty() && mbedtls_x509_crt_parse(&roots, (const unsigned char*)ca.c_str(), ca.size() + 1) >= 0,
                "Could not load the GitHub certificate authorities");
        require(mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                           MBEDTLS_SSL_PRESET_DEFAULT) == 0, "Could not configure GitHub HTTPS");
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&config, &roots, NULL);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &random);
        mbedtls_ssl_conf_min_version(&config, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
        require(mbedtls_ssl_setup(&tls, &config) == 0 && mbedtls_ssl_set_hostname(&tls, url.host.c_str()) == 0,
                "Could not initialize the GitHub TLS session");
        mbedtls_ssl_set_bio(&tls, this, sendTls, receiveTls, NULL);
        int result;
        do {
            check();
            result = mbedtls_ssl_handshake(&tls);
        } while (retry(result));
        const unsigned flags = mbedtls_ssl_get_verify_result(&tls);
        if (flags != 0xffffffffu && (flags & (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE))) {
            throw std::runtime_error("GitHub certificate date check failed. Check the Xbox date and time");
        }
        require(result == 0 && flags == 0, "Could not verify the GitHub HTTPS connection");
    }

    void write(const std::string& request) {
        size_t sent = 0;
        while (sent < request.size()) {
            check();
            const int result = mbedtls_ssl_write(&tls, (const unsigned char*)request.data() + sent, request.size() - sent);
            if (retry(result)) continue;
            require(result > 0, "GitHub connection closed while sending a request");
            sent += result;
        }
    }

    int read(char* data, size_t cap) {
        for (;;) {
            check();
            const int result = mbedtls_ssl_read(&tls, (unsigned char*)data, cap);
            if (retry(result)) continue;
            if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
            require(result >= 0, "GitHub connection ended during the download");
            return result;
        }
    }

    void received(unsigned count) {
        completed = count;
        check();
    }

private:
    SOCKET socketFd;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    mbedtls_x509_crt roots;
    mbedtls_ssl_config config;
    mbedtls_ssl_context tls;
    unsigned expected, completed;
    Progress progress;
    DWORD started, lastByte;

    void check() {
        if (progress) progress(completed, expected);
        const DWORD now = GetTickCount();
        require(now - lastByte < IdleTimeout && now - started < (expected ? 600000u : 45000u),
                "GitHub stopped responding. Try the update again");
    }

    sockaddr_in resolve(const std::string& host) {
        sockaddr_in address;
        ZeroMemory(&address, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_port = htons(443);
#ifdef TRANSFER360_RUNTIME_TEST
        const char* port = std::getenv("TRANSFER360_TEST_HTTPS_PORT");
        require(port && atoi(port) > 0 && atoi(port) < 65536, "HTTPS fixture port missing");
        address.sin_port = htons((unsigned short)atoi(port));
        address.sin_addr.s_addr = inet_addr("127.0.0.1");
        (void)host;
#else
        XNDNS* dns = NULL;
        require(XNetDnsLookup(host.c_str(), NULL, &dns) == 0 && dns, "Could not look up GitHub. Check Xbox network settings");
        try {
            const DWORD began = GetTickCount();
            while (dns->iStatus == WSAEINPROGRESS && GetTickCount() - began < 10000) {
                check();
                Sleep(50);
            }
            require(dns->iStatus == 0 && dns->cina > 0, "Could not look up GitHub. Check Xbox network settings");
            address.sin_addr = dns->aina[0];
        } catch (...) {
            XNetDnsRelease(dns);
            throw;
        }
        XNetDnsRelease(dns);
#endif
        return address;
    }

    void wait(bool writing) {
        for (;;) {
            check();
            fd_set ready, failed;
            FD_ZERO(&ready);
            FD_ZERO(&failed);
            FD_SET(socketFd, &ready);
            FD_SET(socketFd, &failed);
            timeval tick = {0, 100000};
            const int result = select(0, writing ? NULL : &ready, writing ? &ready : NULL, &failed, &tick);
            if (result < 0 && WSAGetLastError() == WSAEINTR) continue;
            require(result >= 0 && (result == 0 || !FD_ISSET(socketFd, &failed)), "GitHub connection failed");
            if (result > 0 && FD_ISSET(socketFd, &ready)) return;
        }
    }

    bool retry(int result) {
        if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        wait(result == MBEDTLS_ERR_SSL_WANT_WRITE);
        return true;
    }

    static int sendTls(void* context, const unsigned char* data, size_t size) {
        Connection& connection = *static_cast<Connection*>(context);
        const int result = send(connection.socketFd, (const char*)data, (int)size, 0);
        if (result > 0) connection.lastByte = GetTickCount();
        if (result >= 0) return result;
        const int error = WSAGetLastError();
        return error == WSAEWOULDBLOCK || error == WSAEINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : -1;
    }

    static int receiveTls(void* context, unsigned char* data, size_t size) {
        Connection& connection = *static_cast<Connection*>(context);
        const int result = recv(connection.socketFd, (char*)data, (int)size, 0);
        if (result > 0) connection.lastByte = GetTickCount();
        if (result >= 0) return result;
        const int error = WSAGetLastError();
        return error == WSAEWOULDBLOCK || error == WSAEINTR ? MBEDTLS_ERR_SSL_WANT_READ : -1;
    }
};

class Reader {
public:
    explicit Reader(Connection& connection) : connection(connection), buffer(16384), start(0), end(0) {}

    std::string line(unsigned limit) {
        std::string text;
        while (text.size() < limit) {
            require(fill(), "GitHub returned an incomplete HTTP response");
            if (buffer[start] == '\r') {
                ++start;
                require(fill() && buffer[start++] == '\n', "Invalid GitHub HTTP response");
                return text;
            }
            require(buffer[start] != '\n' && buffer[start] != '\0', "Invalid GitHub HTTP response");
            text += buffer[start++];
        }
        throw std::runtime_error("GitHub HTTP header is too long");
    }

    void append(std::string& output, unsigned count) {
        while (count) {
            require(fill(), "GitHub download ended before all bytes arrived");
            const unsigned size = std::min(count, end - start);
            output.append(&buffer[start], size);
            start += size;
            count -= size;
            connection.received((unsigned)output.size());
        }
    }

    void untilClosed(std::string& output, unsigned limit) {
        while (fill()) {
            const unsigned size = end - start;
            require(size <= limit - output.size(), "GitHub download exceeds its expected size");
            append(output, size);
        }
    }

private:
    Connection& connection;
    std::vector<char> buffer;
    unsigned start, end;

    bool fill() {
        if (start == end) {
            end = (unsigned)connection.read(&buffer[0], buffer.size());
            start = 0;
        }
        return end != 0;
    }
};

std::string lower(std::string text) {
    for (size_t i = 0; i < text.size(); ++i) text[i] = (char)std::tolower((unsigned char)text[i]);
    return text;
}

unsigned parseSize(const std::string& text, unsigned base, unsigned limit) {
    require(!text.empty(), "GitHub returned an invalid download size");
    unsigned size = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const int nibble = hex(text[i]);
        require(nibble >= 0 && (unsigned)nibble < base && (unsigned)nibble <= limit && size <= (limit - nibble) / base,
                "GitHub download exceeds its expected size");
        size = size * base + nibble;
    }
    return size;
}

struct Headers {
    int status;
    bool sized, chunked;
    unsigned size;
    std::string location, encoding;
    Headers(Reader& reader, unsigned cap) : status(0), sized(false), chunked(false), size(0) {
        std::string line = reader.line(MaxHeader);
        require(sscanf(line.c_str(), "HTTP/%*d.%*d %d", &status) == 1, "Invalid GitHub HTTP response");
        unsigned consumed = (unsigned)line.size() + 2;
        for (;;) {
            require(consumed < MaxHeader, "GitHub HTTP header is too long");
            line = reader.line(MaxHeader - consumed);
            consumed += (unsigned)line.size() + 2;
            if (line.empty()) break;
            const size_t colon = line.find(':');
            require(colon != std::string::npos, "Invalid GitHub HTTP header");
            const std::string name = lower(line.substr(0, colon));
            const size_t first = line.find_first_not_of(" \t", colon + 1);
            std::string value;
            if (first != std::string::npos) value = line.substr(first, line.find_last_not_of(" \t") - first + 1);
            if (name == "location") {
                location = value;
            } else if (name == "content-length" && status == 200) {
                require(!sized, "GitHub response has multiple lengths");
                sized = true;
                size = parseSize(value, 10, cap);
            } else if (name == "transfer-encoding" && status == 200) {
                require(!chunked && lower(value) == "chunked", "Unsupported GitHub transfer encoding");
                chunked = true;
            } else if (name == "content-encoding") {
                encoding = lower(value);
            }
        }
    }
};

bool redirect(int status) {
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

}

void get(const std::string& initial, unsigned limit, unsigned expected, std::string& output, Progress progress) {
    std::string url = initial;
    const DWORD started = GetTickCount();
    const unsigned cap = expected ? std::min(limit, expected) : limit;
    output.clear();
    for (unsigned hop = 0; hop <= 5; ++hop) {
        const Address address(url);
        Connection connection(expected, progress, started);
        connection.open(address);
        const std::string accept = expected ? "application/octet-stream" : "application/vnd.github+json";
        connection.write("GET " + address.path + " HTTP/1.1\r\nHost: " + address.host +
                         "\r\nUser-Agent: Transfer360/" TRANSFER360_VERSION "\r\nAccept: " + accept +
                         "\r\nX-GitHub-Api-Version: 2026-03-10\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
        Reader reader(connection);
        const Headers headers(reader, cap);
        if (redirect(headers.status)) {
            require(hop < 5 && !headers.location.empty(), "Too many GitHub download redirects");
            url = headers.location[0] == '/' ? "https://" + address.host + headers.location : headers.location;
            continue;
        }
        require(headers.status != 403 && headers.status != 429, "GitHub limited update requests. Try again later");
        require(headers.status == 200, "GitHub could not provide this release");
        require(headers.encoding.empty() || headers.encoding == "identity", "Unsupported GitHub content encoding");
        require(!(headers.sized && headers.chunked), "Ambiguous GitHub response length");
        if (headers.sized) {
            require(!expected || headers.size == expected, "Download size does not match the GitHub release");
            output.reserve(headers.size);
            reader.append(output, headers.size);
        } else if (headers.chunked) {
            for (;;) {
                const std::string line = reader.line(128);
                const unsigned size = parseSize(line.substr(0, line.find(';')), 16, cap - (unsigned)output.size());
                if (!size) break;
                reader.append(output, size);
                require(reader.line(1).empty(), "Invalid GitHub download chunk");
            }
        } else {
            reader.untilClosed(output, cap);
        }
        require(!expected || output.size() == expected, "GitHub download ended before all bytes arrived");
        return;
    }
}

}
}
