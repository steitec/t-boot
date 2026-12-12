#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

// One checked block of bytes with all files of a file system.
//   header   magic (8), payload length (4), SHA-256 of the payload (32), zero (4)
//   payload  per entry: folder flag (1), path length (2), data length (4), path, data
namespace storagearchive {
struct Entry {
    std::string path;
    bool dir = false;
    std::vector<uint8_t> data;
};

using Sha256 = void (*)(const uint8_t* data, size_t len, uint8_t out[32]);

constexpr size_t kHeader = 48;

std::vector<uint8_t> pack(const std::vector<Entry>& entries, Sha256 sha);
// Size of the whole archive whose header starts here, 0 if it is none (checks the header only).
size_t archiveSize(const uint8_t* header, size_t len);
// false if the archive is incomplete or damaged; `out` is then empty.
bool unpack(const uint8_t* data, size_t len, Sha256 sha, std::vector<Entry>& out);

// First run of `count` unused blocks within [from, to), -1 if there is none.
int findFreeRun(const std::vector<bool>& used, int from, int to, int count);
// Blocks the entries need on a LittleFS with this block size (estimate on the safe side).
size_t blocksNeeded(const std::vector<Entry>& entries, size_t blockSize);
// Order for restoring when not everything fits: /system, the slots, /shared, the rest.
int restoreRank(const std::string& path);
}  // namespace storagearchive
