#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <sys/types.h>

/*
 * The loader's window into the console and a running game: debugger rights, process lookup, memory
 * access through the system debugger, page protection and the functions of system libraries.
 *
 * On newer firmware, the code of a game can be hidden: it can be run, but not read or changed, and the debugger does
 * not write to the game's data either. A process that knows this about itself writes through the physical memory.
 */

#include "ol_loader/remote.hpp"
#include "ol_loader/shared_memory.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

using Bytes = std::span<const uint8_t>;

/* The memory of a value, to write it into a process. */
template <typename T> Bytes bytesOf(const T &value) {
    return {reinterpret_cast<const uint8_t *>(&value), sizeof value};
}

/* A running process. Everything that can fail returns false, nothing or 0 when it does. */
class Process {
  public:
    static constexpr size_t pageSize = 0x1000;

    constexpr Process() = default;
    explicit constexpr Process(pid_t id) : id_(id) {}

    [[nodiscard]] pid_t id() const { return id_; }

    /* Whether it is gone or on its way out. */
    [[nodiscard]] bool isGone() const;

    /* Where its main module is mapped, or 0. */
    [[nodiscard]] uint64_t base() const;

    /* Finds out whether the code of its main module is hidden. */
    void lookAtCode();
    [[nodiscard]] bool hidesCode() const { return hidesCode_; }

    /* It has this memory at `place`. From now on, the loader reads and writes that part directly, not through the
     * system. */
    void share(SharedMemory memory, uint64_t place) {
        shared_ = std::make_shared<SharedMemory>(std::move(memory));
        sharedPlace_ = place;
    }

    bool readBytes(uint64_t address, std::span<uint8_t> out) const;

    /* All the memory it has, or nothing when the console does not tell. Reading an address does not tell whether
     * anything is there: the debugger gives zeros for one without memory. */
    [[nodiscard]] std::vector<MemoryRange> memory() const;

    template <typename T> [[nodiscard]] std::optional<T> read(uint64_t address) const {
        T value = {};
        if (!readBytes(address, {reinterpret_cast<uint8_t *>(&value), sizeof value})) {
            return std::nullopt;
        }
        return value;
    }

    /* 0 when it cannot be read. */
    [[nodiscard]] uint64_t readPointer(uint64_t address) const;

    [[nodiscard]] bool write(uint64_t address, Bytes bytes) const;

    /* Reads the bytes back to see that they arrived. */
    [[nodiscard]] bool writeVerified(uint64_t address, Bytes bytes) const;

    /* Changes a few bytes of the game's code or data, and checks that they arrived. Code pages cannot
     * be written as they are, so their protection is opened for the write if need be. */
    [[nodiscard]] bool patch(uint64_t address, Bytes bytes) const;

    /* Memory from mmap can be written but not run. This allows both. */
    [[nodiscard]] bool makeExecutable(uint64_t address, size_t size) const;

    /* For a process that hides its code: puts another address into its data, also where that is read-only. */
    [[nodiscard]] bool replaceAddress(uint64_t place, uint64_t before, uint64_t after) const;

    /* The same: lets whole pages of new memory be run, but no longer written. */
    [[nodiscard]] bool makeRunnable(uint64_t address, size_t size) const;

    /* A function of the system's own library, or 0. */
    [[nodiscard]] uint64_t systemFunction(const char *name) const;

    /* A function of another library by its name or, if that is not found, by its NID. */
    [[nodiscard]] uint64_t libraryFunction(const char *library, const char *name, const char *nid) const;

  private:
    [[nodiscard]] bool holds(uint64_t address, Bytes bytes) const;
    [[nodiscard]] bool patchOpened(uint64_t address, Bytes bytes) const;
    [[nodiscard]] uint8_t *findShared(uint64_t address, size_t size) const;

    pid_t id_ = 0;
    bool hidesCode_ = false;
    MemoryRange code_; /* what was looked at */
    std::shared_ptr<SharedMemory> shared_;
    uint64_t sharedPlace_ = 0;
};

/* Raises this process to debugger authority for as long as it runs, so that it can access others. */
bool gainDebuggerRights();

struct RunningTitle {
    Process process;
    std::string title;
};

/* A running title whose id is in the list, which ends with nullptr. */
std::optional<RunningTitle> findRunningTitle(const char *const *titleIds);

/* Such as "01.003.001". */
std::optional<std::string> installedVersion(const std::string &title);

} // namespace ol::loader
