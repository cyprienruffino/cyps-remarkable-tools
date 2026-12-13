// Sharing an app's files over Wi-Fi: a small HTTP server, for a page to
// browse them and download them, one by one or all in a zip (Zip below).
// From nix-remarkable-sdk (templates/appload/backend/http_share.h).
//
// Plain sockets, no Qt: the backend polls fd() with AppLoad's socket, and
// calls accept() when it's readable; each request is answered at once, by
// the handler given to start():
//
//   share::Server server;
//   const std::string url = server.start([](const std::string &path, const std::string &query) {
//       return share::Server::Response { "200 OK", "text/html; charset=utf-8", "<h1>Hello</h1>" };
//   });
//   // in the poll loop: if (fds[n].revents & POLLIN) server.accept();
#pragma once

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace share {

// The tablet's address on the Wi-Fi (or any network but loopback and USB), or ""
inline std::string address()
{
    std::string found, fallback;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) {
        return "";
    }
    for (ifaddrs *entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET || (entry->ifa_flags & IFF_LOOPBACK)) {
            continue;
        }
        char text[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(entry->ifa_addr)->sin_addr, text, sizeof text);
        const std::string name = entry->ifa_name;
        if (name.rfind("wlan", 0) == 0) {
            found = text;
        } else if (name != "usb0" && fallback.empty()) {
            fallback = text;
        }
    }
    freeifaddrs(list);
    return found.empty() ? fallback : found;
}

// Zip archives, stored (the files are small)
class Zip {
public:
    void add(const std::string &name, const std::string &data)
    {
        const uint32_t crc = crc32(data);
        const uint32_t offset = uint32_t(m_out.size());
        // Local header
        put32(0x04034b50); put16(20); put16(0x0800); put16(0); put16(0); put16(0x21);
        put32(crc); put32(uint32_t(data.size())); put32(uint32_t(data.size())); put16(uint16_t(name.size())); put16(0);
        m_out += name;
        m_out += data;
        m_entries.push_back({ name, crc, uint32_t(data.size()), offset });
    }

    std::string finish()
    {
        const uint32_t start = uint32_t(m_out.size());
        for (const Entry &e : m_entries) {
            put32(0x02014b50); put16(20); put16(20); put16(0x0800); put16(0); put16(0); put16(0x21);
            put32(e.crc); put32(e.size); put32(e.size); put16(uint16_t(e.name.size())); put16(0); put16(0); put16(0); put16(0);
            put32(0); put32(e.offset);
            m_out += e.name;
        }
        const uint32_t size = uint32_t(m_out.size()) - start;
        put32(0x06054b50); put16(0); put16(0); put16(uint16_t(m_entries.size())); put16(uint16_t(m_entries.size()));
        put32(size); put32(start); put16(0);
        return m_out;
    }

private:
    struct Entry {
        std::string name;
        uint32_t crc, size, offset;
    };

    static uint32_t crc32(const std::string &data)
    {
        static uint32_t table[256];
        static bool ready = false;
        if (!ready) {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++) {
                    c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                table[i] = c;
            }
            ready = true;
        }
        uint32_t crc = 0xFFFFFFFFu;
        for (unsigned char c : data) {
            crc = table[(crc ^ c) & 0xFF] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    void put16(uint16_t v) { m_out += char(v & 0xFF); m_out += char(v >> 8); }
    void put32(uint32_t v) { put16(uint16_t(v & 0xFFFF)); put16(uint16_t(v >> 16)); }

    std::string m_out;
    std::vector<Entry> m_entries;
};

// "%20" and such, decoded
inline std::string urlDecoded(const std::string &text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 2 < text.size()) {
            out += char(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += text[i] == '+' ? ' ' : text[i];
        }
    }
    return out;
}

class Server {
public:
    struct Response {
        std::string status = "200 OK";
        std::string type = "text/plain; charset=utf-8";
        std::string body;
        std::string filename; // to download it under this name
    };
    // The path asked for (decoded, query apart), and its query ("" if none)
    using Handler = std::function<Response(const std::string &path, const std::string &query)>;

    ~Server() { stop(); }

    // Listens on a port (the first free of a few); returns the page's
    // address, or "" if it couldn't
    std::string start(Handler handler)
    {
        stop();
        m_handler = std::move(handler);
        for (int port : { 8080, 8081, 8082 }) {
            m_fd = socket(AF_INET, SOCK_STREAM, 0);
            const int yes = 1;
            setsockopt(m_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
            sockaddr_in where {};
            where.sin_family = AF_INET;
            where.sin_port = htons(uint16_t(port));
            where.sin_addr.s_addr = htonl(INADDR_ANY);
            if (bind(m_fd, reinterpret_cast<sockaddr *>(&where), sizeof where) == 0 && listen(m_fd, 8) == 0) {
                const std::string host = address();
                return "http://" + (host.empty() ? std::string("<the tablet's address>") : host) + ":" + std::to_string(port);
            }
            close(m_fd);
            m_fd = -1;
        }
        return "";
    }

    void stop()
    {
        if (m_fd != -1) {
            close(m_fd);
            m_fd = -1;
        }
    }

    int fd() const { return m_fd; }

    // A browser's request, answered
    void accept()
    {
        const int client = ::accept(m_fd, nullptr, nullptr);
        if (client < 0) {
            return;
        }
        std::string request;
        char buffer[4096];
        // The request line and headers, waiting a moment at most
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 65536) {
            pollfd wait { client, POLLIN, 0 };
            if (poll(&wait, 1, 3000) <= 0) {
                break;
            }
            const ssize_t got = read(client, buffer, sizeof buffer);
            if (got <= 0) {
                break;
            }
            request.append(buffer, size_t(got));
        }
        Response response;
        const size_t end = request.find("\r\n");
        const std::string line = request.substr(0, end);
        if (line.rfind("GET ", 0) != 0) {
            response = { "405 Method Not Allowed", "text/plain", "Only GET" };
        } else {
            std::string target = line.substr(4, line.find(' ', 4) - 4);
            const size_t question = target.find('?');
            const std::string query = question == std::string::npos ? "" : target.substr(question + 1);
            response = m_handler(urlDecoded(target.substr(0, question)), query);
        }
        std::string head = "HTTP/1.1 " + response.status + "\r\nContent-Type: " + response.type
            + "\r\nContent-Length: " + std::to_string(response.body.size()) + "\r\nConnection: close\r\n";
        if (!response.filename.empty()) {
            head += "Content-Disposition: attachment; filename=\"" + response.filename + "\"\r\n";
        }
        head += "\r\n";
        const std::string all = head + response.body;
        for (size_t sent = 0; sent < all.size();) {
            // (a browser gone mustn't stop the backend with SIGPIPE)
            const ssize_t wrote = send(client, all.data() + sent, all.size() - sent, MSG_NOSIGNAL);
            if (wrote <= 0) {
                break;
            }
            sent += size_t(wrote);
        }
        close(client);
    }

private:
    int m_fd = -1;
    Handler m_handler;
};

} // namespace share
