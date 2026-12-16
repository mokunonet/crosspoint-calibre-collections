#pragma once

#include <LibraryIndexFile.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace crosspoint::collections {

inline constexpr size_t kLineBufferBytes = 512;
inline constexpr const char* kDefaultCollectionsPath = "/.crosspoint/collections.jsonl";
inline constexpr bool kCaseInsensitiveFat32 = true;
inline constexpr bool kFilterUnindexedAgainstClx = true;
inline constexpr bool kExpectJsonlFormat = true;

struct CollectionEntryRef {
  // 0xFFFF when unindexed (only possible if kFilterUnindexedAgainstClx == false)
  uint16_t clxOrdinal = 0xFFFF;
  // Populated only for unindexed fallback entries so indexed entries use just 2 bytes + empty string
  std::string fallbackPath;
};

struct CollectionGroup {
  std::string name;
  std::vector<CollectionEntryRef> entries;
};

struct LoadStats {
  const char* resolvedPath = nullptr;
  uint16_t validEntries = 0;
  uint16_t skippedUnindexed = 0;
  uint16_t malformedLines = 0;
  bool fileFound = false;
};

class CollectionsIndex {
 public:
  CollectionsIndex() = default;

  /**
   * Cross-checks /.crosspoint/collections.jsonl against CrossPoint's CLX1 library.idx without
   * walking the SD card directory tree. Uses a fixed 512-byte stack buffer
   * and closes/reopens library.idx cleanly so only one SD reader handle is active at once.
   */
  LoadStats loadFromSd(library::LibraryIndexFile& clxIndex);

  const std::vector<CollectionGroup>& groups() const { return groups_; }
  const LoadStats& stats() const { return stats_; }

  static std::string normalizePath(const char* rawPath, size_t len);
  static uint64_t hashNormalizedPath(const std::string& normPath);
  static bool namesEqual(const std::string& a, const std::string& b);

 private:
  std::vector<CollectionGroup> groups_;
  LoadStats stats_;

  CollectionGroup& findOrCreateGroup(const std::string& name);
};

}  // namespace crosspoint::collections
