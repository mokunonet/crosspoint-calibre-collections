# CrossPoint Collections — Modular Shelves & Calibre Sync for Xteink X4 / X3

Adds a modular **Collections** shelf directly onto the **[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)** (`2.1.0`) Home screen for the **Xteink X4 and X3**, paired with a **Calibre Collections Exporter Plugin** (`v1.2.1`) that syncs overlapping book collections from any Calibre column (`#collections`, `#shelves`, `tags`, etc.) over Wi-Fi or to your microSD card.

> [!WARNING]
> **Hardware Compatibility:** Pre-compiled `gh_release` firmware binaries are strictly for **ESP32-C3 Xteink X4 and X3** devices. Do **not** flash an X3/X4 `.bin` onto ESP32-S3 devices (such as X4Pro, X4C, Seeed reTerminal Sticky, or M5PaperMono). Owners of other [CrossPoint-supported devices](https://crosspointreader.com/devices) can compile for their board by changing `platformio_env` in the included 1-click GitHub Actions workflow.

---

## Key Features

- **Zero Conflict With Stock Library**: Adds **Collections** right below **Library** on the CrossPoint Home screen while leaving `LibraryListActivity` (`Recent | Title | Author`) 100% untouched for clean upstream updates.
- **Overlapping Collections Support**: A single EPUB/XTC/TXT book can belong to as many collections or reading lists as you want without duplicating book files on your SD card.
- **Library-Style 4-Button Navigation**:
  - Opens on the top tab bar mapped to **`[Back | Toggle | Select | Down]`** (`Sort ▲/▼`, `Group`, `Search`).
  - Pressing **`Down`** jumps onto the top visible entry and remaps buttons to **`[Back | Open | Up | Down]`** with seamless top/bottom wrap-around looping.
- **Native CrossPoint UI Theme Inheritance**: Built directly on `FreeInkUI`'s `UiTabListActivity` and `UITheme`, automatically matching **Lyra Extended**, **Lyra**, **RoundedRaff**, **Classic**, dark mode, and custom UI fonts.
- **ESP32-C3 RAM-Safe & Crash-Guarded**: Streams `/.crosspoint/collections.jsonl` line-by-line through a fixed `512`-byte stack buffer (~380 KB RAM friendly), cross-checks entries in memory against `.crosspoint/library.idx` (`CLX1`), and verifies `Storage.exists()` before opening books.
- **1-Click Wireless Calibre Sync**: Works alongside the official [CrossPoint Reader wireless Calibre plugin](https://github.com/crosspoint-reader/calibre-plugins/releases) to push `/.crosspoint/collections.jsonl` over Wi-Fi and verify it back from the X4/X3 SD card automatically (plus includes a **Save Collections to Folder / SD Card...** dropdown option).

---

## Quick Start (2 Steps)

### Part 1: Install the Firmware on Your Xteink X4 / X3

1. **Get `firmware.bin`**:
   - **Option A — Pre-built Release**: Download `firmware.bin` (or `crosspoint-2.1.0-x3-x4-collections.bin`) from this repository's **[Releases](../../releases)** page *(if published)*.
   - **Option B — Compile Your Own in 1 Click (No Coding Tools Needed)**: Fork this repository and click **Run workflow** under the **Actions** tab—follow **[GITHUB_ACTIONS_BEGINNER_GUIDE.md](./GITHUB_ACTIONS_BEGINNER_GUIDE.md)** for a browser-only step-by-step walkthrough.
2. **Flash to Your X4 / X3** (make sure battery is above 30%):
   - **Via USB-C Web Flasher**: Connect your X4/X3 via a data-capable USB-C cable, open **[https://crosspointreader.com/#flash-tools](https://crosspointreader.com/#flash-tools)** in Chrome or Edge, select your device (**X4** or **X3**), click **Custom .bin**, and choose `firmware.bin`.
   - **Via Local Wi-Fi Web UI**: On your X4/X3, open **File Transfer**, visit the IP URL shown on screen in your browser, and upload `firmware.bin` via the firmware update option.
3. **Reverting Anytime**: Flashing never deletes your books, reading progress, bookmarks, or clippings on the SD card. You can return to stock CrossPoint firmware at any time using **[https://crosspointreader.com/#flash-tools](https://crosspointreader.com/#flash-tools)**.

---

### Part 2: Set Up Calibre & Sync Your Collections

1. **Prerequisites**:
   - **[Calibre](https://calibre-ebook.com/download)** (v6.0 or newer).
   - *(Recommended for wireless book transfers)* Install the official **[CrossPoint Reader Calibre Device Plugin (`crosspoint_reader`)](https://github.com/crosspoint-reader/calibre-plugins/releases)** first so Calibre can send EPUBs wirelessly to your X4/X3.
2. **Install the Collections Exporter Plugin**:
   - Download **`crosspoint-collections-calibre-plugin.zip`** from this repository (or its **[Releases](../../releases)** page). **Do not unzip it**—Calibre installs plugins directly from `.zip` files.
   - In Calibre, open **Preferences → Plugins → Load plugin from file**, select `crosspoint-collections-calibre-plugin.zip`, click **Yes**, and **restart Calibre**.
   - When prompted (or under **Preferences → Toolbars & menus**), add **CrossPoint Collections** to both **Main toolbar** and **Main toolbar when a device is connected**.
3. **Configure Your Source Column**:
   - Click the dropdown arrow next to **CrossPoint Collections → Configure Column & Path Template...**
   - Pick which Calibre column holds your collections (e.g. a custom Tag-like column `#collections`, or built-in `tags` / `series`).
4. **Sync to Your Xteink X4 / X3**:
   - **Wireless Sync (Recommended)**: On your X4/X3, open **File Transfer → Calibre Wireless** and connect to Wi-Fi. In Calibre, click **CrossPoint Collections**. The plugin uploads `/.crosspoint/collections.jsonl`, reads it back from the X4 to verify the SD write, and shows a confirmation summary. Press **Back** on your X4/X3 to exit File Transfer (the device reboots cleanly and loads your collections).
   - **MicroSD Card Sideloading**: Click the dropdown arrow next to **CrossPoint Collections → Save Collections to Folder / SD Card...** and select the root of your mounted microSD card.
     - *Important SD Hot-Swap Note*: After physically removing and reinserting a microSD card, **power-cycle / restart** your X4/X3 once so CrossPoint remounts the FAT filesystem (`Settings → Library → Refresh Library` rebuilds `library.idx` when you add new books, too).

---

## On-Device Button Controls

When you open **Collections** from the Home screen, the 4 physical buttons behave just like CrossPoint's built-in **Library**:

| Focus State | Button 1 | Button 2 | Button 3 | Button 4 |
| :--- | :--- | :--- | :--- | :--- |
| **Top Tab Bar** *(initial)* | **`« Home` / `« Back`**<br/>Clears search, resets view, or returns Home | **`Toggle`**<br/>Cycles `Sort` → `Group` → `Search` | **`Select`**<br/>Changes active tab option (`Sort ▲/▼`, `Group` Folders vs. Grouped Books, or `Search` keyboard) | **`Down`**<br/>Moves focus onto the top displayed list row |
| **List Rows** *(after `Down`)* | **`« Back`**<br/>Steps back from opened folder to folder list first, then returns to top tabs | **`Open`**<br/>Opens a collection folder or launches the selected book | **`Up`**<br/>Moves up 1 row (wraps `1 → N`); hold to page up | **`Down`**<br/>Moves down 1 row (wraps `N → 1`); hold to page down |

---

## `/.crosspoint/collections.jsonl` File Format (For Scripts & Non-Calibre Workflows)

Don't use Calibre? Any script or text editor can create `/.crosspoint/collections.jsonl` on your SD card. It is a plain UTF-8 tab-separated file (`Collection Name<TAB>/SD/Path/To/Book.epub`):

```tsv
# CrossPoint Collections Stream v1
Sci-Fi Classics	/Books/Herbert, Frank/Dune.epub
Favorites	/Books/Herbert, Frank/Dune.epub
Sci-Fi Classics	/Books/Le Guin, Ursula K./The Left Hand of Darkness.epub
```

- Lines starting with `#` and blank lines are ignored.
- Paths are matched against CrossPoint's `.crosspoint/library.idx` (`CLX1`) index (case-insensitive on FAT32/exFAT by default), so make sure any newly copied books have been indexed in **Library** (or via **Settings → Library → Refresh Library**).

---

## Updating for Future CrossPoint Releases

- **1-Click Cloud Build**: Open the **Actions** tab → **Build CrossPoint Firmware with Collections (Xteink X4 / X3)** → **Run workflow**, and type the new CrossPoint release tag (for example `2.2.0`). See **[GITHUB_ACTIONS_BEGINNER_GUIDE.md](./GITHUB_ACTIONS_BEGINNER_GUIDE.md)**.
- **Manual C++ Patching**: Because `CollectionsActivity` and `CollectionsIndex` live in their own self-contained folder (`src/activities/collections/`), updating manually only requires re-applying 4 small hooks in `ActivityManager` and `HomeActivity`. See **[MANUAL_PATCH_GUIDE.md](./MANUAL_PATCH_GUIDE.md)**.

---

## Helpful Ecosystem Links

- **[CrossPoint Reader Firmware Repository](https://github.com/crosspoint-reader/crosspoint-reader)** — Official upstream firmware, issue tracker, and release notes
- **[CrossPoint Web Flasher & Revert Tool](https://crosspointreader.com/#flash-tools)** — Flash official releases or custom `.bin` builds in Chrome/Edge
- **[Official CrossPoint Calibre Wireless Device Plugin](https://github.com/crosspoint-reader/calibre-plugins/releases)** — Required in Calibre for wireless book transfers (`crosspoint_reader`)
- **[CrossPoint Official User Guide](https://github.com/crosspoint-reader/crosspoint-reader/blob/main/USER_GUIDE.md)** — Full documentation for Wi-Fi modes, fonts, OPDS, and settings
- **[CrossPoint Supported Devices](https://crosspointreader.com/devices)** — Hardware overview for ESP32-C3 and ESP32-S3 e-readers
- **[FreeInk SDK & FreeInkUI](https://github.com/Free-Ink/freeink-sdk)** — Display drivers, board configs, and declarative E-Ink UI toolkit
- **[Calibre E-Book Management](https://calibre-ebook.com/)** — Open-source desktop e-book library manager

---

## Credits & Acknowledgments

All credit belongs to the open-source maintainers and engineers who built the real foundation this add-on stands on:

- **[CrossPoint Reader Organization & Contributors](https://github.com/crosspoint-reader/crosspoint-reader)** — For creating and maintaining CrossPoint Reader, the `CLX1` `library.idx` indexing architecture, the wireless HTTP/WebSocket transfer server, and the official [CrossPoint Calibre device plugin](https://github.com/crosspoint-reader/calibre-plugins).
- **[FreeInk Project Contributors](https://github.com/Free-Ink/freeink-sdk)** — For `FreeInkUI` (`UiTabListActivity`, `UiListActivity`, theme metrics, and E-Ink rendering primitives) and hardware abstraction across pocket e-readers.
- **[Kovid Goyal & Calibre Contributors](https://calibre-ebook.com/)** — For Calibre and its extensible Python plugin ecosystem.
- **[pioarduino](https://github.com/pioarduino/platformio-core) & Espressif** — For the Arduino-ESP32 / ESP-IDF PlatformIO build toolchain.
- **AI-Assisted Engineering** — The modular `CollectionsActivity` / `CollectionsIndex` C++ patch, companion Calibre Collections Exporter plugin, GitHub Actions cloud build workflow, and documentation were generated and refined through iterative AI-assisted software engineering, guided by hardware testing and user feedback.

---

## License & Disclaimer

- **License**: Modular patch source code in `src/activities/collections/` is released under the **MIT License** (matching upstream CrossPoint source). Combined compiled firmware binaries (`.bin`) and the companion Calibre plugin (`.zip`) are subject to the **GNU General Public License v3.0 (GPLv3)** (upstream CrossPoint binaries include `wolfSSL`, and Calibre plugins link Calibre's GPLv3 APIs). See **[LICENSE](./LICENSE)** and [upstream CrossPoint licenses](https://github.com/crosspoint-reader/crosspoint-reader/tree/main/licenses) for details.
- **Unofficial Community Add-On**: This project is an independent community modification and is **not affiliated with Xteink** or the official CrossPoint maintainers. Please open any bug reports or questions about **Collections** in this repository rather than the upstream CrossPoint issue tracker (unless you have verified the issue also occurs on unpatched stock CrossPoint firmware).
