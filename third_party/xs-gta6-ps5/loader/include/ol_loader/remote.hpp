#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include <sys/types.h>

#include "ol_loader/shared_memory.hpp"

/*
 * System calls that another process makes for the loader, without changing anything in it first. kstuff adds this to
 * the system, which most consoles with newer firmware have loaded.
 */

namespace ol::loader::remote {

/* The console protects memory in pages of this size. */
inline constexpr size_t pageSize = 0x4000;

constexpr size_t wholePages(size_t size) {
    return (size + pageSize - 1) / pageSize * pageSize;
}

/* Whether kstuff is there and can do it for this process. */
bool isAvailable(pid_t process);

/* `protection` as for mprotect. For whole pages, which get a mapping of their own if need be. */
bool protect(pid_t process, uint64_t address, size_t size, int protection);

/* Makes sure that whole pages are there and stay. Those that can be written become the process's own copies. */
bool lock(pid_t process, uint64_t address, size_t size);

/* Lets the process open shared memory, to read and write it. Returns where it has it. */
std::optional<uint64_t> map(pid_t process, const SharedMemory &memory);

} // namespace ol::loader::remote
