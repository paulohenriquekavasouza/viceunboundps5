#include "ol_loader/physical.hpp"

#include <algorithm>
#include <array>

#include <unistd.h>

#include <ps5/kernel.h>

#include "ol_loader/log.hpp"
#include "ol_loader/page_tables.hpp"

extern "C" const unsigned long KERNEL_ADDRESS_DMAP_BASE; /* the SDK has it, but does not declare it */

namespace ol::loader {

namespace {

class ConsoleMemory final : public KernelMemory {
  public:
    bool read(uint64_t address, std::span<uint8_t> out) override {
        return kernel_copyout(static_cast<intptr_t>(address), out.data(), out.size()) == 0;
    }
    bool write(uint64_t address, std::span<const uint8_t> bytes) override {
        return kernel_copyin(bytes.data(), static_cast<intptr_t>(address), bytes.size()) == 0;
    }
};

/* The physical address of the first page table of a process. */
std::optional<uint64_t> firstTableOf(ConsoleMemory &memory, pid_t id) {
    struct FirstTable {
        uint64_t forKernel;
        uint64_t physical;
    };
    constexpr uint64_t placeInMap = 0x20;
    const auto readAt = [&memory](uint64_t address, auto &value) {
        return memory.read(address, {reinterpret_cast<uint8_t *>(&value), sizeof value});
    };
    const auto process = static_cast<uint64_t>(kernel_get_proc(id));
    uint64_t space = 0;
    FirstTable table = {};
    if (process == 0 || !readAt(process + KERNEL_OFFSET_PROC_P_VMSPACE, space) || space == 0 ||
        !readAt(space + KERNEL_OFFSET_VMSPACE_VM_PMAP + placeInMap, table) || table.physical == 0) {
        return std::nullopt;
    }
    /* This also tells whether the places above are right for this firmware. */
    return table.forKernel - table.physical == KERNEL_ADDRESS_DMAP_BASE ? std::optional(table.physical) : std::nullopt;
}

/* The kernel's part is the same for all processes, so the loader's own table has it. */
const AddressSpaces *spacesOf(ConsoleMemory &memory, pid_t id) {
    static AddressSpaces spaces;
    static pid_t owner = -1;
    if (owner != id) {
        const std::optional<uint64_t> own = firstTableOf(memory, getpid());
        const std::optional<uint64_t> other = firstTableOf(memory, id);
        if (!own || !other) {
            log("write: the page tables of pid ", id, " are not where they should be");
            return nullptr;
        }
        spaces = {.directMap = KERNEL_ADDRESS_DMAP_BASE, .kernelTable = *own, .processTable = *other};
        owner = id;
    }
    return &spaces;
}

/* The debugger can say that it read something without doing so. Then two different buffers stay different. */
bool readForCertain(const Process &process, uint64_t address, std::span<uint8_t> out) {
    std::array<uint8_t, smallPage> room;
    const std::span<uint8_t> again = std::span(room).first(out.size());
    std::ranges::fill(out, 0xcc);
    std::ranges::fill(again, 0x33);
    return process.readBytes(address, out) && process.readBytes(address, again) && std::ranges::equal(out, again);
}

} // namespace

bool writePhysical(const Process &process, uint64_t address, Bytes bytes) {
    ConsoleMemory memory;
    const AddressSpaces *const spaces = spacesOf(memory, process.id());
    if (!spaces) {
        return false;
    }
    std::array<uint8_t, smallPage> room;
    while (!bytes.empty()) {
        const size_t size = std::min<size_t>(bytes.size(), smallPage - (address % smallPage));
        const std::span<uint8_t> now = std::span(room).first(size);
        const PageWrite result = readForCertain(process, address, now)
                                     ? writeDataPage(memory, *spaces, address, now, bytes.first(size))
                                     : PageWrite::NotThere;
        if (result != PageWrite::Done) {
            log("write: ", size, " bytes at ", Hex{address}, " failed with ", static_cast<int32_t>(result));
            return false;
        }
        address += size;
        bytes = bytes.subspan(size);
    }
    return true;
}

} // namespace ol::loader
