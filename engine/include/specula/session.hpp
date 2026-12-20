#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace specula {

// The one class used by the WebAssembly binding. Strings in, JSON strings out (PLAN.md section 6.3).
class Session {
 public:
  Session();
  ~Session();
  std::string set_option(const std::string& key, const std::string& value);  // "" or an error message
  std::string load(const std::string& source);                               // LoadResult
  void reset();
  std::string step(std::uint32_t cycles);  // Snapshot
  std::string snapshot() const;            // Snapshot
  std::string history(std::uint32_t last) const;                             // CycleRecord[]
  std::string read_memory(std::uint32_t address, std::uint32_t count) const;  // hex byte pairs

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace specula
