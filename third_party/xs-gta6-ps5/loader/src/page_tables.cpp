#include "ol_loader/page_tables.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace ol::loader {

namespace {

namespace bits {
constexpr uint64_t present = 1U << 0U;
constexpr uint64_t writable = 1U << 1U;
constexpr uint64_t forPrograms = 1U << 2U;
constexpr uint64_t largePage = 1U << 7U;
constexpr uint64_t onlyRunnable = uint64_t{1} << 58U; /* only on this console */
constexpr uint64_t notRunnable = uint64_t{1} << 63U;
constexpr uint64_t place = 0x000ffffffffff000;
} // namespace bits

/* A page, as the four levels of tables on the way to it say. */
struct Page {
    uint64_t inAll = ~uint64_t{0}; /* the bits that every level has */
    uint64_t inAny = 0;            /* the bits that at least one has */
    uint64_t physical = 0;         /* of the address that was looked up */
    uint64_t rest = 0;             /* bytes from there to the end of the page */

    [[nodiscard]] bool isReachable(uint64_t wanted, size_t size) const {
        return physical == wanted && rest >= size && (inAny & bits::onlyRunnable) == 0;
    }
    [[nodiscard]] bool isData() const {
        constexpr uint64_t needed = bits::present | bits::writable | bits::forPrograms;
        return (inAll & needed) == needed && (inAny & bits::notRunnable) != 0 && (inAny & bits::onlyRunnable) == 0;
    }
};

/* `readEntry` gets the physical address of an entry, and returns the entry or nothing. */
template <typename ReadEntry> std::optional<Page> findPage(uint64_t table, uint64_t address, ReadEntry readEntry) {
    constexpr uint32_t bitsPerLevel = 9;
    constexpr uint32_t firstLevel = 39;
    constexpr uint32_t lastLevel = 12;
    Page page;
    for (uint32_t level = firstLevel; level >= lastLevel; level -= bitsPerLevel) {
        const uint64_t index = (address >> level) & ((1U << bitsPerLevel) - 1);
        const std::optional<uint64_t> entry = readEntry((table & bits::place) + (index * sizeof(uint64_t)));
        if (!entry || (*entry & bits::present) == 0) {
            return std::nullopt;
        }
        page.inAll &= *entry;
        page.inAny |= *entry;
        if (level == lastLevel || (level != firstLevel && (*entry & bits::largePage) != 0)) {
            const uint64_t size = uint64_t{1} << level;
            page.physical = (*entry & bits::place & ~(size - 1)) | (address % size);
            page.rest = size - (address % size);
            return page;
        }
        table = *entry;
    }
    return std::nullopt;
}

class PageFinder {
  public:
    PageFinder(KernelMemory &memory, const AddressSpaces &spaces) : memory_(memory), spaces_(spaces) {}

    /* How the kernel itself sees physical memory. Its own tables can always be read. */
    [[nodiscard]] std::optional<Page> inKernel(uint64_t physical) const {
        return findPage(spaces_.kernelTable, spaces_.directMap + physical,
                        [this](uint64_t place) { return readEntry(place); });
    }

    [[nodiscard]] std::optional<Page> inProcess(uint64_t address) const {
        return findPage(spaces_.processTable, address, [this](uint64_t place) -> std::optional<uint64_t> {
            const std::optional<Page> table = inKernel(place);
            return table && table->isReachable(place, sizeof(uint64_t)) ? readEntry(place) : std::nullopt;
        });
    }

  private:
    [[nodiscard]] std::optional<uint64_t> readEntry(uint64_t place) const {
        uint64_t entry = 0;
        const std::span<uint8_t> bytes(reinterpret_cast<uint8_t *>(&entry), sizeof entry);
        return memory_.read(spaces_.directMap + place, bytes) ? std::optional(entry) : std::nullopt;
    }

    KernelMemory &memory_;
    AddressSpaces spaces_;
};

} // namespace

PageWrite writeDataPage(KernelMemory &memory, const AddressSpaces &spaces, uint64_t address,
                        std::span<const uint8_t> expected, std::span<const uint8_t> bytes) {
    const PageFinder finder(memory, spaces);
    const std::optional<Page> page = finder.inProcess(address);
    if (!page) {
        return PageWrite::NotThere;
    }
    if (!page->isData()) {
        return PageWrite::NotData;
    }
    std::array<uint8_t, smallPage> room;
    if (bytes.empty() || bytes.size() != expected.size() || bytes.size() > std::min<uint64_t>(page->rest, smallPage)) {
        return PageWrite::NotInOnePage;
    }
    const std::optional<Page> kernelPage = finder.inKernel(page->physical);
    if (!kernelPage || !kernelPage->isReachable(page->physical, bytes.size()) ||
        (kernelPage->inAll & bits::writable) == 0) {
        return PageWrite::NotForKernel;
    }

    const uint64_t place = spaces.directMap + page->physical;
    const std::span<uint8_t> now = std::span(room).first(bytes.size());
    if (!memory.read(place, now) || !std::ranges::equal(now, expected)) {
        return PageWrite::NotExpected;
    }
    const bool isWritten = memory.write(place, bytes) && memory.read(place, now) && std::ranges::equal(now, bytes);
    return isWritten ? PageWrite::Done : PageWrite::Failed;
}

} // namespace ol::loader
