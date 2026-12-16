# Calibre Plugin Installation & Wireless X4 Sync Guide (v1.2.1)

## 1. Install (or Update) the Plugin in Calibre
1. Keep this downloaded archive as a **`.zip`** file (do **not** unzip it—Calibre installs plugins directly from the `.zip` file).
2. Open **Calibre** -> **Preferences** -> **Plugins** (under *Advanced*).
3. Click **Load plugin from file** in the bottom-right corner and select `crosspoint-collections-calibre-plugin.zip`.
4. Click **Yes**, then **Apply**, and **Restart Calibre** *(Calibre keeps the old plugin code in memory until you restart Calibre!)*.
5. *(Critical)* In **Preferences** -> **Toolbars & menus**, make sure **CrossPoint Collections** is added to **both**:
   - **Main toolbar**
   - **Main toolbar when a device is connected** *(Calibre switches toolbars as soon as your Xteink X4 connects!)*

## 2. 1-Click Wireless Sync With the Official CrossPoint Reader Plugin
1. On your Xteink X4 / X3, open **File Transfer** -> **Calibre Wireless** so Calibre detects your reader.
2. Send any new books as usual, then click the **CrossPoint Collections** button in your Calibre toolbar (or choose **Sync Collections to CrossPoint Reader (X4)** from its dropdown).
3. The v1.2.1 plugin automatically:
   - Discovers your X4 on home Wi-Fi via CrossPoint's 6-port UDP LAN broadcast (or reads the active IP from `CrossPointDevice`).
   - Reads the **exact on-device SD card file paths** directly from your connected X4.
   - Uploads `/.crosspoint/collections.jsonl` atomically via `POST /upload?overwrite=1` (with WebSocket port 81 fallback) and **reads it back via `GET /download`** to verify the X4's `HalStorage` sees the file on the SD card.
4. Press **Back / Exit** on your X4's *Calibre Wireless* screen (which triggers CrossPoint's clean reboot & SD remount), then open **Collections** on the Home screen.

## 3. Manual Folder / SD Card Export & Troubleshooting "No .crosspoint/collections.tsv found"
- Choose **Save Collections to Folder / SD Card...** from the **CrossPoint Collections** dropdown arrow and select your microSD card drive (v1.2.1 automatically prevents double-nesting `.crosspoint/.crosspoint/collections.tsv` even if you select the `.crosspoint` folder directly).
- **Important when physically removing the microSD card**: Do **not** hot-swap the microSD card while the X4 is awake without restarting it afterward. CrossPoint mounts `SdFat` once at boot with RAM sector caching (`USE_SEPARATE_FAT_CACHE=1`) and `Settings -> Library -> Refresh Library` does **not** remount a hot-swapped card—always **power-cycle / restart** the X4 after reinserting the microSD card.
