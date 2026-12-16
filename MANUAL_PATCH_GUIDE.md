# Manual Patching Guide for CrossPoint (2.1.0 & Future Updates)

Because **Collections** is built as a **modular `UiTabListActivity`** inside its own folder (`src/activities/collections/`), it leaves `src/activities/library/LibraryListActivity.cpp` **100% untouched** and automatically inherits every CrossPoint UI Theme (`Lyra Extended`, `Lyra`, `RoundedRaff`, `Classic`, dark mode, and custom UI fonts) through `FreeInkUI` and `UITheme`.

---

## 1. Copy the Modular Collections Folder
Copy these four files into `src/activities/collections/` inside the CrossPoint repository:
- `src/activities/collections/CollectionsIndex.h`
- `src/activities/collections/CollectionsIndex.cpp`
- `src/activities/collections/CollectionsActivity.h`
- `src/activities/collections/CollectionsActivity.cpp`

---

## 2. Hook Into `ActivityManager` (`src/activities/ActivityManager.h` & `.cpp`)

### A. `src/activities/ActivityManager.h`
1. Add `COLLECTIONS` right after `LIBRARY` in `enum class HomeMenuItem`:
```cpp
enum class HomeMenuItem { NONE, FILE_BROWSER, LIBRARY, COLLECTIONS, PLUGINS, OPDS_BROWSER, FILE_TRANSFER, SETTINGS_MENU };
```
2. Declare `void goToCollections();` right after `void goToLibrary();`:
```cpp
  void goToLibrary();
  void goToCollections();
```

### B. `src/activities/ActivityManager.cpp`
1. Add `#include "activities/collections/CollectionsActivity.h"` right below `#include "activities/library/LibraryListActivity.h"`.
2. Right below `ActivityManager::goToLibrary()`, add:
```cpp
void ActivityManager::goToCollections() {
  auto activity = makeUniqueNoThrow<CollectionsActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: collections activity");
    return;
  }
  replaceActivity(std::move(activity));
}
```
3. Inside `ActivityManager::goHome(HomeMenuItem initialMenuItem, bool cleanInitialRefresh)`, right below `else if (activityName == "Library")`, add:
```cpp
    } else if (activityName == "Collections") {
      initialMenuItem = HomeMenuItem::COLLECTIONS;
```

---

## 3. Add "Collections" to the Home Screen (`src/activities/home/HomeActivity.h` & `.cpp`)

### A. `src/activities/home/HomeActivity.h`
1. Update `menuItemToIndex` and `indexToMenuItem` (passing `bool hasCollections = true` so `CoverGrid` keeps its 5-icon bar untouched while `Lyra Extended`, `Lyra`, `Classic`, and `RoundedRaff` display **Collections** right below **Library**):
```cpp
  static int menuItemToIndex(HomeMenuItem item, HomeMenuItem slot, bool hasCollections = true) {
    int i = 0;
    if (item == HomeMenuItem::FILE_BROWSER) return i;
    ++i;
    if (item == HomeMenuItem::LIBRARY) return i;
    ++i;
    if (hasCollections) {
      if (item == HomeMenuItem::COLLECTIONS) return i;
      ++i;
    }
    if (slot != HomeMenuItem::NONE && item == slot) return i;
    if (item == HomeMenuItem::PLUGINS) return 0;
    if (slot != HomeMenuItem::NONE) ++i;
    if (item == HomeMenuItem::FILE_TRANSFER || item == HomeMenuItem::OPDS_BROWSER) return i;
    ++i;
    if (item == HomeMenuItem::SETTINGS_MENU) return i;
    return 0;
  }

  static HomeMenuItem indexToMenuItem(int idx, HomeMenuItem slot, bool hasCollections = true) {
    int i = 0;
    if (idx == i++) return HomeMenuItem::FILE_BROWSER;
    if (idx == i++) return HomeMenuItem::LIBRARY;
    if (hasCollections && idx == i++) return HomeMenuItem::COLLECTIONS;
    if (slot != HomeMenuItem::NONE && idx == i++) return slot;
    if (idx == i++) return HomeMenuItem::FILE_TRANSFER;
    if (idx == i) return HomeMenuItem::SETTINGS_MENU;
    return HomeMenuItem::NONE;
  }
```
2. Declare `void onCollectionsOpen();` right below `void onLibraryOpen();`.

### B. `src/activities/home/HomeActivity.cpp`
1. In `HomeActivity::getMenuItemCount()`:
```cpp
int HomeActivity::getMenuItemCount() const {
  int count = coverGridUi ? 4 : 5;  // File Browser, Library, [Collections], File transfer, Settings
```
2. In `HomeActivity::onEnter()`, pass `!coverGridUi` to `menuItemToIndex(initialMenuItem, slotItem(), !coverGridUi)`.
3. In `HomeActivity::loop()`, pass `!coverGridUi` to `indexToMenuItem(menuIndex, slotItem(), !coverGridUi)` and add the switch case:
```cpp
      case HomeMenuItem::COLLECTIONS:
        onCollectionsOpen();
        break;
```
4. In `HomeActivity::render()`, include `"Collections"` in `menuItems` / `menuIcons` and shift the optional `slotItem()` insertion index from `+ 2` to `+ 3`:
```cpp
  std::vector<const char*> menuItems = {tr(STR_BROWSE_FILES), tr(STR_LIBRARY), "Collections", tr(STR_FILE_TRANSFER),
                                        tr(STR_SETTINGS_TITLE)};
  std::vector<UIIcon> menuIcons = {Folder, Library, Book, Transfer, Settings};
  if (slotItem() != HomeMenuItem::NONE) {
    menuItems.insert(menuItems.begin() + 3, hasPlugins ? tr(STR_PLUGINS) : tr(STR_OPDS_BROWSER));
    menuIcons.insert(menuIcons.begin() + 3, hasPlugins ? Plugins : Book);
  }
```
5. At the bottom of `HomeActivity.cpp`, add:
```cpp
void HomeActivity::onCollectionsOpen() { activityManager.goToCollections(); }
```
