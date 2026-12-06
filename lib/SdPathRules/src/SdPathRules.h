#pragma once
#include <string>

// Path rules of the SD card browser. T-Boot's own folder /tboot (slot backups)
// is protected: nothing in it may be deleted or moved, nothing moved into it.
// FAT is case-insensitive, so all comparisons ignore case.
namespace sdpath {
std::string normalize(const std::string& p);  // leading "/", no "//", no trailing "/" (except root)
std::string join(const std::string& dir, const std::string& name);
std::string parent(const std::string& p);
std::string baseName(const std::string& p);
bool isProtected(const std::string& p);

enum class Verdict { Ok, Root, Protected, IntoItself, SameFolder };
Verdict checkDelete(const std::string& p);
Verdict checkMove(const std::string& src, const std::string& destDir);
const char* message(Verdict v);
}  // namespace sdpath
