#pragma once

#include <regex.h>
#include <string>

class posix_regex {
public:
  explicit posix_regex(const std::string& pattern, bool ignore_case = false) {
    int flags = REG_EXTENDED | // grep -E syntax
                REG_NOSUB;     //  boolean match only(faster, less RAM);
    if (ignore_case) flags |= REG_ICASE;

    int rc = regcomp(&re_, pattern.c_str(), flags);
    valid_ = (rc == 0);
  }

  ~posix_regex() {
    if (valid_) regfree(&re_);
  }

  // Non-copyable, movable
  posix_regex(const posix_regex&)            = delete;
  posix_regex& operator=(const posix_regex&) = delete;
  posix_regex(posix_regex&& other) noexcept : re_(other.re_), valid_(other.valid_) {
    other.valid_ = false;
  }

  [[nodiscard]] bool ok() const noexcept { return valid_; }

  // Note: regexec requires a null-terminated const char* (std::string::c_str())
  [[nodiscard]] bool match(const std::string& text) const noexcept {
    return valid_ && (regexec(&re_, text.c_str(), 0, nullptr, 0) == 0);
  }

private:
  regex_t re_{};
  bool    valid_ = false;
};
