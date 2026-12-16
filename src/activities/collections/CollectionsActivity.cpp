#include "CollectionsActivity.h"

#include <algorithm>
#include <cctype>

#include "SdMan.h"
#include "activities/ActivityManager.h"
#include "LibraryIndex/LibraryIndexFile.h"
#if XPCOL_USE_THEME_MANAGER
#include "ui/ThemeManager.h"
#endif

namespace crosspoint::collections {

namespace {
bool containsCaseInsensitive(const std::string& haystack, const std::string& needle) {
  if (needle.empty()) return true;
  auto it = std::search(
      haystack.begin(), haystack.end(),
      needle.begin(), needle.end(),
      [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
      });
  return it != haystack.end();
}
}  // namespace

CollectionsActivity::CollectionsActivity(ActivityManager& manager)
    : Activity(manager) {}

void CollectionsActivity::onEnter() {
  index_.loadFromSd();
  rebuildVisibleRows();
}

void CollectionsActivity::rebuildVisibleRows() {
  visibleRows_.clear();

  std::vector<CollectionGroup> orderedGroups = index_.groups();
  if (sortReverse_) {
    std::reverse(orderedGroups.begin(), orderedGroups.end());
  }

  // Drill-down mode inside a single selected collection
  if (!activeDrilldownCollection_.empty()) {
    for (auto& g : orderedGroups) {
      if (CollectionsIndex::pathsEqual(g.name, activeDrilldownCollection_)) {
        auto books = g.books;
        if (sortReverse_) std::reverse(books.begin(), books.end());
        for (const auto& b : books) {
          if (!containsCaseInsensitive(b.displayTitle, searchQuery_) &&
              !containsCaseInsensitive(b.displayAuthor, searchQuery_)) {
            continue;
          }
          visibleRows_.push_back(FlatRow{false, g.name, books.size(), b});
        }
        break;
      }
    }
  } else if (groupMode_ == GroupDisplayMode::HeadersOnly) {
    // Behaves like CrossPoint Authors collapsed headers: displays collection headers + counts
    for (const auto& g : orderedGroups) {
      bool groupMatches = containsCaseInsensitive(g.name, searchQuery_);
      size_t matchingBooks = 0;
      for (const auto& b : g.books) {
        if (groupMatches ||
            containsCaseInsensitive(b.displayTitle, searchQuery_) ||
            containsCaseInsensitive(b.displayAuthor, searchQuery_)) {
          matchingBooks++;
        }
      }
      if (!searchQuery_.empty() && matchingBooks == 0) continue;
      visibleRows_.push_back(FlatRow{true, g.name, searchQuery_.empty() ? g.books.size() : matchingBooks, {}});
    }
  } else {
    // GroupDisplayMode::ExpandedUnderHeaders: complete list of books organized by collection headers
    for (const auto& g : orderedGroups) {
      auto books = g.books;
      if (sortReverse_) std::reverse(books.begin(), books.end());

      std::vector<CollectionBookRef> filtered;
      for (const auto& b : books) {
        if (containsCaseInsensitive(g.name, searchQuery_) ||
            containsCaseInsensitive(b.displayTitle, searchQuery_) ||
            containsCaseInsensitive(b.displayAuthor, searchQuery_)) {
          filtered.push_back(b);
        }
      }
      if (filtered.empty()) continue;

      visibleRows_.push_back(FlatRow{true, g.name, filtered.size(), {}});
      for (const auto& b : filtered) {
        visibleRows_.push_back(FlatRow{false, g.name, filtered.size(), b});
      }
    }
  }

  if (cursorIndex_ >= visibleRows_.size()) {
    cursorIndex_ = visibleRows_.empty() ? 0 : visibleRows_.size() - 1;
  }
}

void CollectionsActivity::handleActivateTab(HeaderTab tab) {
  focusedTab_ = tab;
  switch (tab) {
    case HeaderTab::Sort:
      sortReverse_ = !sortReverse_;
      rebuildVisibleRows();
      break;
    case HeaderTab::Group:
      if (!activeDrilldownCollection_.empty()) {
        activeDrilldownCollection_.clear();
      } else {
        groupMode_ = (groupMode_ == GroupDisplayMode::HeadersOnly)
                         ? GroupDisplayMode::ExpandedUnderHeaders
                         : GroupDisplayMode::HeadersOnly;
      }
      cursorIndex_ = 0;
      scrollOffset_ = 0;
      rebuildVisibleRows();
      break;
    case HeaderTab::Search:
      searchKeyboardOpen_ = true;
      activityManager_.openOnScreenKeyboard(
          "Filter Collections",
          searchQuery_,
          [this](const std::string& submitted) {
            searchQuery_ = submitted;
            searchKeyboardOpen_ = false;
            cursorIndex_ = 0;
            scrollOffset_ = 0;
            rebuildVisibleRows();
          });
      break;
  }
}

void CollectionsActivity::handleSelectRow(const FlatRow& row) {
  if (row.isCollectionHeader) {
    if (groupMode_ == GroupDisplayMode::HeadersOnly) {
      activeDrilldownCollection_ = row.collectionName;
      cursorIndex_ = 0;
      scrollOffset_ = 0;
      rebuildVisibleRows();
    }
    return;
  }
  tryOpenBookSafely(row.book);
}

void CollectionsActivity::tryOpenBookSafely(const CollectionBookRef& book) {
  // Layer 2 Integrity Guard: Verify physical file existence on SD card right before opening
  if (!SdMan.exists(book.sdPath.c_str())) {
    showMissingFileModal_ = true;
    missingFilePath_ = book.sdPath;
    return;
  }
  activityManager_.openBookByPath(book.sdPath.c_str());
}

void CollectionsActivity::onButtonEvent(ButtonId button, ButtonAction action) {
  if (action != ButtonAction::ShortPress && action != ButtonAction::LongPress) return;

  if (showMissingFileModal_) {
    if (button == ButtonId::Confirm || button == ButtonId::Back) {
      showMissingFileModal_ = false;
      missingFilePath_.clear();
    }
    return;
  }

  if (button == ButtonId::Back) {
    if (!searchQuery_.empty() && action == ButtonAction::LongPress) {
      searchQuery_.clear();
      rebuildVisibleRows();
      return;
    }
    if (!activeDrilldownCollection_.empty()) {
      activeDrilldownCollection_.clear();
      cursorIndex_ = 0;
      scrollOffset_ = 0;
      rebuildVisibleRows();
      return;
    }
    activityManager_.popActivity();
    return;
  }

  if (focusInTabBar_) {
    if (button == ButtonId::Up) {
      uint8_t idx = (static_cast<uint8_t>(focusedTab_) + 2) % 3;
      focusedTab_ = static_cast<HeaderTab>(idx);
    } else if (button == ButtonId::Down) {
      if (focusedTab_ == HeaderTab::Search && !visibleRows_.empty()) {
        focusInTabBar_ = false;
        cursorIndex_ = 0;
      } else {
        uint8_t idx = (static_cast<uint8_t>(focusedTab_) + 1) % 3;
        focusedTab_ = static_cast<HeaderTab>(idx);
      }
    } else if (button == ButtonId::Confirm) {
      handleActivateTab(focusedTab_);
    }
    return;
  }

  // Main list navigation
  if (button == ButtonId::Up) {
    if (cursorIndex_ > 0) {
      cursorIndex_--;
    } else {
      focusInTabBar_ = true;
    }
  } else if (button == ButtonId::Down) {
    if (cursorIndex_ + 1 < visibleRows_.size()) {
      cursorIndex_++;
    }
  } else if (button == ButtonId::Confirm) {
    if (action == ButtonAction::LongPress) {
      // Quick shortcut: Long-press Confirm cycles Sort / Group tabs
      handleActivateTab(HeaderTab::Sort);
    } else if (cursorIndex_ < visibleRows_.size()) {
      handleSelectRow(visibleRows_[cursorIndex_]);
    }
  }
}

void CollectionsActivity::onRender(DisplayRenderer& display) {
#if XPCOL_USE_THEME_MANAGER
  const auto& theme = ThemeManager::current();
  const int16_t radius = theme.cardCornerRadius > 0 ? theme.cardCornerRadius : LyraExtendedMetrics::kCornerRadius;
  const int16_t margin = theme.outerMargin > 0 ? theme.outerMargin : LyraExtendedMetrics::kOuterMargin;
  const uint16_t fg = theme.foregroundColor;
  const uint16_t bg = theme.backgroundColor;
#else
  const int16_t radius = LyraExtendedMetrics::kCornerRadius;
  const int16_t margin = LyraExtendedMetrics::kOuterMargin;
  const uint16_t fg = 0x0000;
  const uint16_t bg = 0xFFFF;
#endif

  display.fillScreen(bg);
  const int16_t w = display.width();
  const int16_t h = display.height();

  // Title header matching CrossPoint Library formatting
  std::string titleText = activeDrilldownCollection_.empty()
                              ? "Collections"
                              : activeDrilldownCollection_;
  display.drawHeaderBar(titleText.c_str(), margin);

  // 3-Column Tab Bar: [Sort ▲/▼ | Group | Search]
  const int16_t tabY = 28;
  const int16_t tabH = LyraExtendedMetrics::kTabBarHeight;
  const int16_t tabW = (w - margin * 2) / 3;

  const char* sortLabel = sortReverse_ ? "Sort ▼" : "Sort ▲";
  const char* groupLabel = (groupMode_ == GroupDisplayMode::ExpandedUnderHeaders) ? "Group: All" : "Group";
  std::string searchLabel = searchQuery_.empty() ? "Search" : ("Search: " + searchQuery_);

  const char* labels[3] = {sortLabel, groupLabel, searchLabel.c_str()};
  for (uint8_t i = 0; i < 3; ++i) {
    bool isFocused = focusInTabBar_ && (static_cast<uint8_t>(focusedTab_) == i);
    int16_t x = margin + i * tabW;
    if (isFocused) {
      display.fillRoundRect(x, tabY, tabW - 2, tabH, radius, fg);
      display.drawCenteredText(labels[i], x, tabY, tabW - 2, tabH, bg);
    } else {
      display.drawRoundRect(x, tabY, tabW - 2, tabH, radius, fg);
      display.drawCenteredText(labels[i], x, tabY, tabW - 2, tabH, fg);
    }
  }

  // Render rows or empty state
  const int16_t listTop = tabY + tabH + 8;
  const int16_t footerH = (index_.stats().skippedUnindexed > 0) ? 22 : 16;
  const int16_t availH = h - listTop - footerH;
  const size_t rowsPerPage = std::max<size_t>(1, availH / LyraExtendedMetrics::kRowHeight);

  if (cursorIndex_ < scrollOffset_) scrollOffset_ = cursorIndex_;
  if (cursorIndex_ >= scrollOffset_ + rowsPerPage) scrollOffset_ = cursorIndex_ - rowsPerPage + 1;

  if (!index_.stats().fileFound) {
    display.drawWrappedText(
        "No .crosspoint/collections.tsv found on SD card. Export from Calibre to get started.",
        margin, listTop + 16, w - margin * 2, fg);
  } else if (visibleRows_.empty()) {
    display.drawWrappedText(
        "No matching books found. If you copied new EPUBs via USB, run Refresh Library first.",
        margin, listTop + 16, w - margin * 2, fg);
  } else {
    for (size_t i = 0; i < rowsPerPage && (scrollOffset_ + i) < visibleRows_.size(); ++i) {
      const size_t rowIdx = scrollOffset_ + i;
      const auto& row = visibleRows_[rowIdx];
      const bool selected = !focusInTabBar_ && (rowIdx == cursorIndex_);
      const int16_t ry = listTop + static_cast<int16_t>(i) * LyraExtendedMetrics::kRowHeight;

      if (selected) {
        display.fillRoundRect(margin, ry, w - margin * 2, LyraExtendedMetrics::kRowHeight - 2, radius, fg);
      }

      const uint16_t textCol = selected ? bg : fg;
      if (row.isCollectionHeader) {
        std::string hdr = row.collectionName + " (" + std::to_string(row.bookCount) + ")";
        display.drawBoldRowText(hdr.c_str(), margin + 8, ry + 10, textCol);
      } else {
        display.drawBookRow(
            row.book.displayTitle.c_str(),
            row.book.displayAuthor.c_str(),
            margin + (groupMode_ == GroupDisplayMode::ExpandedUnderHeaders ? 14 : 8),
            ry + 4,
            w - margin * 2 - 16,
            textCol);
      }
    }
  }

  // Quiet unindexed notice if collections.tsv lists books not yet in library.idx
  if (index_.stats().skippedUnindexed > 0) {
    std::string note = std::to_string(index_.stats().skippedUnindexed) +
                       " unindexed entry skipped · Refresh Library to sync";
    display.drawFooterCaption(note.c_str(), margin, h - 18, fg);
  }

  // Non-crashing E-Ink modal if user tried opening a file deleted from SD after indexing
  if (showMissingFileModal_) {
    const int16_t mw = w - 24;
    const int16_t mh = 110;
    const int16_t mx = 12;
    const int16_t my = (h - mh) / 2;
    display.fillRoundRect(mx, my, mw, mh, radius, bg);
    display.drawRoundRect(mx, my, mw, mh, radius, fg);
    display.drawBoldRowText("Book Missing on SD Card", mx + 10, my + 12, fg);
    display.drawWrappedText(missingFilePath_.c_str(), mx + 10, my + 34, mw - 20, fg);
    display.drawFooterCaption("Press Confirm or Back to return", mx + 10, my + mh - 20, fg);
  }
}

}  // namespace crosspoint::collections
