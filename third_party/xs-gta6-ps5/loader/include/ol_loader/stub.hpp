#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/* The machine code that the loader puts into the game, between the game's own calls and the core. */

namespace ol::loader {

using MachineCode = std::vector<uint8_t>;

/* Each calls the routine that the game had there, and the core. */
MachineCode frameTrampoline(uint64_t lockAcquire, uint64_t tick);
MachineCode padTrampoline(uint64_t previous, uint64_t corePad);
MachineCode renderTrampoline(uint64_t previous, uint64_t coreRender);
MachineCode imageTrampoline(uint64_t previous, uint64_t coreImage);
MachineCode soundTrampoline(uint64_t previous, uint64_t coreSound);

/* Runs a routine of the menu in the middle of the game's code, with all registers as they were. `replaced` is the code
 * that made room for the jump to here. It runs next, and then the game goes on at `next`. When the routine returns 0,
 * the function of the game returns instead. */
MachineCode codeTrampoline(uint64_t routine, std::span<const uint8_t> replaced, uint64_t next);

/* Short enough for a register, as the game's code cannot be read, not even for a text in it. */
struct SharedMemoryName {
    char text[sizeof(uint64_t)];
};

/* Functions of the console's library, in the game. */
struct SharedMemoryCalls {
    uint64_t open;
    uint64_t map;
    uint64_t close;
};

/*
 * Runs in the game on the frame hook's call. It opens the shared memory of that name and maps it at `place`. Then it
 * stores the address at the start of the memory, where the loader sees it. The game may run this many times before the
 * hook is gone: once something is at that place, mapping fails and changes nothing. It goes on to lockAcquire with the
 * original argument, so the call behaves as before.
 */
MachineCode sharedMemoryStub(const SharedMemoryCalls &calls, const SharedMemoryName &name, uint64_t place,
                             uint32_t size, uint64_t lockAcquire);

} // namespace ol::loader
