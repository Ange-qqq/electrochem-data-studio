// 本地 HTTP 服务：把 eds_core 的 /api/parse、/api/analyze 和静态前端文件暴露到 127.0.0.1。
// Windows 用 Winsock2；其他平台只给出提示（第一版面向 Windows 演示环境）。
#include <atomic>
#include <cctype>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "eds/api.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
using socket_t = SOCKET;
#define EDS_INVALID_SOCKET INVALID_SOCKET
#define EDS_CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
#define EDS_INVALID_SOCKET (-1)
#define EDS_CLOSE_SOCKET close
#endif

namespace {

std::atomic<bool> g_stop{false};
socket_t g_listen = EDS_INVALID_SOCKET;

void onSignal(int) {
  g_stop = true;
  if (g_listen != EDS_INVALID_SOCKET) {
    EDS_CLOSE_SOCKET(g_listen);
    g_listen = EDS_INVALID_SOCKET;
  }
}

std::string lowerAscii(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return s.substr(a, b - a);
}

const char* reasonOf(int status) {
  switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    default: return "OK";
  }
}

bool sendAll(socket_t s, const char* data, size_t n) {
  size_t sent = 0;
  while (sent < n) {
    const int k = ::send(s, data + sent, static_cast<int>(n - sent), 0);
    if (k <= 0) return false;
    sent += static_cast<size_t>(k);
  }
  return true;
}

struct HttpRequest {
  std::string method;
  std::string target;
  std::string path;
  std::string query;
  std::map<std::string, std::string> headers;
  std::string body;
};

// 读取到 \r\n\r\n 为止，之后按 Content-Length 读 body。超过上限返回 false 并给 status。
bool readRequest(socket_t s, HttpRequest& req, size_t maxHeader, size_t maxBody, int& failStatus) {
  std::string buf;
  char tmp[8192];
  size_t headerEnd = std::string::npos;
  while (buf.size() <= maxHeader) {
    const int k = ::recv(s, tmp, sizeof(tmp), 0);
    if (k <= 0) break;
    buf.append(tmp, static_cast<size_t>(k));
    headerEnd = buf.find("\r\n\r\n");
    if (headerEnd != std::string::npos) break;
  }
  if (headerEnd == std::string::npos) {
    failStatus = 400;
    return false;
  }
  const std::string head = buf.substr(0, headerEnd);
  std::string rest = buf.substr(headerEnd + 4);

  size_t pos = 0;
  auto nextLine = [&]() -> std::string {
    const size_t nl = head.find("\r\n", pos);
    const std::string line = nl == std::string::npos ? head.substr(pos) : head.substr(pos, nl - pos);
    pos = nl == std::string::npos ? head.size() : nl + 2;
    return line;
  };
  const std::string first = nextLine();
  {
    const size_t sp1 = first.find(' ');
    const size_t sp2 = first.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
      failStatus = 400;
      return false;
    }
    req.method = first.substr(0, sp1);
    req.target = first.substr(sp1 + 1, sp2 - sp1 - 1);
  }
  while (pos < head.size()) {
    const std::string line = nextLine();
    if (line.empty()) continue;
    const size_t c = line.find(':');
    if (c == std::string::npos) continue;
    req.headers[lowerAscii(trim(line.substr(0, c)))] = trim(line.substr(c + 1));
  }
  const size_t q = req.target.find('?');
  req.path = q == std::string::npos ? req.target : req.target.substr(0, q);
  req.query = q == std::string::npos ? "" : req.target.substr(q + 1);

  size_t contentLength = 0;
  auto it = req.headers.find("content-length");
  if (it != req.headers.end()) {
    char* endp = nullptr;
    const unsigned long long v = std::strtoull(it->second.c_str(), &endp, 10);
    if (endp == it->second.c_str() || *endp != '\0') {
      failStatus = 400;
      return false;
    }
    contentLength = static_cast<size_t>(v);
  }
  if (contentLength > maxBody) {
    failStatus = 413;
    return false;
  }
  req.body = rest;
  while (req.body.size() < contentLength) {
    const int k = ::recv(s, tmp, sizeof(tmp), 0);
    if (k <= 0) break;
    req.body.append(tmp, static_cast<size_t>(k));
    if (req.body.size() > maxBody) {
      failStatus = 413;
      return false;
    }
  }
  if (contentLength > 0) {
    if (req.body.size() < contentLength) {
      failStatus = 400;
      return false;
    }
    req.body.resize(contentLength);
  }
  return true;
}

eds::Lang langOf(const std::string& query) {
  // 只在 query 里找 lang 参数
  size_t pos = 0;
  while (pos < query.size()) {
    const size_t amp = query.find('&', pos);
    const std::string kv = amp == std::string::npos ? query.substr(pos) : query.substr(pos, amp - pos);
    if (kv.rfind("lang=", 0) == 0) return kv.substr(5) == "en" ? eds::Lang::En : eds::Lang::Zh;
    if (amp == std::string::npos) break;
    pos = amp + 1;
  }
  return eds::Lang::Zh;
}

void sendResponse(socket_t s, int status, const std::string& contentType, const std::string& body,
                  bool headOnly, const std::string& extraHeaders = "") {
  std::string out;
  out += "HTTP/1.1 " + std::to_string(status) + " " + reasonOf(status) + "\r\n";
  out += "Content-Type: " + contentType + "\r\n";
  out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  out += "Cache-Control: no-store\r\n";
  if (!extraHeaders.empty()) out += extraHeaders;
  out += "Connection: close\r\n";
  out += "\r\n";
  if (!headOnly) out += body;
  sendAll(s, out.data(), out.size());
}

std::string errorBody(const eds::ApiResult& r) { return r.json; }

std::string staticErrorBody(const eds::StaticResult& r, eds::Lang lang) {
  const std::string msg = lang == eds::Lang::Zh ? r.errorZh : r.errorEn;
  eds::Json o = eds::Json::object();
  o.set("ok", eds::Json::boolean(false));
  eds::Json e = eds::Json::object();
  e.set("code", eds::Json::str(r.errorCode));
  e.set("zh", eds::Json::str(r.errorZh));
  e.set("en", eds::Json::str(r.errorEn));
  o.set("error", e);
  o.set("message", eds::Json::str(msg));
  return o.dump();
}

void handleConnection(socket_t s, const std::string& webRoot) {
  int failStatus = 0;
  HttpRequest req;
  if (!readRequest(s, req, 64 * 1024, eds::kMaxRequestBytes, failStatus)) {
    eds::ApiResult r = eds::makeError(failStatus, eds::errc::BadJson,
                                      failStatus == 413 ? "请求体超过 32 MB 上限" : "请求格式不正确",
                                      failStatus == 413 ? "The request body exceeds the 32 MB limit" : "Malformed request", eds::Lang::Zh);
    sendResponse(s, failStatus, "application/json; charset=utf-8", errorBody(r), false);
    EDS_CLOSE_SOCKET(s);
    return;
  }
  eds::Lang lang = langOf(req.query);
  const bool isApiParse = (req.method == "POST" && req.path == "/api/parse");
  const bool isApiAnalyze = (req.method == "POST" && req.path == "/api/analyze");
  const bool isApiReport = (req.method == "POST" && req.path == "/api/report");
  const bool isApiBatch = (req.method == "POST" && req.path == "/api/batch");
  const bool isApiPath = (req.path == "/api/parse" || req.path == "/api/analyze" ||
                          req.path == "/api/report" || req.path == "/api/batch");
  if (isApiParse || isApiAnalyze || isApiReport || isApiBatch) {
    if ((req.headers["content-type"]).rfind("application/json", 0) != 0 &&
        !req.headers["content-type"].empty()) {
      eds::ApiResult r = eds::makeError(400, eds::errc::BadJson,
                                        "Content-Type 必须是 application/json",
                                        "Content-Type must be application/json", lang);
      sendResponse(s, 400, "application/json; charset=utf-8", errorBody(r), false);
    } else if (isApiParse || isApiAnalyze) {
      eds::ApiResult r = isApiParse ? eds::handleParse(req.body, lang) : eds::handleAnalyze(req.body, lang);
      const int status = r.ok ? 200 : r.httpStatus;
      sendResponse(s, status, "application/json; charset=utf-8", r.json, false);
    } else {
      eds::ApiFile f = isApiReport ? eds::handleReport(req.body, lang) : eds::handleBatch(req.body, lang);
      if (f.ok) {
        sendResponse(s, 200, f.contentType, f.body, false,
                     "Content-Disposition: attachment; filename=\"" + f.fileName + "\"\r\n");
      } else {
        sendResponse(s, f.httpStatus, "application/json; charset=utf-8", f.json, false);
      }
    }
  } else if (isApiPath && req.method != "POST") {
    eds::ApiResult r = eds::makeError(405, eds::errc::Method, "只支持 POST", "Only POST is supported", lang);
    sendResponse(s, 405, "application/json; charset=utf-8", errorBody(r), req.method == "HEAD");
  } else {
    const eds::StaticResult r = eds::handleStatic(req.method, req.target, webRoot, lang);
    const bool headOnly = req.method == "HEAD";
    if (r.status == 200) {
      sendResponse(s, 200, r.contentType, r.content, headOnly);
    } else if (r.errorCode == eds::errc::Method) {
      sendResponse(s, r.status, "application/json; charset=utf-8", staticErrorBody(r, lang), headOnly);
    } else if (r.status == 404 && req.method == "GET" && req.path != "/api/parse" && req.path != "/api/analyze" &&
               req.path.find('/') == std::string::npos) {
      // 单段路径找不到文件 → 仍按后端错误返回 JSON（前端用 hash 路由，不会触发这条）
      sendResponse(s, r.status, "application/json; charset=utf-8", staticErrorBody(r, lang), headOnly);
    } else {
      sendResponse(s, r.status, "application/json; charset=utf-8", staticErrorBody(r, lang), headOnly);
    }
  }
  std::printf("%s %s -> done\n", req.method.c_str(), req.path.c_str());
  std::fflush(stdout);
  EDS_CLOSE_SOCKET(s);
}

}  // namespace

namespace eds {

int runServer(int port, const std::string& webRoot) {
#ifdef _WIN32
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    std::cerr << "WSAStartup failed\n";
    return 1;
  }
  std::signal(SIGINT, onSignal);
  std::signal(SIGTERM, onSignal);

  socket_t srv = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (srv == EDS_INVALID_SOCKET) {
    std::cerr << "socket() failed\n";
    WSACleanup();
    return 1;
  }
  int yes = 1;
  ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
  sockaddr_in addr;
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<unsigned short>(port));
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    std::cerr << "端口 " << port << " 已被占用或无法绑定；关闭占用该端口的程序，或用 eds serve --port <其他端口>\n";
    EDS_CLOSE_SOCKET(srv);
    WSACleanup();
    return 1;
  }
  if (::listen(srv, 16) != 0) {
    std::cerr << "listen() failed\n";
    EDS_CLOSE_SOCKET(srv);
    WSACleanup();
    return 1;
  }
  g_listen = srv;
  std::cout << "electrochem-data-studio server\n"
            << "  URL : http://127.0.0.1:" << port << "/\n"
            << "  web : " << webRoot << "\n"
            << "  Ctrl+C 停止\n";
  std::cout.flush();

  while (!g_stop) {
    sockaddr_in cli;
    int clilen = sizeof(cli);
    socket_t c = ::accept(srv, reinterpret_cast<sockaddr*>(&cli), &clilen);
    if (c == EDS_INVALID_SOCKET) {
      if (g_stop) break;
      continue;
    }
    std::thread([c, webRoot]() { handleConnection(c, webRoot); }).detach();
  }
  if (g_listen != EDS_INVALID_SOCKET) {
    EDS_CLOSE_SOCKET(g_listen);
    g_listen = EDS_INVALID_SOCKET;
  }
  WSACleanup();
  return 0;
#else
  (void)port;
  (void)webRoot;
  std::cerr << "eds serve: this build only supports Windows Winsock2.\n";
  return 1;
#endif
}

}  // namespace eds
