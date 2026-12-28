#include "ol_loader/shared_memory.hpp"

#include <cerrno>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol_loader/log.hpp"

namespace ol::loader {

std::optional<SharedMemory> SharedMemory::create(size_t size) {
    constexpr mode_t everybody = 0777; /* the game is another user, and runs code there */
    shm_unlink(name.text);             /* from a loader that was stopped halfway */
    const mode_t before = umask(0);
    const int file = shm_open(name.text, O_CREAT | O_EXCL | O_RDWR, everybody);
    const int openError = errno;
    umask(before);
    if (file < 0) {
        log("alloc: no shared memory, error ", openError);
        return std::nullopt;
    }
    void *start = MAP_FAILED;
    if (ftruncate(file, static_cast<off_t>(size)) == 0) {
        start = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    }
    if (start == MAP_FAILED) {
        log("alloc: no shared memory of ", Hex{size}, " bytes, error ", errno);
        shm_unlink(name.text);
    }
    close(file);
    return start == MAP_FAILED ? std::nullopt : std::optional(SharedMemory({static_cast<uint8_t *>(start), size}));
}

SharedMemory::~SharedMemory() {
    if (!bytes_.empty()) {
        munmap(bytes_.data(), bytes_.size());
        shm_unlink(name.text);
    }
}

void SharedMemory::removeName() {
    shm_unlink(name.text);
}

uint64_t SharedMemory::firstNumber() const {
    return *reinterpret_cast<const volatile uint64_t *>(bytes_.data());
}

} // namespace ol::loader
