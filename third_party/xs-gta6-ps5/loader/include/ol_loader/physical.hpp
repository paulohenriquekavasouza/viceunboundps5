#pragma once

#include "ol_loader/process.hpp"

namespace ol::loader {

/* Writes to data of a process that the debugger may not write to. It has to be there already, see remote::lock. */
bool writePhysical(const Process &process, uint64_t address, Bytes bytes);

} // namespace ol::loader
