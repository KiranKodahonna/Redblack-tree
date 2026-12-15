#include <winsock2.h>
#include <ws2tcpip.h>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include "trees.hpp"

#pragma comment(lib, "ws2_32.lib")

namespace {

std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return "<!DOCTYPE html><html><body><h2>index.html not found</h2></body></html>";
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

void sendResponse(SOCKET client, const std::string& status,
                  const std::string& contentType, const std::string& body) {
    std::ostringstream res;
    res << "HTTP/1.1 " << status << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    std::string str = res.str();
    size_t totalSent = 0;
    while (totalSent < str.size()) {
        int sent = send(client, str.data() + totalSent,
                        static_cast<int>(str.size() - totalSent), 0);
        if (sent <= 0) break;
        totalSent += static_cast<size_t>(sent);
    }
}

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            int hex = 0;
            std::istringstream iss(s.substr(i + 1, 2));
            if (iss >> std::hex >> hex) {
                out.push_back(static_cast<char>(hex));
                i += 2;
                continue;
            }
        } else if (s[i] == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string getQueryParam(const std::string& req, const std::string& key) {
    size_t lineEnd = req.find("\r\n");
    std::string firstLine = (lineEnd != std::string::npos) ? req.substr(0, lineEnd) : req;
    size_t qPos = firstLine.find('?');
    if (qPos == std::string::npos) return "";
    size_t spPos = firstLine.find(' ', qPos);
    std::string query = firstLine.substr(qPos + 1, (spPos == std::string::npos ? firstLine.size() : spPos) - (qPos + 1));

    std::string token = key + "=";
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        std::string pair = query.substr(pos, (amp == std::string::npos ? query.size() : amp) - pos);
        if (pair.rfind(token, 0) == 0) {
            return urlDecode(pair.substr(token.size()));
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return "";
}

} // namespace

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8080);

    if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(server, 10) == SOCKET_ERROR) {
        std::cerr << "Port 8080 unavailable\n";
        return 1;
    }

    std::map<std::string, std::unique_ptr<ITreeVisualizer>> trees;
    trees["rbtree"]    = std::make_unique<RBTreeViz>();
    trees["avl"]       = std::make_unique<AVLTreeViz>();
    trees["interval"]  = std::make_unique<IntervalTreeViz>();
    trees["segment"]   = std::make_unique<SegmentTreeViz>();
    trees["fibonacci"] = std::make_unique<FibonacciTreeViz>();

    std::cout << "Multi-Tree Visualizer running at http://localhost:8080\n";

    while (true) {
        SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        char buffer[4096] = {0};
        int bytes = recv(client, buffer, sizeof(buffer) - 1, 0);
        if (bytes > 0) {
            std::string req(buffer, static_cast<size_t>(bytes));
            std::string type = getQueryParam(req, "type");
            if (trees.find(type) == trees.end()) type = "rbtree";
            ITreeVisualizer* activeTree = trees[type].get();

            if (req.rfind("GET /insert", 0) == 0) {
                activeTree->insertRaw(getQueryParam(req, "val"));
                sendResponse(client, "200 OK", "application/json", activeTree->getFramesJson());
            } else if (req.rfind("GET /delete", 0) == 0) {
                activeTree->deleteRaw(getQueryParam(req, "val"));
                sendResponse(client, "200 OK", "application/json", activeTree->getFramesJson());
            } else if (req.rfind("GET /state", 0) == 0) {
                sendResponse(client, "200 OK", "application/json", activeTree->getFramesJson());
            } else if (req.rfind("GET /reset", 0) == 0) {
                activeTree->clear();
                sendResponse(client, "200 OK", "application/json", "[]");
            } else {
                sendResponse(client, "200 OK", "text/html; charset=UTF-8", readFile("index.html"));
            }
        }
        closesocket(client);
    }

    closesocket(server);
    WSACleanup();
    return 0;
}