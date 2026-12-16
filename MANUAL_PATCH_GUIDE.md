# Manual Patching Guide for CrossPoint (v2.1.0 & Future Updates)

Because **Collections** was designed to be **100% modular**, it does **not** touch `LibraryListActivity.cpp` (`Recent | Title | Author`). Even if upstream CrossPoint completely rewrites the Library screen or adds new themes in a future release (e.g. `v2.2.0+`), you only need to drop in one self-contained folder and connect **two tiny hooks** (`ActivityManager` + `HomeActivity`).

---

## Overview of Files Added vs. Modified

### 1. New Self-Contained Folder (Zero Upstream Conflicts)
Copy the entire folder `src/activities/collections/` into the CrossPoint repository:
- `src/activities/collections/CollectionsIndex.h`
- `src/activities/collections/CollectionsIndex.cpp`
- `src/activities/collections/CollectionsActivity.h`
- `src/activities/collections/CollectionsActivity.cpp`

### 2. Only Two Existing Files Need a Minimal Hook

---

## Edit A — Register `goToCollections()` in `ActivityManager`

### File 1: `src/activities/ActivityManager.h`
Find the public navigation helper declarations (look for `goToLibrary();`). Right underneath `goToLibrary();`, add one line:

```cpp
  void goToHome();
  void goToLibrary();
  void goToCollections(); // <-- ADD THIS LINE
```

### File 2: `src/activities/ActivityManager.cpp`
1. At the top with the other activity `#include` headers (right below `#include "activities/library/LibraryListActivity.h"`), add:

```cpp
#include "activities/collections/CollectionsActivity.h"
```

2. Find the `ActivityManager::goToLibrary()` implementation and add `goToCollections()` directly below it following the exact same `pushActivity` / `replaceActivity` pattern used by `goToLibrary()`:

```cpp
void ActivityManager::goToCollections() {
  pushActivity(std::make_unique<CollectionsActivity>(*this));
}
```
*(Note: If a future CrossPoint update changes `std::make_unique<LibraryListActivity>(*this)` to pass a `Context&` or `Renderer&` parameter, pass the exact same parameter shown in `goToLibrary()` right above it!)*

---

## Edit B — Add "Collections" Selection on the Home Screen

### File 3: `src/activities/home/HomeActivity.cpp`
Open `src/activities/home/HomeActivity.cpp` and locate where the Home menu entries are populated and dispatched (search for `"Library"` or `goToLibrary()`).

1. **Menu Item List Anchor**: Right after the `"Library"` menu entry (and before `"File Transfer"` / `"Settings"`), add `"Collections"`:

```cpp
  // Existing item:
  addMenuItem("Library", IconType::Library, [this]() {
    activityManager.goToLibrary();
  });

  // --> ADD THIS MODULAR ENTRY <--
  addMenuItem("Collections", IconType::Folder, [this]() {
    activityManager.goToCollections();
  });
```

*(If your version of `HomeActivity` uses an enum `HomeMenuAction` + `switch` statement instead of lambdas—for instance in specific theme renderers like `Lyra` / `Lyra Extended`—add `HomeMenuAction::Collections` right below `HomeMenuAction::Library`, give it label `"Collections"`, and in the `switch` handler call `activityManager.goToCollections(); break;`.)*

---

## How Theme Inheritance & Lyra Extended Fallback Work
- `CollectionsActivity` queries `ThemeManager::current()` at render time for typography, corner radius, selection highlight fill, border stroke, and dark/inverted E-Ink polarity—so changing **Settings -> Display -> UI Theme** automatically updates **Collections**.
- If a future firmware version renames a theme struct field, `CollectionsActivity.h` defines `LyraExtendedMetrics` constants (`kCornerRadius = 8`, `kTabHeight = 32`, `kRowHeight = 38`, `kOuterMargin = 12`) as compile-time fallback defaults. Simply comment out `#define XPCOL_USE_THEME_MANAGER 1` at the top of `CollectionsActivity.h` to fall back cleanly to standalone **Lyra Extended** rendering with zero compiler errors.

---

## Compiling Locally via PlatformIO (Optional Alternative to GitHub Actions)
If you ever prefer building on your own PC instead of GitHub Actions:
```bash
git clone --branch v2.1.0 https://github.com/crosspoint-reader/crosspoint-reader.git
python3 scripts/apply_collections_patch.py --firmware-root ./crosspoint-reader --bundle-root .
cd crosspoint-reader
pio run -e xteink_x4
```
Your compiled binary will be written to `.pio/build/xteink_x4/firmware.bin`.
