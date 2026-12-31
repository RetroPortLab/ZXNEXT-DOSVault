#pragma once
// NEXTDOSVAULT: something is wrong with the game's files: back to the menu, saying so.
#include "next_std.h"

namespace encore {
[[noreturn]] inline void throwDataError(const char* what) { next_fail(what); }
}  // namespace encore
