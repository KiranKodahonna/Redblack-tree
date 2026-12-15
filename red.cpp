#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "rb_t.hpp"

#pragma comment(lib, "ws2_32.lib")

namespace {

std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return "<!DOCTYPE html><html><body><h2>index.html not found in project folder</h2></body></html>";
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

bool parseIntParam(const std::string& req, const std::string& prefix, int& outVal) {
    size_t pos = req.find(prefix);
    if (pos == std::string::npos) return false;
    std::string raw = req.substr(pos + prefix.size());
    size_t endPos = raw.find_first_of(" &\r\n");
    if (endPos != std::string::npos) {
        raw = raw.substr(0, endPos);
    }
    if (raw.empty()) return false;

    char* endPtr = nullptr;
    long parsed = std::strtol(raw.c_str(), &endPtr, 10);
    if (endPtr == raw.c_str() || *endPtr != '\0') return false;
    outVal = static_cast<int>(parsed);
    return true;
}

} // namespace

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCKET) {
        std::cerr << "Socket creation failed\n";
        WSACleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8080);

    if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(server, 10) == SOCKET_ERROR) {
        std::cerr << "Bind or listen failed on port 8080\n";
        closesocket(server);
        WSACleanup();
        return 1;
    }

    RBTree tree;
    std::cout << "Visualizer server running at http://localhost:8080\n";
    std::cout << "Press Ctrl+C in terminal to stop.\n";

    while (true) {
        SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        char buffer[4096] = {0};
        int bytes = recv(client, buffer, sizeof(buffer) - 1, 0);
        if (bytes > 0) {
            std::string req(buffer, static_cast<size_t>(bytes));
            int val = 0;

            if (req.rfind("GET /insert", 0) == 0) {
                if (parseIntParam(req, "/insert?val=", val)) {
                    tree.insert(val);
                    sendResponse(client, "200 OK", "application/json", tree.framesToJson());
                } else {
                    sendResponse(client, "400 Bad Request", "application/json",
                                 "{\"error\":\"Invalid val parameter\"}");
                }
            } else if (req.rfind("GET /search", 0) == 0) {
                if (parseIntParam(req, "/search?val=", val)) {
                    tree.search(val);
                    sendResponse(client, "200 OK", "application/json", tree.framesToJson());
                } else {
                    sendResponse(client, "400 Bad Request", "application/json",
                                 "{\"error\":\"Invalid val parameter\"}");
                }
            } else if (req.rfind("GET /delete", 0) == 0) {
                if (parseIntParam(req, "/delete?val=", val)) {
                    tree.erase(val);
                    sendResponse(client, "200 OK", "application/json", tree.framesToJson());
                } else {
                    sendResponse(client, "400 Bad Request", "application/json",
                                 "{\"error\":\"Invalid val parameter\"}");
                }
            } else if (req.rfind("GET /reset", 0) == 0) {
                tree.clear();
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