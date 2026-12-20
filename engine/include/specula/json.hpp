#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include <vector>

#include "specula/assembler.hpp"
#include "specula/pipeline.hpp"

namespace specula {

// A small JSON writer. Call key() before each value inside an object.
class JsonWriter {
 public:
  void begin_object() { open('{'); }
  void end_object() { close('}'); }
  void begin_array() { open('['); }
  void end_array() { close(']'); }
  void key(std::string_view name);
  void string(std::string_view value);
  void integer(std::int64_t value);
  void number(double value);  // 6 decimals
  void boolean(bool value);
  void null();
  const std::string& str() const { return out_; }

 private:
  void separate();
  void raw(std::string_view text);
  void open(char bracket);
  void close(char bracket);
  void quote(std::string_view text);

  std::string out_;
  bool need_comma_ = false;
};

void write_metrics(JsonWriter& json, const Metrics& metrics);  // the fields of section 5.6
// These two add keys to an open object.
void write_listing(JsonWriter& json, const Program& program);  // "listing" and "symbols"
void write_errors(JsonWriter& json, const std::vector<AsmError>& errors);  // "errors"

}  // namespace specula
