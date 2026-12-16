#pragma once

#include "activities/Activity.h"
#include "CollectionsIndex.h"
#include <string>
#include <vector>

// Set to 0 ONLY if a future CrossPoint refactor removes ThemeManager::current(),
// in which case LyraExtendedMetrics below is used automatically.
#define XPCOL_USE_THEME_MANAGER 1

namespace crosspoint::collections {

struct LyraExtendedMetrics {
  static constexpr int16_t kOuterMargin = 12;
  static constexpr int16_t kTabBarHeight = 32;
  static constexpr int16_t kCornerRadius = 8;
  static constexpr int16_t kRowHeight = 38;
  static constexpr int16_t kHeaderFontSize = 16;
  static constexpr int16_t kMetaFontSize = 12;
};

/**
 * Mirrors CrossPoint's Library list layout while replacing [Recent, Title, Author]
 * with [Sort ▲/▼, Group, Search]:
 *  - Sort ▲/▼ : Toggles ascending / reverse sort order.
 *  - Group    : Toggles between Collection Headers only (drill-down on select)
 *               and Complete Book List organized under collection headers
 *               (matching CrossPoint's Authors tab group toggle).
 *  - Search   : Inline search filter right in the 3rd tab slot (no separate icon).
 */
class CollectionsActivity : public Activity {
 public:
  explicit CollectionsActivity(ActivityManager& manager);
  ~CollectionsActivity() override = default;

  void onEnter() override;
  void onRender(DisplayRenderer& display) override;
  void onButtonEvent(ButtonId button, ButtonAction action) override;

 private:
  enum class HeaderTab : uint8_t {
    Sort = 0,
    Group = 1,
    Search = 2,
  };

  enum class GroupDisplayMode : uint8_t {
    HeadersOnly = 0,     // Shows collection headers; selecting one opens its books
    ExpandedUnderHeaders // Complete list of books organized under collection headers
  };

  struct FlatRow {
    bool isCollectionHeader = false;
    std::string collectionName;
    size_t bookCount = 0;
    CollectionBookRef book;
  };

  CollectionsIndex index_;
  HeaderTab focusedTab_ = HeaderTab::Group;
  bool focusInTabBar_ = false;
  bool sortReverse_ = false;
  GroupDisplayMode groupMode_ = GroupDisplayMode::HeadersOnly;
  std::string activeDrilldownCollection_;
  std::string searchQuery_;
  bool searchKeyboardOpen_ = false;

  // Non-crashing missing-file modal state (triggered by SdMan.exists() guard)
  bool showMissingFileModal_ = false;
  std::string missingFilePath_;

  std::vector<FlatRow> visibleRows_;
  size_t cursorIndex_ = 0;
  size_t scrollOffset_ = 0;

  void rebuildVisibleRows();
  void handleActivateTab(HeaderTab tab);
  void handleSelectRow(const FlatRow& row);
  void tryOpenBookSafely(const CollectionBookRef& book);
};

}  // namespace crosspoint::collections
