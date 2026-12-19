#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "eds/api.hpp"
#include "eds/version.hpp"

namespace eds {
int runServer(int port, const std::string& webRoot);
}

namespace {

bool isDir(const std::string& p) {
  std::error_code ec;
  return std::filesystem::is_directory(std::filesystem::path(p), ec);
}

std::string resolveWebRoot(const std::string& given, const std::string& argv0) {
  if (!given.empty()) return given;
  if (isDir("web")) return "web";
  std::error_code ec;
  const std::filesystem::path exeDir = std::filesystem::absolute(std::filesystem::path(argv0), ec).parent_path();
  const std::filesystem::path cand = exeDir / ".." / "web";
  if (isDir(cand.string())) return cand.lexically_normal().string();
  const std::filesystem::path cand2 = exeDir / "web";
  if (isDir(cand2.string())) return cand2.lexically_normal().string();
  return "web";
}

}  // namespace

int main(int argc, char** argv) {
  const std::string cmd = argc > 1 ? argv[1] : "";
  if (cmd == "--version" || cmd == "-v") {
    std::cout << "eds " << eds::version() << "\n";
    return 0;
  }
  if (cmd == "serve") {
    int port = 8765;
    std::string web;
    for (int k = 2; k < argc; ++k) {
      const std::string a = argv[k];
      if (a == "--port" && k + 1 < argc) {
        port = std::atoi(argv[++k]);
        if (port <= 0 || port > 65535) {
          std::cerr << "invalid port\n";
          return 2;
        }
      } else if (a == "--web" && k + 1 < argc) {
        web = argv[++k];
      }
    }
    return eds::runServer(port, resolveWebRoot(web, argv[0]));
  }
  std::cout << "electrochem-data-studio " << eds::version() << "\n"
            << "usage:\n"
            << "  eds serve [--port 8765] [--web DIR]   启动本地服务并打开页面\n"
            << "  eds --version\n";
  return 0;
}
