#include <iostream>
#include <string>

#include "eds/version.hpp"

int main(int argc, char** argv) {
  const std::string arg = argc > 1 ? argv[1] : "";
  if (arg == "--version" || arg == "-v") {
    std::cout << "eds " << eds::version() << "\n";
    return 0;
  }
  std::cout << "electrochem-data-studio " << eds::version() << "\n";
  std::cout << "usage: eds [--version]\n";
  return 0;
}
