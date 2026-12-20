#include <emscripten/bind.h>

#include <string>

#include "specula/types.hpp"

namespace {

std::string version() { return std::string(specula::version()); }

}  // namespace

EMSCRIPTEN_BINDINGS(specula) { emscripten::function("version", &version); }
