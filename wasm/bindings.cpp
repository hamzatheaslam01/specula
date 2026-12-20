#include <emscripten/bind.h>

#include <string>

#include "specula/session.hpp"
#include "specula/types.hpp"

namespace {

std::string version() { return std::string(specula::version()); }

}  // namespace

EMSCRIPTEN_BINDINGS(specula) {
  using specula::Session;
  emscripten::function("version", &version);
  emscripten::class_<Session>("Session")
      .constructor<>()
      .function("set_option", &Session::set_option)
      .function("load", &Session::load)
      .function("reset", &Session::reset)
      .function("step", &Session::step)
      .function("snapshot", &Session::snapshot)
      .function("history", &Session::history)
      .function("read_memory", &Session::read_memory);
}
