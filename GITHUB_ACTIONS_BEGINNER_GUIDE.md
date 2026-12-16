# 1-Click Cloud Firmware Build Guide
### Compile `firmware.bin` for Your Device Using Only Your Web Browser

## Step 1: Click "Run Workflow" (1-Click Compile)
1. Click the **Actions** tab at the top of your GitHub repository page.
2. On the left sidebar, click **Build CrossPoint Firmware with Collections (Xteink X4 / X3)**.
3. On the right side of the banner, click the **Run workflow** dropdown button:
   - **CrossPoint release tag**: `2.1.0` *(Note: CrossPoint tags from `2.0.0` onward do not use a leading `v`, though our updated workflow automatically handles both `2.1.0` and `v2.1.0`!)*
   - **PlatformIO env**: `gh_release` *(CrossPoint's official `platformio.ini` release profile for the original ESP32-C3 Xteink X4 / X3)*
4. Click the green **Run workflow** button. Wait ~4 to 6 minutes while GitHub downloads the ESP32-C3 toolchain and compiles until the spinning yellow circle turns into a **green checkmark**.

---

## Step 2: Download Your Compiled `firmware.bin`
1. Click directly on the completed workflow run title (next to the green checkmark).
2. Scroll down to the bottom section labeled **Artifacts**.
3. Click **`crosspoint-x4-x3-collections-firmware`** to download the artifact `.zip` file to your computer.
4. Unzip that downloaded file—inside you will find **`firmware.bin`** (and `crosspoint-2.1.0-x3-x4-collections.bin`)!

---

## Step 3: Install `firmware.bin` onto Your Device
Make sure your Xteink X4 / X3 is charged above 30%, then update using CrossPoint's standard updater:
- **Method A — CrossPoint Local Wi-Fi Web Updater**: Open **File Transfer** on your X4/X3, visit the IP URL shown on screen in your computer browser, upload `firmware.bin`, and let the reader reboot.
- **Method B — USB-C Web Flasher**: Connect your X4/X3 via USB-C in Chrome/Edge and upload `firmware.bin` via CrossPoint's custom firmware update option.

Once your device reboots, **Collections** appears right on your **Home screen** right underneath **Library**!
