#include <cstdio>
#include <cstring>
#include <string>

#include "eds/version.hpp"

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  if (ok) {
    std::printf("PASS  %s\n", what);
  } else {
    std::printf("FAIL  %s\n", what);
    ++failures;
  }
}

}  // namespace

int main() {
  expect(std::strcmp(eds::version(), eds::kVersion) == 0, "version() matches kVersion");
  expect(std::string(eds::version()).size() > 0, "version() is non-empty");
  std::printf("%s: %d failure(s)\n", failures == 0 ? "OK" : "FAILED", failures);
  return failures == 0 ? 0 : 1;
}
