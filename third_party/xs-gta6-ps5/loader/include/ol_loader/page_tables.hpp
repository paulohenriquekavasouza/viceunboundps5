#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

/*
 * Writes the data of a process through its physical memory, for when the debugger may not write. Needs no console, so
 * the tests can run it.
 *
 * Touching a page there that can only be run takes the whole console down, also when it is only read. So the page
 * tables have to say that a page holds data before anything looks at it.
 */

namespace ol::loader {

/* The memory of the kernel. Both return whether it worked. */
class KernelMemory {
  public:
    virtual bool read(uint64_t address, std::span<uint8_t> out) = 0;
    virtual bool write(uint64_t address, std::span<const uint8_t> bytes) = 0;

  protected:
    ~KernelMemory() = default;
};

struct AddressSpaces {
    uint64_t directMap;    /* where the kernel sees physical address 0, and all others after it */
    uint64_t kernelTable;  /* physical address of the first page table of a process that has the kernel's part */
    uint64_t processTable; /* the same for the process to write to */
};

enum class PageWrite : uint8_t {
    Done,
    NotThere,     /* the process has no memory at the address yet */
    NotData,      /* it cannot be written, or it can be run */
    NotInOnePage, /* or empty */
    NotForKernel, /* the kernel cannot reach it */
    NotExpected,  /* it holds something else */
    Failed,
};

inline constexpr size_t smallPage = 0x1000;

/* Writes a part of one page of data that holds `expected` now. */
PageWrite writeDataPage(KernelMemory &memory, const AddressSpaces &spaces, uint64_t address,
                        std::span<const uint8_t> expected, std::span<const uint8_t> bytes);

} // namespace ol::loader
