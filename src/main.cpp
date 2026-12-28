// ViceUnbound for PS5: removes the altitude ceiling for aircraft in GTA VI 01.003.001 (PPSA01547).
// It changes four numbers in the memory of the running game, never its code or files. Closing the game undoes it.
// Memory access comes from XS-GTA6-PS5 (third_party/xs-gta6-ps5), unmodified.
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>

#include "ol_loader/builds.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/process.hpp"

extern "C" unsigned long kernel_get_vmem_entry(int pid, unsigned long address);  // the SDK has it, but does not declare it

using namespace ol;
using namespace ol::loader;

namespace {

constexpr const char* kVersion = "1.0.0";
constexpr const char* kTitles[] = {"PPSA01547", nullptr};
constexpr const char* kGameVersion = "01.003.001";
constexpr uint64_t kCodeSize = 0x8ecc000;  // differs between game versions

// Read-only numbers of the game. `word` is the eight bytes that hold the number.
struct Change {
    const char* name;
    uint64_t place;  // offset in the image, 8-byte aligned
    uint64_t word;   // the game's own value
    int index;       // which half of the word is the number
    float now, wanted;
};
constexpr Change kChanges[] = {
    // Ceiling of an aircraft flown by the player. The loss of power, the engine cut and the altimeter all use it.
    {"ceiling", 0x9bdb698, 0x442f000030000000ull, 1, 700.f, 100000.f},
    // Height above the ceiling where the engine cuts out.
    {"engine cut", 0x9bda038, 0x44778000432f0000ull, 0, 175.f, 100000.f},
    // Height at which the game removes an aircraft from the world.
    {"removal", 0x9bdc4a0, 0x39f9a93445a8c000ull, 0, 5400.f, 100000.f},
    // Air density from 2,000 m up, which scales the lift.
    {"air", 0x9d26910, 0x000000003f800000ull, 1, 0.f, 1.f},
};
constexpr std::array<float, 6> kAir = {0.f, 800.f, 2000.f, 1.f, 1.f, 0.f};
constexpr uint64_t kAirPlace = 0x9d26900;
constexpr uint64_t kKnownOpen = 0xa0b8410;  // on a page that the XS menu doesn't touch

// The XS menu (XS-GTA6-PS5). It locks this file while it runs, and this slot is the last thing it changes in the game.
constexpr const char* kMenuLock = "/data/xyralscripts/loader.lock";
constexpr uint64_t kMenuSlot = 0xa30cb90;
constexpr uint64_t kMenuSlotRoutine = 0x6d0f2d0;  // the game's own routine in that slot

// An object that only exists once a story is loaded. It keeps track of the map limit.
constexpr uint64_t kBoundsSlot = 0xc25f788;
constexpr uint64_t kBoundsTable = 0xa0b8410;
constexpr uint64_t kPlayerSlot = 0xdbf8000;
struct Bounds {
    uint64_t table;
    uint64_t unused;
    uint64_t lock[4];
    uint64_t flag;
    uint64_t vehicles[2];
    uint32_t state;
    uint32_t since;
    uint64_t times[2];
};
static_assert(sizeof(Bounds) == 0x60 && offsetof(Bounds, state) == 0x48);

constexpr const char* kFolder = "/data/viceunbound";
constexpr const char* kLog = "/data/viceunbound/viceunbound.log";
constexpr const char* kLastLog = "/data/viceunbound/viceunbound.prev.log";
constexpr const char* kLock = "/data/viceunbound/lock";

constexpr uint64_t with(const Change& c, float value) {
    const int shift = c.index * 32;
    return (c.word & ~(uint64_t{0xffffffff} << shift)) | uint64_t{std::bit_cast<uint32_t>(value)} << shift;
}
static_assert(std::ranges::all_of(kChanges, [](const Change& c) { return with(c, c.now) == c.word && c.place % 8 == 0; }));

bool isStoryLoaded(const Process& game, uint64_t base) {
    const uint64_t at = game.readPointer(base + kBoundsSlot);
    if (game.readPointer(base + kPlayerSlot) == 0 || at == 0 || at % 16 != 0) return false;
    const std::optional<Bounds> b = game.read<Bounds>(at);
    return b && b->table == base + kBoundsTable && b->lock[2] == 0x7f && b->lock[3] >> 32 == 1000 && b->state <= 2;
}

bool isThisVersion(const Process& game, uint64_t base) {
    const std::vector<MemoryRange> all = game.memory();
    return installedVersion(kTitles[0]) == kGameVersion &&
           std::ranges::any_of(all, [base](const MemoryRange& r) { return r.start == base && r.end == base + kCodeSize; });
}

// Whether another program holds a lock on a file. Never takes the lock, not even briefly: a menu that starts at that
// moment would think that it is already running, and quit.
std::optional<bool> isLocked(const char* path) {
    const int file = open(path, O_RDONLY);
    if (file < 0) return errno == ENOENT ? std::optional(false) : std::nullopt;
    struct flock lock = {};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    const bool isKnown = fcntl(file, F_GETLK, &lock) == 0;
    close(file);
    return isKnown ? std::optional(lock.l_type != F_UNLCK) : std::nullopt;
}

// Both this and the menu have kstuff make system calls on the first thread of the game. Two at once would mix up their
// results, so this waits until the menu is in the game. After that, the menu makes no more of these calls.
bool isMenuDone(const Process& game, uint64_t base) {
    enum Menu { Unread, Unknown, Absent, Waiting, InPlace };
    constexpr const char* kNames[] = {"", "unknown", "not running", "loading", "loaded"};
    static Menu seen = Unread;
    const std::optional<bool> isRunning = isLocked(kMenuLock);
    const uint64_t routine = game.readPointer(base + kMenuSlot);
    const Menu now = routine != 0 && routine != base + kMenuSlotRoutine ? InPlace
                     : routine == 0 || !isRunning                       ? Unknown
                     : *isRunning                                       ? Waiting
                                                                        : Absent;
    if (now != seen) log("menu: ", kNames[now]);
    seen = now;
    return now == InPlace || now == Absent;
}

// Nothing is written unless every number is either the game's own or already changed.
bool isAsExpected(const Process& game, uint64_t base) {
    auto air = game.read<std::array<float, 6>>(base + kAirPlace);
    if (air && (*air)[5] == 1.f) (*air)[5] = 0.f;
    if (air != kAir) {
        log("check: unexpected air density table");
        return false;
    }
    for (const Change& c : kChanges) {
        const auto word = game.read<uint64_t>(base + c.place);
        if (!word || (*word != c.word && *word != with(c, c.wanted))) {
            log("check: unexpected value for ", c.name, ": ", Hex{word.value_or(0)});
            return false;
        }
    }
    return true;
}

// The kernel's record of the read-only mapping that holds an address.
struct Record {
    uint64_t at;
    struct Rights {
        uint32_t flags;
        uint16_t now, most;
    } rights;
};
constexpr uint64_t kRecordRange = 0x20, kRecordRights = 0x60;
constexpr uint32_t kIsPrivate = 0x4;  // copy on write
constexpr uint32_t kStays = 0x20;     // wired: always in memory

// What to do with a mapping before a number in it is changed.
enum class Opening { Refuse, IsAllowed, Allow };
constexpr Opening decide(const Record::Rights& r) {
    if ((r.flags & kStays) == 0 || (r.now & (PROT_READ | PROT_WRITE | PROT_EXEC)) != PROT_READ || (r.most & PROT_READ) == 0)
        return Opening::Refuse;
    if (r.most & PROT_WRITE) return Opening::IsAllowed;
    return r.flags & kIsPrivate ? Opening::Allow : Opening::Refuse;
}
static_assert(decide({0x61042c, 1, 0x151}) == Opening::Allow);      // the numbers, as seen on a console
static_assert(decide({0x610020, 1, 0x3f3}) == Opening::IsAllowed);  // data that may already be made writable
static_assert(decide({0x610420, 1, 0x153}) == Opening::IsAllowed);  // a page that was changed before
static_assert(decide({0x610020, 1, 0x151}) == Opening::Refuse);     // not private
static_assert(decide({0x61042c, 5, 0x155}) == Opening::Refuse);     // code
static_assert(decide({0x61000c, 1, 0x151}) == Opening::Refuse);     // not wired

std::optional<Record> findRecord(const Process& game, uint64_t place) {
    const std::vector<MemoryRange> all = game.memory();
    const auto mapping = std::ranges::find_if(all, [place](const MemoryRange& r) { return place >= r.start && place < r.end; });
    if (mapping == all.end() || mapping->protection != PROT_READ) return std::nullopt;
    for (int i = 0; i < 5; i++, usleep(20'000)) {  // the records can change while this reads them
        Record record = {.at = kernel_get_vmem_entry(game.id(), place), .rights = {}};
        std::array<uint64_t, 2> ends;
        if (record.at == 0 || kernel_copyout(record.at + kRecordRange, ends.data(), sizeof ends) != 0 ||
            kernel_copyout(record.at + kRecordRights, &record.rights, sizeof record.rights) != 0 || ends[0] != mapping->start ||
            ends[1] != mapping->end)
            continue;
        log("rights: ", Hex{ends[0]}, " to ", Hex{ends[1]}, " has ", Hex{record.rights.now}, " of ", Hex{record.rights.most},
            ", flags ", Hex{record.rights.flags});
        return record;
    }
    return std::nullopt;
}

// mprotect fails on the game's read-only numbers, because the maximum protection of that mapping doesn't include writing.
// This adds it to the kernel's record. The page itself stays read-only until replaceAddress() opens it. A mapping with
// known rights is read first, to make sure that the fields are where this code expects them.
bool allowOpening(const Process& game, uint64_t base, uint64_t place) {
    const std::optional<Record> known = findRecord(game, base + kKnownOpen), record = findRecord(game, place);
    if (!known || !record || decide(known->rights) != Opening::IsAllowed || decide(record->rights) == Opening::Refuse) {
        log("rights: unexpected");
        return false;
    }
    if (decide(record->rights) == Opening::IsAllowed) return true;
    const uint16_t most = record->rights.most | PROT_WRITE;
    Record::Rights after;
    return kernel_copyin(&most, record->at + kRecordRights + offsetof(Record::Rights, most), sizeof most) == 0 &&
           kernel_copyout(record->at + kRecordRights, &after, sizeof after) == 0 && after.flags == record->rights.flags &&
           after.now == record->rights.now && after.most == most;
}

// Stops at the first failure and undoes the changes before it.
bool apply(const Process& game, uint64_t base) {
    for (size_t i = 0; i < std::size(kChanges); i++) {
        const Change& c = kChanges[i];
        if (game.read<uint64_t>(base + c.place) == with(c, c.wanted)) {
            log("apply: ", c.name, " was already changed");
            continue;
        }
        log("apply: ", c.name, " at ", Hex{base + c.place});
        if (allowOpening(game, base, base + c.place) && game.replaceAddress(base + c.place, c.word, with(c, c.wanted))) continue;
        log("apply: ", c.name, " failed");
        while (i-- > 0) {
            const bool isBack = game.replaceAddress(base + kChanges[i].place, with(kChanges[i], kChanges[i].wanted), kChanges[i].word);
            log("apply: ", kChanges[i].name, isBack ? " undone" : " NOT undone");
        }
        return false;
    }
    return true;
}

template <typename Ready> bool waitFor(int seconds, Ready ready) {
    for (int i = 0; i < seconds; i++, sleep(1))
        if (ready()) return true;
    return false;
}

int run() {
    if (!gainDebuggerRights()) {
        log("could not get debugger rights");
        return 1;
    }
    std::optional<RunningTitle> title;
    notify("Waiting for the game.");
    if (!waitFor(600, [&] { return (title = findRunningTitle(kTitles)).has_value(); })) {
        log("the game did not start");
        notify("The game did not start.");
        return 0;
    }
    Process game = title->process;
    uint64_t base = 0;
    // Has to hold for five seconds in a row. Don't shorten that: right after its last change, the menu makes one more call.
    int steady = 0;
    const bool isLoaded = waitFor(900, [&] {
        base = game.base();
        const bool isReady = base && isStoryLoaded(game, base) && isMenuDone(game, base);
        steady = isReady ? steady + 1 : 0;
        return steady == 5 || game.isGone();
    });
    if (!isLoaded || game.isGone()) {
        log("story mode did not start, or the menu did not load; nothing was changed");
        notify("Story mode did not start. Nothing was changed.");
        return 0;
    }
    log("game: pid ", game.id(), ", base ", Hex{base});
    if (!isThisVersion(game, base) || !isAsExpected(game, base)) {
        log("not the supported game; nothing was changed");
        notify("This version of the game is not supported. Nothing was changed.");
        return 1;
    }
    game.lookAtCode();
    if (!game.hidesCode()) {  // only tested with hidden code; the memory access works differently without it
        log("the code of this copy is not hidden; nothing was changed");
        notify("This copy of the game is not supported. Nothing was changed.");
        return 1;
    }
    if (!remote::isAvailable(game.id())) {
        log("kstuff does not answer; nothing was changed");
        notify("kstuff is not loaded. Nothing was changed.");
        return 1;
    }
    if (!apply(game, base)) {
        log("the altitude limit is still there");
        notify("Could not remove the altitude limit. See the log.");
        return 1;
    }
    log("ready");
    notify("Ready: no altitude limit.");
    while (!game.isGone()) sleep(1);  // keeps the lock, so that a second copy knows about this one
    log("game closed");
    return 0;
}

}  // namespace

// What the code from XS-GTA6-PS5 expects its menu to provide.
namespace ol::loader {
namespace detail {
extern "C" int sceKernelSendNotificationRequest(int device, void* request, size_t size, int blocking);

void logLine(const char* line) {
    klog_printf("ViceUnbound: %s\n", line);
    printf("%s\n", line);
    fflush(stdout);
    if (FILE* file = fopen(kLog, "a")) {
        fprintf(file, "%s\n", line);
        fflush(file);
        fsync(fileno(file));  // so that the log survives a crash of the console
        fclose(file);
    }
}

void showNotification(const char* message) {
    static struct {
        char unknown[45];
        char message[3075];
    } request;
    static_assert(sizeof request == 3120);
    snprintf(request.message, sizeof request.message, "ViceUnbound\n%s", message);
    sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}
}  // namespace detail

// The first "key": "value" of a JSON text.
std::optional<std::string> jsonString(std::string_view text, std::string_view key) {
    const size_t name = text.find("\"" + std::string(key) + "\"");
    const size_t colon = name == std::string_view::npos ? name : text.find(':', name);
    const size_t from = colon == std::string_view::npos ? colon : text.find('"', colon);
    const size_t to = from == std::string_view::npos ? from : text.find('"', from + 1);
    if (to == std::string_view::npos) return std::nullopt;
    return std::string(text.substr(from + 1, to - from - 1));
}
}  // namespace ol::loader

int main() {
    signal(SIGPIPE, SIG_IGN);  // the sender may close the connection while this still runs
    mkdir(kFolder, 0777);
    const int file = open(kLock, O_CREAT | O_RDWR, 0666);  // held until this ends, so that only one copy runs
    if (file >= 0 && flock(file, LOCK_EX | LOCK_NB) != 0) {
        notify("Already running.");
        return 0;
    }
    rename(kLog, kLastLog);
    log("ViceUnbound ", kVersion);
    if (isLocked(kLock) != true) {  // if our own lock doesn't show up, the menu's wouldn't either
        log("cannot see file locks; nothing was changed");
        notify("Could not check for other mods. Nothing was changed.");
        return 1;
    }
    return run();
}
