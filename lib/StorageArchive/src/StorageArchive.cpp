#include "StorageArchive.h"

#include <string.h>

namespace {
const char kMagic[8] = {'T', 'B', 'A', 'R', 'C', 'H', '0', '1'};

void put(std::vector<uint8_t>& v, uint32_t x, int bytes) {
    for (int i = 0; i < bytes; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
}
uint32_t get(const uint8_t* p, int bytes) {
    uint32_t x = 0;
    for (int i = 0; i < bytes; ++i) x |= static_cast<uint32_t>(p[i]) << (8 * i);
    return x;
}
bool below(const std::string& path, const char* dir) {
    const size_t n = strlen(dir);
    return path.compare(0, n, dir) == 0 && (path.size() == n || path[n] == '/');
}
}  // namespace

namespace storagearchive {
std::vector<uint8_t> pack(const std::vector<Entry>& entries, Sha256 sha) {
    size_t size = kHeader;
    for (const auto& e : entries) size += 7 + e.path.size() + e.data.size();
    std::vector<uint8_t> a;
    a.reserve(size);
    a.resize(kHeader, 0);
    for (const auto& e : entries) {
        a.push_back(e.dir ? 1 : 0);
        put(a, e.path.size(), 2);
        put(a, e.data.size(), 4);
        a.insert(a.end(), e.path.begin(), e.path.end());
        a.insert(a.end(), e.data.begin(), e.data.end());
    }
    const uint32_t payload = a.size() - kHeader;
    memcpy(a.data(), kMagic, 8);
    for (int i = 0; i < 4; ++i) a[8 + i] = static_cast<uint8_t>(payload >> (8 * i));
    sha(a.data() + kHeader, payload, a.data() + 12);
    return a;
}

size_t archiveSize(const uint8_t* h, size_t len) {
    if (len < kHeader || memcmp(h, kMagic, 8) != 0) return 0;
    return kHeader + static_cast<size_t>(get(h + 8, 4));
}

bool unpack(const uint8_t* d, size_t len, Sha256 sha, std::vector<Entry>& out) {
    out.clear();
    const size_t size = archiveSize(d, len);
    if (size == 0 || size > len) return false;
    uint8_t digest[32];
    sha(d + kHeader, size - kHeader, digest);
    if (memcmp(digest, d + 12, 32) != 0) return false;
    size_t pos = kHeader;
    while (pos < size) {
        if (size - pos < 7) break;
        const size_t path = get(d + pos + 1, 2), data = get(d + pos + 3, 4);
        if (size - pos - 7 < path || size - pos - 7 - path < data) break;
        Entry e;
        e.dir = d[pos] != 0;
        const uint8_t* p = d + pos + 7;
        e.path.assign(p, p + path);
        e.data.assign(p + path, p + path + data);
        out.push_back(std::move(e));
        pos += 7 + path + data;
    }
    if (pos != size) out.clear();
    return pos == size;
}

int findFreeRun(const std::vector<bool>& used, int from, int to, int count) {
    if (to > static_cast<int>(used.size())) to = used.size();
    int run = 0;
    for (int i = from; i < to; ++i) {
        run = used[i] ? 0 : run + 1;
        if (run == count) return i - count + 1;
    }
    return -1;
}

size_t blocksNeeded(const std::vector<Entry>& entries, size_t blockSize) {
    size_t n = 2;  // root
    for (const auto& e : entries) n += e.dir ? 2 : 1 + e.data.size() / blockSize + (e.data.size() > blockSize ? 1 : 0);
    return n;
}

int restoreRank(const std::string& path) {
    if (below(path, "/system")) return 0;
    if (path.compare(0, 5, "/slot") == 0) return 1;
    if (below(path, "/shared")) return 2;
    return 3;
}
}  // namespace storagearchive
