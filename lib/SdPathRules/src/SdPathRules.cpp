#include "SdPathRules.h"
#include <cctype>

namespace sdpath {
namespace {
const char* const kProtected = "/tboot";

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// True if `p` equals `dir` or lies below it (both normalized, case ignored).
bool within(const std::string& p, const std::string& dir) {
    const std::string a = lower(p), b = lower(dir);
    if (b == "/") return true;
    return a == b || (a.size() > b.size() && a.compare(0, b.size(), b) == 0 && a[b.size()] == '/');
}
}  // namespace

std::string normalize(const std::string& p) {
    std::string out = "/";
    for (char c : p) {
        if (c == '/' && out.back() == '/') continue;
        out += c;
    }
    if (out.size() > 1 && out.back() == '/') out.pop_back();
    return out;
}

std::string join(const std::string& dir, const std::string& name) { return normalize(dir + "/" + name); }

std::string parent(const std::string& p) {
    const std::string n = normalize(p);
    const size_t slash = n.find_last_of('/');
    return slash == 0 ? "/" : n.substr(0, slash);
}

std::string baseName(const std::string& p) {
    const std::string n = normalize(p);
    return n.substr(n.find_last_of('/') + 1);
}

bool isProtected(const std::string& p) { return within(normalize(p), kProtected); }

Verdict checkDelete(const std::string& p) {
    if (normalize(p) == "/") return Verdict::Root;
    if (isProtected(p)) return Verdict::Protected;
    return Verdict::Ok;
}

Verdict checkMove(const std::string& src, const std::string& destDir) {
    const std::string s = normalize(src), d = normalize(destDir);
    if (s == "/") return Verdict::Root;
    if (isProtected(s) || isProtected(join(d, baseName(s)))) return Verdict::Protected;
    if (within(d, s)) return Verdict::IntoItself;
    if (lower(parent(s)) == lower(d)) return Verdict::SameFolder;
    return Verdict::Ok;
}

const char* message(Verdict v) {
    switch (v) {
    case Verdict::Root: return "Not allowed on the root folder";
    case Verdict::Protected: return "Protected: T-Boot backups";
    case Verdict::IntoItself: return "Cannot move a folder into itself";
    case Verdict::SameFolder: return "Already in this folder";
    default: return "";
    }
}
}  // namespace sdpath
