#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "ol_loader/stub.hpp"

namespace ol::loader {

/*
 * Memory of the loader that the game can open too. The console counts it as the loader's, so it does not use up the
 * few megabytes that the game leaves free. It is empty at first, and stays for as long as one of the two has it.
 */
class SharedMemory {
  public:
    static constexpr SharedMemoryName name = {"/ol_mem"};

    static std::optional<SharedMemory> create(size_t size);

    SharedMemory(SharedMemory &&other) noexcept : bytes_(std::exchange(other.bytes_, {})) {}
    SharedMemory(const SharedMemory &) = delete;
    SharedMemory &operator=(const SharedMemory &) = delete;
    SharedMemory &operator=(SharedMemory &&) = delete;
    ~SharedMemory();

    [[nodiscard]] std::span<uint8_t> bytes() const { return bytes_; }

    /* Nobody else can open it from now on. */
    static void removeName();

    /* The number at its start. The game may change it at any time. */
    [[nodiscard]] uint64_t firstNumber() const;

  private:
    explicit SharedMemory(std::span<uint8_t> bytes) : bytes_(bytes) {}

    std::span<uint8_t> bytes_;
};

} // namespace ol::loader
