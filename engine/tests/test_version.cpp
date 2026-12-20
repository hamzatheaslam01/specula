#include <doctest.h>

#include "specula/types.hpp"

TEST_CASE("version is 0.1.0") { CHECK(specula::version() == "0.1.0"); }
