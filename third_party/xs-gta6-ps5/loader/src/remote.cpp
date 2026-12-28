#include "ol_loader/remote.hpp"

#include <array>
#include <cerrno>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol_loader/log.hpp"

namespace ol::loader::remote {

namespace {

/* The numbers of the system calls. */
enum class Call : uint64_t {
    Close = 6,
    GetProcessId = 20,
    Protect = 74,
    Lock = 203,
    Map = 477,
    OpenShared = 482,
};

using Arguments = std::array<uint64_t, 6>;

struct Answer {
    uint64_t value = 0;
    int error = 0;

    [[nodiscard]] bool isGood() const { return error == 0; }
    [[nodiscard]] bool isAddress() const {
        constexpr uint64_t lowest = 0x10000;
        constexpr uint64_t highest = 0x800000000000;
        return isGood() && value >= lowest && value < highest && value % pageSize == 0;
    }
};

/* A system call with a number that no library has a function for. */
Answer systemCall(uint64_t number, uint64_t first = 0, uint64_t second = 0, uint64_t third = 0) {
    register uint64_t fourth __asm__("r10") = 0;
    register uint64_t fifth __asm__("r8") = 0;
    register uint64_t sixth __asm__("r9") = 0;
    uint64_t value = 0;
    bool hasFailed = false;
    __asm__ volatile("syscall"
                     : "=a"(value), "=@ccc"(hasFailed), "+r"(fourth), "+r"(fifth), "+r"(sixth)
                     : "a"(number), "D"(first), "S"(second), "d"(third)
                     : "rcx", "r11", "memory");
    return {.value = value, .error = hasFailed ? static_cast<int>(value) : 0};
}

Answer callIn(pid_t process, Call call, const Arguments &arguments = {}) {
    constexpr uint64_t callInProcess = 0x500000027;
    return systemCall(callInProcess, static_cast<uint32_t>(process), static_cast<uint64_t>(call),
                      reinterpret_cast<uint64_t>(arguments.data()));
}

} // namespace

bool isAvailable(pid_t process) {
    /* The system itself only looks at the lower half, and takes it for getppid, which is never 0. */
    constexpr uint64_t areYouThere = 0xffffffff00000027;
    const Answer presence = systemCall(areYouThere);
    if (!presence.isGood() || presence.value != 0) {
        return false;
    }
    const Answer id = callIn(process, Call::GetProcessId);
    return id.isGood() && id.value == static_cast<uint64_t>(process);
}

bool protect(pid_t process, uint64_t address, size_t size, int protection) {
    const Answer answer =
        callIn(process, Call::Protect, {address, wholePages(size), static_cast<uint64_t>(protection)});
    if (!answer.isGood()) {
        log("remote: could not give ", Hex{address}, " the protection ", protection, ": error ", answer.error);
    }
    return answer.isGood();
}

bool lock(pid_t process, uint64_t address, size_t size) {
    const Answer answer = callIn(process, Call::Lock, {address, wholePages(size)});
    if (!answer.isGood()) {
        log("remote: could not lock ", Hex{size}, " bytes at ", Hex{address}, ": error ", answer.error);
    }
    return answer.isGood();
}

std::optional<uint64_t> map(pid_t process, const SharedMemory &memory) {
    const Answer file =
        callIn(process, Call::OpenShared, {reinterpret_cast<uint64_t>(SharedMemory::name.text), O_RDWR});
    if (!file.isGood()) {
        log("remote: pid ", process, " could not open the shared memory: error ", file.error);
        return std::nullopt;
    }
    const Answer place =
        callIn(process, Call::Map, {0, memory.bytes().size(), PROT_READ | PROT_WRITE, MAP_SHARED, file.value});
    callIn(process, Call::Close, {file.value});
    if (!place.isAddress()) {
        log("remote: pid ", process, " could not map the shared memory: ", Hex{place.value}, ", error ", place.error);
        return std::nullopt;
    }
    return place.value;
}

} // namespace ol::loader::remote
