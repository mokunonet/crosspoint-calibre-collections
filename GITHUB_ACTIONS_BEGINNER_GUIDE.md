# Beginner ("Noob-Proof") 1-Click Cloud Firmware Build Guide
### Compile `firmware.bin` for Your Xteink X4 / X3 Using Only Your Web Browser

You do **not** need GitHub Desktop, Python, Git, VS Code, PlatformIO, or a terminal. GitHub gives every free account cloud servers (**GitHub Actions**) that will download CrossPoint `2.1.0` (including its `freeink-sdk` submodule), add the modular **Collections** entry onto the Home screen, and compile a ready-to-flash `firmware.bin` via `pioarduino` in ~4–6 minutes.

---

## Step 1: Create a Free GitHub Account & Empty Repository
1. Go to **[github.com](https://github.com)** and sign in (or click **Sign up** if you don't have a free account yet).
2. In the top-right corner of GitHub, click the **** icon and click **New repository**.
3. Fill in only these three things:
   - **Repository name**: `my-crosspoint-collections`
   - **Public or Private**: Either works!
   - Check the box that says **Add a README file** (this makes dragging and dropping files in Step 2 much easier!).
4. Click the green **Create repository** button at the bottom.

---

## Step 2: Upload the Bundle Folders & Set Up the Workflow
1. On your computer, **unzip** `crosspoint-2.1.0-x4-collections-bundle.zip`.
2. Inside your GitHub repository's **Code** tab, click **Add file** -> **Upload files** (near the top right).
3. Drag and drop the unzipped folders (`src`, `patches`, `scripts`) into the GitHub upload box, and click the green **Commit changes** button at the bottom. *(Note: GitHub's web drag-and-drop uploader intentionally blocks uploading `.github/workflows` folders directly for browser security—Step 4 below adds the workflow in 10 seconds!)*
4. Click the **Actions** tab at the top of GitHub:
   - If you see **"Get started with GitHub Actions"**, click the blue **`set up a workflow yourself ->`** link near the top. *(If you already created a workflow file earlier, open it under `.github/workflows/` in the **Code** tab and click the pencil **Edit** icon.)*
   - Delete any existing lines in the editor, paste the entire contents of `.github/workflows/build-collections-firmware.yml` (or click **Copy Workflow YAML Content** in CrossPoint Collections Studio), and click **Commit changes...** -> **Commit changes**.

---

## Step 3: Click "Run Workflow" (1-Click Compile)
1. Click the **Actions** tab at the top of your GitHub repository page.
2. On the left sidebar, click **Build CrossPoint Firmware with Collections (Xteink X4 / X3)**.
3. On the right side of the banner, click the **Run workflow** dropdown button:
   - **CrossPoint release tag**: `2.1.0` *(Note: CrossPoint tags from `2.0.0` onward do not use a leading `v`, though our updated workflow automatically handles both `2.1.0` and `v2.1.0`!)*
   - **PlatformIO env**: `gh_release` *(CrossPoint's official `platformio.ini` release profile for the original ESP32-C3 Xteink X4 / X3)*
4. Click the green **Run workflow** button. Wait ~4 to 6 minutes while GitHub downloads the ESP32-C3 toolchain and compiles until the spinning yellow circle turns into a **green checkmark**.

---

## Step 4: Download Your Compiled `firmware.bin`
1. Click directly on the completed workflow run title (next to the green checkmark).
2. Scroll down to the bottom section labeled **Artifacts**.
3. Click **`crosspoint-x4-x3-collections-firmware`** to download the artifact `.zip` file to your computer.
4. Unzip that downloaded file—inside you will find **`firmware.bin`** (and `crosspoint-2.1.0-x3-x4-collections.bin`)!

---

## Step 5: Install `firmware.bin` onto Your Xteink X4 / X3
Make sure your Xteink X4 / X3 is charged above 30%, then update using CrossPoint's standard updater:
- **Method A — CrossPoint Local Wi-Fi Web Updater**: Open **File Transfer** on your X4/X3, visit the IP URL shown on screen in your computer browser, upload `firmware.bin`, and let the reader reboot.
- **Method B — USB-C Web Flasher**: Connect your X4/X3 via USB-C in Chrome/Edge and upload `firmware.bin` via CrossPoint's custom firmware update option.

Once your Xteink X4/X3 reboots, **Collections** appears right on your **Home screen** right underneath **Library**!
