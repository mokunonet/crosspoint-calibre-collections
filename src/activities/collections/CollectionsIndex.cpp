#include "CollectionsIndex.h"

#include <algorithm>
#include <cctype>
#include <cstring>

// CrossPoint core storage & CLX1 library index headers
#include "SdMan.h"
#include "LibraryIndex/LibraryIndexFile.h"

namespace crosspoint::collections {

std::string CollectionsIndex::normalizePath(const char* rawPath) {
  if (!rawPath) return "/";
  std::string out;
  out.reserve(std::strlen(rawPath) + 2);
  bool prevSlash = false;
  for (const char* p = rawPath; *p != '\0'; ++p) {
    char c = (*p == '\\') ? '/' : *p;
    if (c == '\r' || c == '\n') continue;
    if (c == '/') {
      if (prevSlash) continue;
      prevSlash = true;
    } else {
      prevSlash = false;
    }
    out.push_back(c);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.empty() || out.front() != '/') {
    out.insert(out.begin(), '/');
  }
  return out;
}

bool CollectionsIndex::pathsEqual(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  if (!kCaseInsensitiveFat32) return a == b;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

CollectionGroup& CollectionsIndex::findOrCreateGroup(const std::string& name) {
  for (auto& g : groups_) {
    if (pathsEqual(g.name, name)) {
      return g;
    }
  }
  groups_.push_back(CollectionGroup{name, {}});
  return groups_.back();
}

LoadStats CollectionsIndex::loadFromSd() {
  groups_.clear();
  stats_ = LoadStats{};

  if (!SdMan.exists(kDefaultCollectionsPath)) {
    stats_.fileFound = false;
    return stats_;
  }

  FsFile file = SdMan.open(kDefaultCollectionsPath, O_RDONLY);
  if (!file) {
    stats_.fileFound = false;
    return stats_;
  }
  stats_.fileFound = true;

  // Access the already-loaded CLX1 index in memory (no SD directory walk!)
  auto& clxIndex = LibraryIndexFile::instance();
  clxIndex.ensureLoaded();

  char lineBuf[kLineBufferBytes];
  size_t pos = 0;
  bool overflowLine = false;

  auto processLine = [&](char* buf, size_t len) {
    while (len > 0 && (buf[len - 1] == '\r' || buf[len - 1] == ' ')) {
      buf[--len] = '\0';
    }
    size_t start = 0;
    while (start < len && buf[start] == ' ') ++start;
    if (start >= len || buf[start] == '#') {
      return;  // Empty or header comment row
    }

    char* line = buf + start;
    char* tabPtr = std::strchr(line, '\t');
    if (!tabPtr || tabPtr == line || *(tabPtr + 1) == '\0') {
      stats_.malformedLines++;
      return;
    }

    *tabPtr = '\0';
    std::string colName(line);
    std::string sdPath = normalizePath(tabPtr + 1);

    // Cross-check against in-memory CLX1 library.idx
    LibraryBookRecord clxRec{};
    uint32_t recIdx = 0;
    bool foundInClx = clxIndex.findByPath(sdPath.c_str(), kCaseInsensitiveFat32, clxRec, recIdx);

    if (!foundInClx && kFilterUnindexedAgainstClx) {
      stats_.skippedUnindexed++;
      return;
    }

    CollectionGroup& bucket = findOrCreateGroup(colName);
    // Prevent duplicate row within same collection while allowing overlapping collections globally
    for (const auto& existing : bucket.books) {
      if (pathsEqual(existing.sdPath, sdPath)) return;
    }

    CollectionBookRef ref{};
    ref.clxRecordIndex = recIdx;
    ref.sdPath = sdPath;
    ref.indexedInClx = foundInClx;
    if (foundInClx) {
      ref.displayTitle = clxRec.title.empty() ? clxRec.filenameStem() : clxRec.title;
      ref.displayAuthor = clxRec.author;
    } else {
      size_t slash = sdPath.find_last_of('/');
      ref.displayTitle = (slash != std::string::npos) ? sdPath.substr(slash + 1) : sdPath;
      ref.displayAuthor = "";
    }

    bucket.books.push_back(std::move(ref));
    stats_.validEntries++;
  };

  int ch;
  while ((ch = file.read()) >= 0) {
    if (ch == '\n') {
      if (!overflowLine) {
        lineBuf[pos] = '\0';
        processLine(lineBuf, pos);
      } else {
        stats_.malformedLines++;
      }
      pos = 0;
      overflowLine = false;
    } else {
      if (pos + 1 < kLineBufferBytes) {
        lineBuf[pos++] = static_cast<char>(ch);
      } else {
        overflowLine = true;
      }
    }
  }
  if (pos > 0 && !overflowLine) {
    lineBuf[pos] = '\0';
    processLine(lineBuf, pos);
  } else if (overflowLine) {
    stats_.malformedLines++;
  }

  file.close();

  std::sort(groups_.begin(), groups_.end(), [](const CollectionGroup& a, const CollectionGroup& b) {
    return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });
  for (auto& g : groups_) {
    std::sort(g.books.begin(), g.books.end(), [](const CollectionBookRef& a, const CollectionBookRef& b) {
      return strcasecmp(a.displayTitle.c_str(), b.displayTitle.c_str()) < 0;
    });
  }

  return stats_;
}

}  // namespace crosspoint::collections
