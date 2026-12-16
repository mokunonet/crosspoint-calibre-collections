# Beginner ("Noob-Proof") 1-Click Cloud Firmware Build Guide
### Compile `firmware.bin` for Your Xteink X4 / X3 Using Only Your Web Browser

You do **not** need to install Python, Git, VS Code, PlatformIO, or touch a terminal/command prompt. GitHub gives every free account cloud servers (**GitHub Actions**) that will download CrossPoint `v2.1.0`, add the **Collections** feature onto the Home screen, and hand you a ready-to-install `firmware.bin` file in ~3 minutes.

---

## Step 1: Create a Free GitHub Account & Empty Repository
1. Go to **[github.com](https://github.com)** and sign in (or click **Sign up** if you don't have a free account yet).
2. In the top-right corner of GitHub, click the **** icon and click **New repository**.
3. Fill in only these three things:
   - **Repository name**: `my-crosspoint-collections`
   - **Public or Private**: Either works! (**Public** uses zero free-tier Action minute limits; **Private** gives 2,000 free minutes/month, and compiling takes only ~3 minutes).
   - Check the box that says **Add a README file** (this makes dragging and dropping files in Step 2 much easier!).
4. Click the green **Create repository** button at the bottom.

---

## Step 2: Upload the Patch Bundle Files to Your Repository
1. On your computer, **unzip** `crosspoint-v2.1.0-x4-collections-bundle.zip` into a normal folder.
2. Inside your new GitHub repository page in your browser, click **Add file** -> **Upload files** (near the top right above the file list).
3. Drag and drop the unzipped folders (`src`, `patches`, `scripts`, `MANUAL_PATCH_GUIDE.md`, etc.) into the GitHub browser box, then click the green **Commit changes** button at the bottom.

> **IMPORTANT BEGINNER TIP (The Hidden `.github` Folder Trap!):**
> Both Windows and macOS sometimes hide folders that start with a dot (`.github`), which means dragging and dropping might skip `.github/workflows/build-collections-firmware.yml`.
>
> **How to check (and fix it in 15 seconds if it got skipped):**
> Look at your repository's main page. If you do **not** see a folder named `.github/workflows`:
> 1. Click **Add file** -> **Create new file**.
> 2. In the **Name your file...** box at the top, type this exact text (GitHub automatically creates the folders as you type `/`):
>    `.github/workflows/build-collections-firmware.yml`
> 3. Copy the workflow YAML from the **CrossPoint Collections Studio** (*Build & Patch Guides* tab -> *Copy Workflow YAML*) or open `build-collections-firmware.yml` in Notepad/TextEdit, paste it into the big editor box, and click **Commit changes...** -> **Commit changes**.

---

## Step 3: Click "Run Workflow" (1-Click Compile)
1. At the top of your GitHub repository page, click the **Actions** tab (next to *Code*, *Issues*, *Pull requests*).
2. On the left sidebar under **All workflows**, click **Build CrossPoint Firmware with Collections (Xteink X4 / X3)**.
3. On the right side of the blue/gray banner that says *"This workflow has a workflow_dispatch event trigger"*, click the **Run workflow** dropdown button.
4. You will see two pre-filled boxes:
   - **CrossPoint release tag**: `v2.1.0` *(When CrossPoint releases `v2.2.0` in the future, you can simply type `v2.2.0` right here and click Run again!)*
   - **PlatformIO target board**: `xteink_x4` *(Original Xteink X4, which shares firmware with X3)*
5. Click the green **Run workflow** button.
6. Refresh the page after 5 seconds—you will see a yellow spinning circle next to **Build CrossPoint Firmware with Collections**. Grab a coffee for ~2 to 3 minutes until it turns into a **green checkmark**.

---

## Step 4: Download Your Compiled `firmware.bin`
1. Click directly on the completed workflow run title (next to the green checkmark).
2. Scroll down to the bottom section labeled **Artifacts**.
3. Click **`crosspoint-x4-x3-collections-firmware`** to download a `.zip` file to your computer.
4. Unzip that downloaded file—inside you will find your freshly compiled **`firmware.bin`** (plus a version-labeled copy)!

---

## Step 5: Install `firmware.bin` onto Your Xteink X4 / X3
Always make sure your Xteink X4 / X3 is charged above 30% before updating firmware. Use CrossPoint's standard OTA / Web / USB update method that you already use for CrossPoint releases:
- **Method A — CrossPoint Local Wi-Fi Web Updater (Easiest)**:
  1. On your Xteink X4/X3, open **File Transfer / Web Server** (or **Settings -> System -> Firmware Update**).
  2. Open the device IP URL shown on the e-reader screen in your computer/phone browser.
  3. Upload `firmware.bin` in the Firmware / OTA Update section and wait for the X4/X3 to reboot automatically.
- **Method B — Official CrossPoint Web Flasher (USB-C)**:
  1. Plug your Xteink X4/X3 into your computer with a data-capable USB-C cable.
  2. Open Chrome or Edge and visit the CrossPoint web flasher / ESPWebTool, choose **Custom `firmware.bin`** (at app partition offset, preserving your SD card), and flash `firmware.bin`.

Once your Xteink X4/X3 reboots into CrossPoint `v2.1.0`, you will see **Collections** right on your **Home screen** alongside **Library**!
