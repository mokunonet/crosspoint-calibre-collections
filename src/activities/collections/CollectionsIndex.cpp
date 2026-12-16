#include "CollectionsIndex.h"

#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

namespace crosspoint::collections {

namespace {

bool extractJsonStringField(const char* line, const char* keyPattern, std::string& out) {
  const char* keyPos = std::strstr(line, keyPattern);
  if (!keyPos) return false;
  const char* colon = std::strchr(keyPos + std::strlen(keyPattern), ':');
  if (!colon) return false;
  const char* firstQuote = std::strchr(colon + 1, '"');
  if (!firstQuote) return false;
  out.clear();
  for (const char* p = firstQuote + 1; *p != '\0'; ++p) {
    if (*p == '\\' && *(p + 1) != '\0') {
      ++p;
      out.push_back(*p);
    } else if (*p == '"') {
      return !out.empty();
    } else {
      out.push_back(*p);
    }
  }
  return false;
}

int compareCaseInsensitive(const std::string& a, const std::string& b) {
  const size_t minLen = std::min(a.size(), b.size());
  for (size_t i = 0; i < minLen; ++i) {
    const int ca = std::tolower(static_cast<unsigned char>(a[i]));
    const int cb = std::tolower(static_cast<unsigned char>(b[i]));
    if (ca != cb) return ca - cb;
  }
  if (a.size() == b.size()) return 0;
  return a.size() < b.size() ? -1 : 1;
}

}  // namespace

std::string CollectionsIndex::normalizePath(const char* rawPath, const size_t len) {
  if (!rawPath || len == 0) return "/";
  std::string out;
  out.reserve(len + 2);
  bool prevSlash = false;
  for (size_t i = 0; i < len; ++i) {
    char c = (rawPath[i] == '\\') ? '/' : rawPath[i];
    if (c == '\r' || c == '\n') continue;
    if (out.empty() && c == ' ') continue;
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

uint64_t CollectionsIndex::hashNormalizedPath(const std::string& normPath) {
  uint64_t hash = 14695981039346656037ULL;  // FNV-1a 64
  for (unsigned char ch : normPath) {
    unsigned char b = kCaseInsensitiveFat32
                          ? static_cast<unsigned char>(std::tolower(ch))
                          : ch;
    hash ^= b;
    hash *= 1099511628211ULL;
  }
  return hash;
}

bool CollectionsIndex::namesEqual(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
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
    if (namesEqual(g.name, name)) return g;
  }
  groups_.push_back(CollectionGroup{name, {}});
  return groups_.back();
}

LoadStats CollectionsIndex::loadFromSd(library::LibraryIndexFile& clxIndex) {
  groups_.clear();
  stats_ = LoadStats{};

  // Step 1: Build compact (pathHash -> clxOrdinal) lookup table from already-open library.idx
  struct PathOrdinalPair {
    uint64_t hash;
    uint16_t ordinal;
  };
  std::vector<PathOrdinalPair> clxMap;
  const bool wasClxOpen = clxIndex.isOpen();
  if (wasClxOpen) {
    const uint16_t totalBooks = clxIndex.bookCount();
    clxMap.reserve(totalBooks);
    library::ClixRecord rec{};
    std::string bookPath;
    bookPath.reserve(160);
    for (uint16_t ord = 0; ord < totalBooks; ++ord) {
      if (!clxIndex.readRecord(ord, rec) || !clxIndex.readPath(rec, bookPath)) continue;
      const std::string norm = normalizePath(bookPath.data(), bookPath.size());
      clxMap.push_back(PathOrdinalPair{hashNormalizedPath(norm), ord});
    }
    std::sort(clxMap.begin(), clxMap.end(),
              [](const PathOrdinalPair& a, const PathOrdinalPair& b) { return a.hash < b.hash; });
    // Close library.idx before opening collections.tsv so only one SD reader handle is held
    clxIndex.close();
  }

  // Step 2: Locate collections stream on SD card across standard & fallback paths
  // (handles /.crosspoint/collections.tsv, SD root /collections.tsv from Web UI uploads,
  // accidental /.crosspoint/.crosspoint/ nesting, Windows .tsv.txt extensions, and .jsonl)
  static constexpr const char* kCandidatePaths[] = {
      kDefaultCollectionsPath,
      "/.crosspoint/collections.tsv",
      "/collections.tsv",
      "/.crosspoint/.crosspoint/collections.tsv",
      "/.crosspoint/collections.tsv.txt",
      "/collections.tsv.txt",
      "/.crosspoint/collections.jsonl",
      "/collections.jsonl",
      "/.crosspoint/.crosspoint/collections.jsonl",
  };

  HalFile file;
  const char* matchedPath = nullptr;
  for (size_t cIdx = 0; cIdx < sizeof(kCandidatePaths) / sizeof(kCandidatePaths[0]); ++cIdx) {
    const char* candidate = kCandidatePaths[cIdx];
    bool duplicate = false;
    for (size_t prev = 0; prev < cIdx; ++prev) {
      if (std::strcmp(kCandidatePaths[prev], candidate) == 0) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) continue;

    if (Storage.openFileForRead("COL", candidate, file)) {
      if (!file.isDirectory()) {
        matchedPath = candidate;
        break;
      }
      file.close();
    }
  }

  if (!matchedPath) {
    stats_.fileFound = false;
    if (wasClxOpen) clxIndex.open(library::libraryIndexPath());
    return stats_;
  }
  stats_.fileFound = true;
  stats_.resolvedPath = matchedPath;

  char lineBuf[kLineBufferBytes];
  size_t pos = 0;
  bool overflowLine = false;

  auto processLine = [&](char* buf, size_t len) {
    while (len > 0 && (buf[len - 1] == '\r' || buf[len - 1] == ' ')) {
      buf[--len] = '\0';
    }
    size_t start = 0;
    // Strip optional UTF-8 BOM (EF BB BF) saved by Windows Notepad
    if (len >= 3 &&
        static_cast<unsigned char>(buf[0]) == 0xEF &&
        static_cast<unsigned char>(buf[1]) == 0xBB &&
        static_cast<unsigned char>(buf[2]) == 0xBF) {
      start = 3;
    }
    while (start < len && buf[start] == ' ') ++start;
    if (start >= len || buf[start] == '#') return;

    const char* line = buf + start;
    std::string colName;
    std::string sdPath;

    if (line[0] == '{') {
      if (!extractJsonStringField(line, "\"c\"", colName) ||
          !extractJsonStringField(line, "\"p\"", sdPath)) {
        stats_.malformedLines++;
        return;
      }
      sdPath = normalizePath(sdPath.data(), sdPath.size());
    } else {
      const char* tabPtr = std::strchr(line, '\t');
      if (!tabPtr || tabPtr == line || *(tabPtr + 1) == '\0') {
        stats_.malformedLines++;
        return;
      }
      colName.assign(line, static_cast<size_t>(tabPtr - line));
      while (!colName.empty() && colName.back() == ' ') colName.pop_back();
      const char* pathRaw = tabPtr + 1;
      sdPath = normalizePath(pathRaw, std::strlen(pathRaw));
    }

    if (colName.empty() || sdPath.size() <= 1) {
      stats_.malformedLines++;
      return;
    }

    const uint64_t targetHash = hashNormalizedPath(sdPath);
    auto it = std::lower_bound(
        clxMap.begin(), clxMap.end(), targetHash,
        [](const PathOrdinalPair& item, uint64_t h) { return item.hash < h; });
    const bool foundInClx = (it != clxMap.end() && it->hash == targetHash);

    if (!foundInClx && kFilterUnindexedAgainstClx) {
      stats_.skippedUnindexed++;
      return;
    }

    CollectionGroup& bucket = findOrCreateGroup(colName);
    const uint16_t ord = foundInClx ? it->ordinal : 0xFFFF;

    for (const auto& existing : bucket.entries) {
      if (foundInClx && existing.clxOrdinal == ord) return;
      if (!foundInClx && hashNormalizedPath(existing.fallbackPath) == targetHash) return;
    }

    CollectionEntryRef ref{};
    ref.clxOrdinal = ord;
    if (!foundInClx) {
      ref.fallbackPath = std::move(sdPath);
    }
    bucket.entries.push_back(std::move(ref));
    stats_.validEntries++;
  };

  uint8_t readChunk[256];
  int bytesRead = 0;
  while ((bytesRead = file.read(readChunk, sizeof(readChunk))) > 0) {
    for (int i = 0; i < bytesRead; ++i) {
      const char ch = static_cast<char>(readChunk[i]);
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
          lineBuf[pos++] = ch;
        } else {
          overflowLine = true;
        }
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

  // Reopen library.idx for visible-window row rendering
  if (wasClxOpen && !clxIndex.open(library::libraryIndexPath())) {
    LOG_ERR("COL", "cannot reopen library.idx after reading collections");
  }

  // Sort collection groups alphabetically; within each collection, CLX1 ordinals are already in folded-title order!
  std::sort(groups_.begin(), groups_.end(), [](const CollectionGroup& a, const CollectionGroup& b) {
    return compareCaseInsensitive(a.name, b.name) < 0;
  });
  for (auto& g : groups_) {
    std::sort(g.entries.begin(), g.entries.end(),
              [](const CollectionEntryRef& a, const CollectionEntryRef& b) {
                if (a.clxOrdinal != b.clxOrdinal) return a.clxOrdinal < b.clxOrdinal;
                return a.fallbackPath < b.fallbackPath;
              });
  }

  return stats_;
}

}  // namespace crosspoint::collections
