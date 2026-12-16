#include "CollectionsActivity.h"

#include <BoardConfig.h>
#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryText.h>
#include <Logging.h>
#include <Memory.h>
#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/icons/headerIcons.h"
#include "components/icons/listIcons.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int SIDE_PADDING = 12;
constexpr unsigned long LONG_PRESS_MS = 1000;

constexpr int SORT_TAB = 0;
constexpr int GROUP_TAB = 1;
constexpr int SEARCH_TAB = 2;
constexpr int TAB_SLOTS = 3;

int bottomCornerClearance() {
  const auto& board = BoardConfig::ACTIVE;
  return board.bottomCornerRadius != 0 ? board.bottomCornerRadius : board.cornerRadius;
}

}  // namespace

CollectionsActivity::CollectionsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiTabListActivity("Collections", renderer, mappedInput, true) {
  tabPillMaxPad = 16;
}

void CollectionsActivity::onEnter() {
  RenderLock lock(*this);
  UiTabListActivity::onEnter();
  app.on(ACTION_REBUILD, &CollectionsActivity::rebuildActionTrampoline, this);
  app.on(ACTION_BACK, &CollectionsActivity::backActionTrampoline, this);

  if (RECENT_BOOKS.pruneMissing()) RECENT_BOOKS.saveToFile();

  ensureLibraryAndCollectionsLoaded();
  rebuildViewModel();

  // Start focused on the top tab bar ([Back, Toggle, Select, Down]), matching LibraryListActivity
  groupsCollapsed_ = true;
  drilledFromCollapsed_ = false;
  activeNav().selected = 0;
  activeNav().top = 0;
  syncAllTabNavs();

  lockNextConfirmRelease_ = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  requestUpdate(true);
}

void CollectionsActivity::onExit() {
  clxIndex_.close();
  Activity::onExit();
}

bool CollectionsActivity::ensureLibraryAndCollectionsLoaded() {
  const bool readMetadata = SETTINGS.libraryUseMetadata != 0;
  const bool rebuildNeeded = library::isLibraryIndexDirty() ||
                             !clxIndex_.open(library::libraryIndexPath()) ||
                             clxIndex_.header().metadataEnabled != readMetadata;
  if (rebuildNeeded) {
    clxIndex_.close();
    GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
    rebuildLibraryIndex();
    if (!clxIndex_.open(library::libraryIndexPath())) {
      LOG_ERR("COL", "cannot open library.idx");
    }
  }

  collectionsIndex_.loadFromSd(clxIndex_);
  return collectionsIndex_.stats().fileFound;
}

bool CollectionsActivity::rebuildLibraryIndex() {
  library::BuildStats stats;
  return library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0);
}

void CollectionsActivity::promptRebuildIndex() {
  RenderLock lock(*this);
  GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
  clxIndex_.close();
  rebuildLibraryIndex();
  if (!clxIndex_.open(library::libraryIndexPath())) {
    LOG_ERR("COL", "cannot reopen library.idx");
  }
  collectionsIndex_.loadFromSd(clxIndex_);
  rebuildViewModel();
  auto& nav = activeNav();
  const int count = listCount();
  nav.selected = count == 0 ? 0 : std::min(static_cast<int>(nav.selected), count);
  nav.followOnBuild = true;
  syncAllTabNavs();
  requestUpdate(true);
}

void CollectionsActivity::swallowHeldReleases() {
  lockNextConfirmRelease_ = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  lockNextBackRelease_ = mappedInput.isPressed(MappedInputManager::Button::Back);
}

void CollectionsActivity::syncAllTabNavs() {
  const auto cur = activeNav();
  for (auto& tn : tabNavs) {
    tn = cur;
  }
}

int CollectionsActivity::selectedEntry() const {
  if (tabsFocused()) {
    const int top =
        static_cast<int>(tabNavs.empty() ? 0 : tabNavs[static_cast<size_t>(activeTab())].top);
    const int count = listCount();
    if (count <= 0) return 0;
    return std::clamp(top, 0, count - 1);
  }
  const int entry = ringPos() - 1;
  return entry < 0 ? 0 : entry;
}

bool CollectionsActivity::resolveEntryDetails(const FlatBookEntry& item, std::string& title,
                                              std::string& author, std::string& fullPath,
                                              std::string* fileName) {
  title.clear();
  author.clear();
  fullPath.clear();
  if (fileName) fileName->clear();

  const auto& groups = collectionsIndex_.groups();
  if (item.groupIdx >= groups.size()) return false;
  const auto& group = groups[item.groupIdx];
  if (item.entryIdx >= group.entries.size()) return false;
  const auto& ref = group.entries[item.entryIdx];

  if (ref.clxOrdinal != 0xFFFF && clxIndex_.isOpen()) {
    library::ClixRecord record{};
    if (clxIndex_.readRecord(ref.clxOrdinal, record)) {
      clxIndex_.readPath(record, fullPath);
      if (!clxIndex_.readAuthor(record, author)) author.clear();
      if (!clxIndex_.readTitle(record, title) || title.empty()) {
        clxIndex_.readName(record, title);
      }
      if (fileName) clxIndex_.readName(record, *fileName);
    }
  } else {
    fullPath = ref.fallbackPath;
    const size_t slash = fullPath.find_last_of('/');
    title = (slash != std::string::npos) ? fullPath.substr(slash + 1) : fullPath;
    if (fileName) *fileName = title;
  }

  if (title.empty()) title = tr(STR_LIBRARY_UNKNOWN_TITLE);
  return true;
}

void CollectionsActivity::rebuildViewModel() {
  flatEntries_.clear();
  groupStartOffsets_.clear();
  visibleGroupIndices_.clear();
  visibleGroupCounts_.clear();

  headerTitleBuf_ = query_.empty() ? std::string("Collections") : ("“" + query_ + "”");
  const std::string needle = query_.empty() ? std::string() : library::fold(query_);

  const auto& groups = collectionsIndex_.groups();
  const size_t groupTotal = groups.size();

  std::vector<uint16_t> groupOrder;
  groupOrder.reserve(groupTotal);
  for (uint16_t i = 0; i < groupTotal; ++i) groupOrder.push_back(i);
  if (sortReverse_) std::reverse(groupOrder.begin(), groupOrder.end());

  std::string title;
  std::string author;
  std::string path;

  for (const uint16_t gIdx : groupOrder) {
    const auto& group = groups[gIdx];
    const bool groupNameMatches =
        !needle.empty() && library::matchesQuery(library::fold(group.name), needle);

    std::vector<uint16_t> entryOrder;
    entryOrder.reserve(group.entries.size());
    for (uint16_t eIdx = 0; eIdx < group.entries.size(); ++eIdx) entryOrder.push_back(eIdx);
    if (sortReverse_) std::reverse(entryOrder.begin(), entryOrder.end());

    uint16_t matchedInGroup = 0;
    const uint16_t startOffset = static_cast<uint16_t>(flatEntries_.size());

    for (const uint16_t eIdx : entryOrder) {
      const FlatBookEntry candidate{gIdx, eIdx};
      if (!needle.empty() && !groupNameMatches) {
        if (!resolveEntryDetails(candidate, title, author, path)) continue;
        const bool hit = library::matchesQuery(library::fold(title), needle) ||
                         (!author.empty() && library::matchesQuery(library::fold(author), needle));
        if (!hit) continue;
      }
      flatEntries_.push_back(candidate);
      matchedInGroup++;
    }

    if (matchedInGroup > 0) {
      groupStartOffsets_.push_back(startOffset);
      visibleGroupIndices_.push_back(gIdx);
      visibleGroupCounts_.push_back(matchedInGroup);
    }
  }
}

int CollectionsActivity::listCount() const {
  if (groupsCollapsed_) return static_cast<int>(visibleGroupIndices_.size());
  return static_cast<int>(flatEntries_.size());
}

int CollectionsActivity::tabCount() const { return TAB_SLOTS; }

int CollectionsActivity::activeTab() const { return activeTabIndex_; }

const char* CollectionsActivity::tabLabel(const int index) const {
  if (index == SORT_TAB) return "Sort";
  if (index == GROUP_TAB) return "Group";
  return "Search";
}

fui::TabIndicator CollectionsActivity::tabIndicator(const int index) const {
  if (index == SORT_TAB) {
    return sortReverse_ ? fui::TabIndicator::Down : fui::TabIndicator::Up;
  }
  return fui::TabIndicator::None;
}

void CollectionsActivity::stepTab(const int direction) {
  const auto prevTop = activeNav().top;
  activeTabIndex_ = (activeTabIndex_ + (direction > 0 ? 1 : TAB_SLOTS - 1)) % TAB_SLOTS;
  auto& nav = activeNav();
  nav.selected = 0;
  nav.top = prevTop;
  syncAllTabNavs();
  requestUpdate();
}

void CollectionsActivity::onTabAction(const int index) {
  app.clearTapFlash();
  if (index < 0 || index >= TAB_SLOTS) return;
  const auto prevNav = activeNav();
  activeTabIndex_ = index;
  activeNav() = prevNav;
  if (index == SORT_TAB) {
    toggleSortDirection();
  } else if (index == GROUP_TAB) {
    toggleGroupMode();
  } else if (index == SEARCH_TAB) {
    openSearchKeyboard();
  }
}

void CollectionsActivity::toggleSortDirection() {
  const bool wasTabsFocused = tabsFocused();
  sortReverse_ = !sortReverse_;
  rebuildViewModel();
  auto& nav = activeNav();
  nav.top = 0;
  if (wasTabsFocused) {
    nav.selected = 0;
  } else if (nav.selected > listCount()) {
    nav.selected = listCount();
  }
  syncAllTabNavs();
  requestUpdate();
}

void CollectionsActivity::toggleGroupMode() {
  const bool wasTabsFocused = tabsFocused();
  groupsCollapsed_ = !groupsCollapsed_;
  drilledFromCollapsed_ = false;
  auto& nav = activeNav();
  nav.selected = wasTabsFocused ? 0 : (listCount() > 0 ? 1 : 0);
  nav.top = 0;
  nav.followOnBuild = !wasTabsFocused;
  syncAllTabNavs();
  requestUpdate();
}

void CollectionsActivity::expandSingleGroup(const int collapsedRowIdx) {
  if (!groupsCollapsed_ || collapsedRowIdx < 0 ||
      collapsedRowIdx >= static_cast<int>(groupStartOffsets_.size())) {
    return;
  }
  expandedNav_ = activeNav();
  const int bookEntry = groupStartOffsets_[static_cast<size_t>(collapsedRowIdx)];
  groupsCollapsed_ = false;
  drilledFromCollapsed_ = true;
  auto& nav = activeNav();
  nav.selected = bookEntry + 1;
  nav.top = bookEntry;
  nav.followOnBuild = true;
  syncAllTabNavs();
  requestUpdate();
}

void CollectionsActivity::openSearchKeyboard() {
  app.clearTapFlash();
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, tr(STR_LIBRARY_SEARCH), query_, 48, InputType::Text);
  if (!keyboard) {
    LOG_ERR("COL", "OOM: search keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    swallowHeldReleases();
    if (result.isCancelled) return;
    query_ = std::get<KeyboardResult>(result.data).text;
    rebuildViewModel();
    auto& nav = activeNav();
    nav.selected = (query_.empty() || listCount() == 0) ? 0 : 1;
    nav.top = 0;
    syncAllTabNavs();
    requestUpdate();
  });
}

void CollectionsActivity::openBookSafely(const std::string& path, const std::string& title) {
  // Layer 2 Crash Guard: Verify physical file existence on SD card right before launching Reader
  if (path.empty() || !Storage.exists(path.c_str())) {
    const char* OPTIONS[] = {tr(STR_BACK), tr(STR_LIBRARY_REBUILD)};
    const std::string body =
        (title.empty() ? std::string("Missing file: ") : (title + "\n")) + path;
    app.clearTapFlash();
    optionPopup_.showMessage("Book Missing on SD Card", body.c_str(), OPTIONS, 2, 0,
                             [this](const int choice) {
                               swallowHeldReleases();
                               if (choice == 1) promptRebuildIndex();
                             });
    requestUpdate();
    return;
  }

  app.clearTapFlash();
  clxIndex_.close();
  onSelectBook(path);
}

void CollectionsActivity::activateIndex(const int index) {
  if (groupsCollapsed_) {
    expandSingleGroup(index);
    return;
  }
  if (index < 0 || index >= static_cast<int>(flatEntries_.size())) return;
  std::string title;
  std::string author;
  std::string path;
  if (!resolveEntryDetails(flatEntries_[static_cast<size_t>(index)], title, author, path)) return;
  openBookSafely(path, title);
}

void CollectionsActivity::onRowLongPress(const int index) {
  if (!groupsCollapsed_ && visibleGroupIndices_.size() > 0) {
    // Long-pressing a book row in expanded view collapses back to collection headers
    groupsCollapsed_ = true;
    drilledFromCollapsed_ = false;
    uint16_t targetGroupRow = 0;
    for (size_t g = 0; g < groupStartOffsets_.size(); ++g) {
      if (groupStartOffsets_[g] <= index) targetGroupRow = static_cast<uint16_t>(g);
    }
    auto& nav = activeNav();
    nav.reset(targetGroupRow + 1);
    syncAllTabNavs();
    requestUpdate();
    return;
  }
  // Offer manual library.idx rebuild from collection header long-press
  const char* OPTIONS[] = {tr(STR_OPEN), tr(STR_LIBRARY_REBUILD)};
  app.clearTapFlash();
  optionPopup_.show("Collections", OPTIONS, 2, 0, [this, index](const int choice) {
    swallowHeldReleases();
    if (choice == 0) {
      activateIndex(index);
    } else if (choice == 1) {
      promptRebuildIndex();
    }
  });
  requestUpdate();
}

void CollectionsActivity::handleBackAction() {
  auto& nav = activeNav();
  if (!tabsFocused()) {
    if (drilledFromCollapsed_ && !groupsCollapsed_ && !visibleGroupIndices_.empty()) {
      // Step back from drilled-in folder books to collapsed collection folders first
      const int cur = selectedEntry();
      uint16_t targetGroupRow = 0;
      for (size_t g = 0; g < groupStartOffsets_.size(); ++g) {
        if (groupStartOffsets_[g] <= cur) targetGroupRow = static_cast<uint16_t>(g);
      }
      groupsCollapsed_ = true;
      drilledFromCollapsed_ = false;
      nav.reset(targetGroupRow + 1);
      syncAllTabNavs();
      requestUpdate();
      return;
    }
    // Keep the current list and scroll viewport while returning focus to the top tabs
    nav.selected = 0;
    syncAllTabNavs();
    requestUpdate();
    return;
  }

  // Tabs are focused: clear active search, restore collapsed folders, or exit Home
  if (!query_.empty()) {
    query_.clear();
    rebuildViewModel();
    nav.selected = 0;
    nav.top = 0;
    syncAllTabNavs();
    requestUpdate();
  } else if (!groupsCollapsed_ && !visibleGroupIndices_.empty()) {
    groupsCollapsed_ = true;
    drilledFromCollapsed_ = false;
    nav.selected = 0;
    nav.top = 0;
    syncAllTabNavs();
    requestUpdate();
  } else {
    onGoHome(HomeMenuItem::COLLECTIONS);
  }
}

bool CollectionsActivity::handleCustomInput() {
  if (optionPopup_.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (lockNextConfirmRelease_ && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    lockNextConfirmRelease_ = false;
    return true;
  }
  if (lockNextBackRelease_ && mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    lockNextBackRelease_ = false;
    return true;
  }
  return false;
}

bool CollectionsActivity::handleButtons() {
  const int count = listCount();
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, LONG_PRESS_MS)) {
    if (tabsFocused() && count > 0) {
      onTabAction(activeTabIndex_);
    } else if (count > 0) {
      onRowLongPress(selectedEntry());
    } else {
      promptRebuildIndex();
    }
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    handleBackAction();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (tabsFocused()) {
      stepTab(1);
      return true;
    }
    if (count > 0) activateIndex(selectedEntry());
    return true;
  }
  return false;
}

void CollectionsActivity::navigateButtons() {
  const int count = listCount();
  if (mappedInput.wasPressed(MappedInputManager::Button::NavNext) ||
      mappedInput.wasPressed(MappedInputManager::Button::NavPrevious)) {
    navigationStartedOnTabs = tabsFocused();
  }

  buttonNavigator.onNextPress([this, count] {
    if (count <= 0) return;
    if (tabsFocused()) {
      const int topEntry = std::clamp(static_cast<int>(activeNav().top) + 1, 1, count);
      moveRingTo(topEntry);
      syncAllTabNavs();
    } else {
      moveRingTo(ringPos() >= count ? 1 : ringPos() + 1);
      syncAllTabNavs();
    }
  });

  buttonNavigator.onPreviousPress([this, count] {
    if (!navigationStartedOnTabs && count > 0) {
      moveRingTo(ringPos() <= 1 ? count : ringPos() - 1);
      syncAllTabNavs();
    }
  });

  // Select on the tab bar alters the current tab's option (Sort asc/desc, Group mode, or Search).
  // Deferring to release lets continuous hold on the tab strip step across tabs cleanly.
  buttonNavigator.onPreviousRelease([this] {
    if (navigationStartedOnTabs && tabsFocused()) {
      onTabAction(activeTabIndex_);
    }
  });

  buttonNavigator.onNextContinuous([this, count] {
    if (navigationStartedOnTabs) {
      activeNav().selected = 0;
      stepTab(1);
    } else if (count > 0) {
      moveRingTo(ButtonNavigator::nextPageIndex(selectedEntry(), count, activeNav().pageRows()) + 1);
      syncAllTabNavs();
    }
  });

  buttonNavigator.onPreviousContinuous([this, count] {
    if (navigationStartedOnTabs) {
      activeNav().selected = 0;
      stepTab(-1);
    } else if (count > 0) {
      moveRingTo(ButtonNavigator::previousPageIndex(selectedEntry(), count, activeNav().pageRows()) + 1);
      syncAllTabNavs();
    }
  });
}

const char* CollectionsActivity::headerTitle() const { return headerTitleBuf_.c_str(); }

void CollectionsActivity::buildHeader(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& theme = screen.theme();
  fui::HeaderProps header;
  header.title = headerTitle();
  header.titleText = theme.titleText;
  header.titleText.align = theme.headerTitleAlign;
  header.sidePadding = theme.headerSidePadding;
  header.minTouchSize = theme.minTouchSize;
  header.styles = theme.popup;
  if (header.styles.normal.border.kind == fui::PaintKind::None && theme.headerUnderline > 0) {
    header.styles.normal.border = fui::Paint::solid(fui::Color::Black);
    header.styles.normal.borderWidth = theme.headerUnderline;
  }
  header.trailingStyles = fui::plainStyles(fui::Paint::solid(fui::Color::Black));
  header.borderEdges = fui::EdgeBottom;

  GUI.applyHeaderStatus(renderer, header);
  if (mappedInput.hasTouch()) {
    header.leadingIcon = fui::bitmapFromIcon(icon_header_back_32);
    header.leadingAction = ACTION_BACK;
    // Search lives directly in the 3rd tab slot; keep optional touch refresh icon here
    header.trailingIcon = fui::bitmapFromIcon(icon_refresh_cw_32);
    header.trailingAction = ACTION_REBUILD;
  }

  const auto frameRect = screen.frame().screen();
  const fui::Rect band = BaseTheme::headerBand(
      renderer,
      fui::Rect{frameRect.x, static_cast<int16_t>(metrics.topPadding), frameRect.width,
                static_cast<int16_t>(metrics.headerHeight)},
      header);
  fui::header(screen.frame(), band, header);
}

void CollectionsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  constexpr int READOUT_GAP = 4;
  const int16_t readoutReserved =
      static_cast<int16_t>(renderer.getLineHeight(SMALL_FONT_ID) + READOUT_GAP);
  const Rect area = UITheme::getContentArea(renderer);
  const auto bottomInset = static_cast<int16_t>(renderer.getScreenHeight() - area.y - area.height);

  buildHeader(screen);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                  static_cast<int16_t>(bottomInset + metrics.buttonHintsHeight + readoutReserved), 0});
  buildTabBar(screen);

  if (!collectionsIndex_.stats().fileFound) {
    screen.centeredText("No .crosspoint/collections.tsv (or /collections.tsv) found on SD card.");
    return;
  }
  if (listCount() == 0) {
    if (!query_.empty()) {
      screen.centeredText(tr(STR_LIBRARY_NO_RESULTS));
    } else if (collectionsIndex_.stats().skippedUnindexed > 0) {
      screen.centeredText("collections.tsv loaded, but 0 book paths matched Library. Hold Confirm to rebuild.");
    } else {
      screen.centeredText(tr(STR_LIBRARY_EMPTY));
    }
    return;
  }
  buildRows(screen);
}

void CollectionsActivity::buildRows(UiScreen& screen) {
  auto& nav = activeNav();
  const int count = listCount();

  fui::ListProps props;
  props.count = static_cast<uint16_t>(count);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.labelText = screen.theme().bodyText;
  props.labelText.maxLines = 2;
  props.rowGap = std::max<int16_t>(screen.theme().listRowGap, 6);
  props.headerUnderline = false;
  syncTabListViewport(screen, props);

  const size_t cap = static_cast<size_t>(nav.visibleRows > 0 ? nav.visibleRows : 1) + 1;
  if (winTitles_.size() < cap) winTitles_.resize(cap);
  if (winAuthors_.size() < cap) winAuthors_.resize(cap);
  if (!groupsCollapsed_ && winHeaders_.size() < cap) winHeaders_.resize(cap);

  winItems_.clear();
  if (winItems_.capacity() < cap) winItems_.reserve(cap);

  int rows = 0;
  int headers = 0;
  uint16_t prevGroupIdx = 0xFFFF;
  std::string rowPath;
  std::string rowFile;
  rowPath.reserve(160);
  rowFile.reserve(128);

  const auto& groups = collectionsIndex_.groups();
  const int windowStart = static_cast<int>(props.topIndex);

  for (int entry = windowStart; entry < count && rows < static_cast<int>(cap); ++entry) {
    std::string& title = winTitles_[static_cast<size_t>(rows)];
    std::string& author = winAuthors_[static_cast<size_t>(rows)];
    fui::ListItem item;

    if (groupsCollapsed_) {
      const uint16_t gIdx = visibleGroupIndices_[static_cast<size_t>(entry)];
      const uint16_t gCount = visibleGroupCounts_[static_cast<size_t>(entry)];
      char countBuf[24];
      snprintf(countBuf, sizeof(countBuf), "%u %s", static_cast<unsigned>(gCount),
               gCount == 1 ? "book" : "books");
      title = groups[gIdx].name;
      author = countBuf;
      item.label = title.c_str();
      item.subtitle = author.c_str();
    } else {
      const FlatBookEntry& flat = flatEntries_[static_cast<size_t>(entry)];
      if (!resolveEntryDetails(flat, title, author, rowPath, &rowFile)) continue;

      const bool startsGroup =
          (rows == 0 && (entry == 0 || flatEntries_[static_cast<size_t>(entry - 1)].groupIdx != flat.groupIdx)) ||
          (rows > 0 && flat.groupIdx != prevGroupIdx);
      prevGroupIdx = flat.groupIdx;

      if (startsGroup) {
        std::string& heading = winHeaders_[static_cast<size_t>(headers++)];
        heading = groups[flat.groupIdx].name;
        item.sectionHeading = heading.c_str();
      }
      item.label = title.c_str();
      if (!author.empty()) item.subtitle = author.c_str();
      if (!rowFile.empty()) item.icon = listIconFor(UITheme::getFileIcon(rowFile), 32);
    }

    item.actionValue = static_cast<int16_t>(entry);
    winItems_.push_back(item);
    rows++;
  }

  props.items = winItems_.data();
  props.itemsWindowFirst = static_cast<uint16_t>(windowStart);
  props.itemsWindowCount = static_cast<uint16_t>(winItems_.size());
  screen.list(props);
}

void CollectionsActivity::drawPositionReadout() const {
  const int count = listCount();
  if (count <= 0) return;

  char buf[48];
  const char* fmt = groupsCollapsed_ ? tr(STR_LIBRARY_GROUP_POSITION) : tr(STR_LIBRARY_POSITION);
  snprintf(buf, sizeof(buf), fmt, selectedEntry() + 1, count);

  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getTextWidth(SMALL_FONT_ID, buf);
  const Rect area = UITheme::getContentArea(renderer);
  const int right = std::max(renderer.getScreenWidth() - area.x - area.width, bottomCornerClearance());
  const int x = renderer.getScreenWidth() - right - width - SIDE_PADDING;
  const int y = area.y + area.height - metrics.buttonHintsHeight - renderer.getLineHeight(SMALL_FONT_ID);
  renderer.drawText(SMALL_FONT_ID, x, y, buf, true);

  const uint16_t skipped = collectionsIndex_.stats().skippedUnindexed;
  if (skipped > 0) {
    char skipBuf[48];
    snprintf(skipBuf, sizeof(skipBuf), "%u unindexed skipped", static_cast<unsigned>(skipped));
    const int left = std::max(area.x, bottomCornerClearance());
    GUI.drawHelpText(renderer,
                     Rect{left + SIDE_PADDING, y, renderer.getScreenWidth() / 2 - left - SIDE_PADDING,
                          renderer.getLineHeight(SMALL_FONT_ID)},
                     skipBuf);
  }
}

void CollectionsActivity::render(RenderLock&& lock) {
  if (optionPopup_.processRender(renderer, mappedInput)) return;
  UiTabListActivity::render(std::move(lock));
}

void CollectionsActivity::drawFooter() {
  drawPositionReadout();
  const bool backGoesHome = tabsFocused() && groupsCollapsed_ && query_.empty();
  const char* backLabel = backGoesHome ? tr(STR_HOME) : tr(STR_BACK);
  const char* confirmLabel = tabsFocused() ? tr(STR_TOGGLE) : tr(STR_OPEN);
  const char* prevLabel = tabsFocused() ? tr(STR_SELECT) : tr(STR_DIR_UP);
  const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, prevLabel, tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void CollectionsActivity::rebuildActionTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<CollectionsActivity*>(user)->promptRebuildIndex();
}

void CollectionsActivity::backActionTrampoline(const fui::ActionEvent&, void* user) {
  static_cast<CollectionsActivity*>(user)->handleBackAction();
}
