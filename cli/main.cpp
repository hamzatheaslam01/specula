#include <cstdio>

#include "specula/types.hpp"

int main() {
  const auto v = specula::version();
  std::printf("%.*s\n", static_cast<int>(v.size()), v.data());
  return 0;
}
