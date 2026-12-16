#pragma once

#include <LibraryIndexFile.h>
#include <cstdint>
#include <string>
#include <vector>

#include "CollectionsIndex.h"
#include "activities/UiTabListActivity.h"
#include "components/OptionPopup.h"

/**
 * Modular Home-Screen Collections Activity for CrossPoint Reader.
 * Inherits FreeInkUI & UITheme styling natively via UiTabListActivity (supporting
 * Lyra Extended, Lyra, RoundedRaff, Classic, and dark mode) while replacing
 * [Recent, Title, Author] with [Sort ▲/▼, Group, Search].
 */
class CollectionsActivity final : public UiTabListActivity {
 public:
  CollectionsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

 protected:
  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;

  int tabCount() const override;
  int activeTab() const override;
  const char* tabLabel(int index) const override;
  freeink::ui::TabIndicator tabIndicator(int index) const override;
  void onTabAction(int index) override;
  void stepTab(int direction) override;

  bool handleCustomInput() override;
  bool handleButtons() override;
  void navigateButtons() override;

  void drawChrome() override {}
  void drawFooter() override;
  const char* headerTitle() const override;
  void render(RenderLock&& lock) override;

 private:
  static constexpr freeink::ui::ActionId ACTION_REBUILD = ACTION_TAB_USER;
  static constexpr freeink::ui::ActionId ACTION_BACK = ACTION_REBUILD + 1;

  struct FlatBookEntry {
    uint16_t groupIdx;
    uint16_t entryIdx;
  };

  library::LibraryIndexFile clxIndex_;
  crosspoint::collections::CollectionsIndex collectionsIndex_;

  int activeTabIndex_ = 0;
  bool sortReverse_ = false;
  // Matches CrossPoint's Authors tab group toggle:
  // true  = displays collection headers only (selecting one drills into / expands that collection)
  // false = displays complete list of books organized under collection section headers
  bool groupsCollapsed_ = true;
  bool drilledFromCollapsed_ = false;

  std::string query_;
  std::string headerTitleBuf_;

  // Rebuilt whenever sortReverse_ or query_ changes:
  std::vector<FlatBookEntry> flatEntries_;
  std::vector<uint16_t> groupStartOffsets_;
  std::vector<uint16_t> visibleGroupIndices_;
  std::vector<uint16_t> visibleGroupCounts_;

  freeink::ui::ListNav expandedNav_;

  // Visible-window row storage (bounded by screen page size, never by library size)
  std::vector<freeink::ui::ListItem> winItems_;
  std::vector<std::string> winTitles_;
  std::vector<std::string> winAuthors_;
  std::vector<std::string> winHeaders_;

  bool lockNextConfirmRelease_ = false;
  bool lockNextBackRelease_ = false;
  OptionPopup optionPopup_;

  int selectedEntry() const;
  bool tabsFocused() const { return ringPos() == 0; }

  bool ensureLibraryAndCollectionsLoaded();
  bool rebuildLibraryIndex();
  void promptRebuildIndex();
  void rebuildViewModel();

  bool resolveEntryDetails(const FlatBookEntry& item, std::string& title, std::string& author,
                           std::string& fullPath, std::string* fileName = nullptr);
  void openBookSafely(const std::string& path, const std::string& title);
  void openSearchKeyboard();
  void toggleSortDirection();
  void toggleGroupMode();
  void expandSingleGroup(int collapsedRowIdx);
  void handleBackAction();
  void swallowHeldReleases();
  void syncAllTabNavs();

  void buildHeader(UiScreen& screen);
  void buildRows(UiScreen& screen);
  void drawPositionReadout() const;

  static void rebuildActionTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void backActionTrampoline(const freeink::ui::ActionEvent& event, void* user);
};
