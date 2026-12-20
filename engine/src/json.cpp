#include "specula/json.hpp"

#include <cstdio>

namespace specula {

void JsonWriter::separate() {
  if (need_comma_) out_ += ',';
  need_comma_ = false;
}

void JsonWriter::raw(std::string_view text) {
  separate();
  out_ += text;
  need_comma_ = true;
}

void JsonWriter::open(char bracket) {
  separate();
  out_ += bracket;
}

void JsonWriter::close(char bracket) {
  out_ += bracket;
  need_comma_ = true;
}

void JsonWriter::quote(std::string_view text) {
  out_ += '"';
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out_ += '\\';
      out_ += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char buffer[8];
      std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(c));
      out_ += buffer;
    } else {
      out_ += c;
    }
  }
  out_ += '"';
}

void JsonWriter::key(std::string_view name) {
  separate();
  quote(name);
  out_ += ':';
}

void JsonWriter::string(std::string_view value) {
  separate();
  quote(value);
  need_comma_ = true;
}

void JsonWriter::integer(std::int64_t value) { raw(std::to_string(value)); }

void JsonWriter::number(double value) {
  char buffer[64];
  std::snprintf(buffer, sizeof buffer, "%.6f", value);
  raw(buffer);
}

void JsonWriter::boolean(bool value) { raw(value ? "true" : "false"); }

void JsonWriter::null() { raw("null"); }

void write_metrics(JsonWriter& json, const Metrics& metrics) {
  const auto count = [&json](std::string_view name, std::uint64_t value) {
    json.key(name);
    json.integer(static_cast<std::int64_t>(value));
  };
  const auto ratio = [&json](std::string_view name, std::uint64_t top, std::uint64_t bottom) {
    json.key(name);
    if (bottom == 0) {
      json.null();
    } else {
      json.number(static_cast<double>(top) / static_cast<double>(bottom));
    }
  };
  json.begin_object();
  count("cycles", metrics.cycles);
  count("retired", metrics.retired);
  count("startup_cycles", metrics.startup_cycles);
  count("data_stall_cycles", metrics.data_stall_cycles);
  count("control_flush_cycles", metrics.control_flush_cycles);
  count("branches", metrics.branches);
  count("mispredictions", metrics.mispredictions);
  count("jalr_redirects", metrics.jalr_redirects);
  ratio("cpi", metrics.cycles, metrics.retired);
  ratio("ipc", metrics.retired, metrics.cycles);
  ratio("prediction_accuracy", metrics.branches - metrics.mispredictions, metrics.branches);
  json.end_object();
}

}  // namespace specula
