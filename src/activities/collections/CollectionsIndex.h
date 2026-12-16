#pragma once

#include <Arduino.h>
#include <vector>
#include <string>
#include <cstdint>

namespace crosspoint::collections {

static constexpr size_t kLineBufferBytes = 512;
static constexpr const char* kDefaultCollectionsPath = "/.crosspoint/collections.jsonl";
static constexpr bool kCaseInsensitiveFat32 = true;
static constexpr bool kFilterUnindexedAgainstClx = true;

struct CollectionBookRef {
  uint32_t clxRecordIndex;   // Offset/index inside already-loaded .crosspoint/library.idx (CLX1)
  std::string sdPath;        // Normalized SD card path (/Books/...)
  std::string displayTitle;
  std::string displayAuthor;
  bool indexedInClx;
};

struct CollectionGroup {
  std::string name;
  std::vector<CollectionBookRef> books;
};

struct LoadStats {
  uint16_t validEntries = 0;
  uint16_t skippedUnindexed = 0;
  uint16_t malformedLines = 0;
  bool fileFound = false;
};

class CollectionsIndex {
 public:
  CollectionsIndex() = default;

  /**
   * Streams /.crosspoint/collections.jsonl line-by-line using a fixed 512-byte stack buffer.
   * Performs zero extra SD directory scans by cross-checking paths in-memory
   * against CrossPoint's already-loaded LibraryIndexFile (.crosspoint/library.idx).
   */
  LoadStats loadFromSd();

  const std::vector<CollectionGroup>& groups() const { return groups_; }
  const LoadStats& stats() const { return stats_; }

  static std::string normalizePath(const char* rawPath);
  static bool pathsEqual(const std::string& a, const std::string& b);

 private:
  std::vector<CollectionGroup> groups_;
  LoadStats stats_;

  CollectionGroup& findOrCreateGroup(const std::string& name);
};

}  // namespace crosspoint::collections
