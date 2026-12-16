#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Durable semantic-anchor patcher for CrossPoint Collections (2.1.0 & future releases).
Copies modular CollectionsActivity files (built on FreeInkUI UiTabListActivity & HalStorage)
and injects minimal Home-screen hooks into ActivityManager and HomeActivity without touching
LibraryListActivity.cpp.
"""

import argparse
import os
import re
import shutil
import sys


def must_replace_once(text: str, pattern: str, replacement: str, label: str) -> str:
    updated, count = re.subn(pattern, replacement, text, count=1, flags=re.MULTILINE)
    if count != 1:
        raise RuntimeError(f"Anchor '{label}' did not match in target file — see MANUAL_PATCH_GUIDE.md.")
    return updated


def copy_modular_sources(bundle_root: str, firmware_root: str) -> None:
    src_dir = os.path.join(bundle_root, "src", "activities", "collections")
    dst_dir = os.path.join(firmware_root, "src", "activities", "collections")
    os.makedirs(dst_dir, exist_ok=True)
    for fname in sorted(os.listdir(src_dir)):
        if fname.endswith((".h", ".cpp")):
            shutil.copy2(os.path.join(src_dir, fname), os.path.join(dst_dir, fname))
            print(f"[OK] Copied modular file: src/activities/collections/{fname}")


def patch_activity_manager_h(firmware_root: str) -> None:
    target = os.path.join(firmware_root, "src", "activities", "ActivityManager.h")
    text = open(target, "r", encoding="utf-8").read()
    if "HomeMenuItem::COLLECTIONS" in text or "LIBRARY, COLLECTIONS" in text:
        print("[SKIP] ActivityManager.h already patched")
        return

    text = must_replace_once(
        text,
        r"(enum\s+class\s+HomeMenuItem\s*\{[^}]*?\bLIBRARY)\b",
        r"\1, COLLECTIONS",
        "HomeMenuItem::LIBRARY enum",
    )
    text = must_replace_once(
        text,
        r"(void\s+goToLibrary\s*\(\s*\)\s*;)",
        r"\1\n  void goToCollections();",
        "ActivityManager::goToLibrary() decl",
    )
    open(target, "w", encoding="utf-8").write(text)
    print("[OK] Patched src/activities/ActivityManager.h")


def patch_activity_manager_cpp(firmware_root: str) -> None:
    target = os.path.join(firmware_root, "src", "activities", "ActivityManager.cpp")
    text = open(target, "r", encoding="utf-8").read()
    if "goToCollections()" in text:
        print("[SKIP] ActivityManager.cpp already patched")
        return

    text = must_replace_once(
        text,
        r'(#include\s+"[^"]*LibraryListActivity\.h")',
        r'\1\n#include "collections/CollectionsActivity.h"',
        "LibraryListActivity.h include",
    )

    sig_match = re.search(
        r"void\s+ActivityManager::goToLibrary\s*\([^)]*\)\s*\{",
        text,
    )
    if not sig_match:
        raise RuntimeError("Anchor 'ActivityManager::goToLibrary()' body not found — see MANUAL_PATCH_GUIDE.md.")

    brace_start = sig_match.end() - 1
    depth = 0
    fn_end = -1
    for idx in range(brace_start, len(text)):
        if text[idx] == "{":
            depth += 1
        elif text[idx] == "}":
            depth -= 1
            if depth == 0:
                fn_end = idx + 1
                break
    if fn_end == -1:
        raise RuntimeError("Could not locate closing brace of ActivityManager::goToLibrary().")

    fn_body = text[sig_match.start() : fn_end]
    col_fn = (
        fn_body
        .replace("goToLibrary", "goToCollections")
        .replace("LibraryListActivity", "CollectionsActivity")
        .replace("library activity", "collections activity")
    )
    text = text[:fn_end] + "\n\n" + col_fn + text[fn_end:]

    text = must_replace_once(
        text,
        r'(else\s+if\s*\(\s*activityName\s*==\s*"Library"\s*\)\s*\{\s*initialMenuItem\s*=\s*HomeMenuItem::LIBRARY\s*;)',
        r'\1\n    } else if (activityName == "Collections") {\n      initialMenuItem = HomeMenuItem::COLLECTIONS;',
        "goHome Library activityName mapping",
    )

    open(target, "w", encoding="utf-8").write(text)
    print("[OK] Patched src/activities/ActivityManager.cpp")


def patch_home_activity_h(firmware_root: str) -> None:
    target = os.path.join(firmware_root, "src", "activities", "home", "HomeActivity.h")
    text = open(target, "r", encoding="utf-8").read()
    if "onCollectionsOpen" in text:
        print("[SKIP] HomeActivity.h already patched")
        return

    text = must_replace_once(
        text,
        r"static\s+int\s+menuItemToIndex\s*\(\s*HomeMenuItem\s+item\s*,\s*HomeMenuItem\s+slot\s*\)",
        "static int menuItemToIndex(HomeMenuItem item, HomeMenuItem slot, bool hasCollections = true)",
        "menuItemToIndex signature",
    )
    text = must_replace_once(
        text,
        r"(if\s*\(\s*item\s*==\s*HomeMenuItem::LIBRARY\s*\)\s*return\s+i\s*;\s*\+\+i\s*;)",
        r"\1\n    if (hasCollections) {\n      if (item == HomeMenuItem::COLLECTIONS) return i;\n      ++i;\n    }",
        "menuItemToIndex LIBRARY branch",
    )

    text = must_replace_once(
        text,
        r"static\s+HomeMenuItem\s+indexToMenuItem\s*\(\s*int\s+idx\s*,\s*HomeMenuItem\s+slot\s*\)",
        "static HomeMenuItem indexToMenuItem(int idx, HomeMenuItem slot, bool hasCollections = true)",
        "indexToMenuItem signature",
    )
    text = must_replace_once(
        text,
        r"(if\s*\(\s*idx\s*==\s*i\+\+\s*\)\s*return\s+HomeMenuItem::LIBRARY\s*;)",
        r"\1\n    if (hasCollections && idx == i++) return HomeMenuItem::COLLECTIONS;",
        "indexToMenuItem LIBRARY branch",
    )

    text = must_replace_once(
        text,
        r"(void\s+onLibraryOpen\s*\(\s*\)\s*;)",
        r"\1\n  void onCollectionsOpen();",
        "onLibraryOpen declaration",
    )

    open(target, "w", encoding="utf-8").write(text)
    print("[OK] Patched src/activities/home/HomeActivity.h")


def patch_home_activity_cpp(firmware_root: str) -> None:
    target = os.path.join(firmware_root, "src", "activities", "home", "HomeActivity.cpp")
    text = open(target, "r", encoding="utf-8").read()
    if "onCollectionsOpen" in text:
        print("[SKIP] HomeActivity.cpp already patched")
        return

    text = must_replace_once(
        text,
        r"int\s+count\s*=\s*4\s*;",
        "int count = coverGridUi ? 4 : 5;",
        "getMenuItemCount base count",
    )
    text = must_replace_once(
        text,
        r"menuItemToIndex\s*\(\s*initialMenuItem\s*,\s*slotItem\s*\(\s*\)\s*\)",
        "menuItemToIndex(initialMenuItem, slotItem(), !coverGridUi)",
        "onEnter menuItemToIndex call",
    )
    text = must_replace_once(
        text,
        r"indexToMenuItem\s*\(\s*menuIndex\s*,\s*slotItem\s*\(\s*\)\s*\)",
        "indexToMenuItem(menuIndex, slotItem(), !coverGridUi)",
        "loop indexToMenuItem call",
    )
    text = must_replace_once(
        text,
        r"(case\s+HomeMenuItem::LIBRARY\s*:\s*onLibraryOpen\s*\(\s*\)\s*;\s*break\s*;)",
        r"\1\n      case HomeMenuItem::COLLECTIONS:\n        onCollectionsOpen();\n        break;",
        "loop HomeMenuItem::LIBRARY case",
    )
    text = must_replace_once(
        text,
        r"(std::vector<const char\*>\s+menuItems\s*=\s*\{\s*tr\(STR_BROWSE_FILES\)\s*,\s*tr\(STR_LIBRARY\)\s*,)",
        r'\1 "Collections",',
        "render menuItems vector",
    )
    text = must_replace_once(
        text,
        r"(std::vector<UIIcon>\s+menuIcons\s*=\s*\{\s*Folder\s*,\s*Library\s*,)",
        r"\1 Book,",
        "render menuIcons vector",
    )
    text = must_replace_once(
        text,
        r"menuItems\.insert\(\s*menuItems\.begin\(\)\s*\+\s*2\s*,",
        "menuItems.insert(menuItems.begin() + 3,",
        "render slotItem menuItems insert offset",
    )
    text = must_replace_once(
        text,
        r"menuIcons\.insert\(\s*menuIcons\.begin\(\)\s*\+\s*2\s*,",
        "menuIcons.insert(menuIcons.begin() + 3,",
        "render slotItem menuIcons insert offset",
    )
    text = must_replace_once(
        text,
        r"(void\s+HomeActivity::onLibraryOpen\s*\(\s*\)\s*\{\s*activityManager\.goToLibrary\(\);\s*\})",
        r"\1\n\nvoid HomeActivity::onCollectionsOpen() { activityManager.goToCollections(); }",
        "onLibraryOpen definition",
    )

    open(target, "w", encoding="utf-8").write(text)
    print("[OK] Patched src/activities/home/HomeActivity.cpp")


def main() -> int:
    parser = argparse.ArgumentParser(description="Apply modular CrossPoint Collections patch")
    parser.add_argument("--firmware-root", required=True, help="Path to cloned crosspoint-reader repo")
    parser.add_argument("--bundle-root", default=".", help="Path to unzipped Collections patch bundle")
    args = parser.parse_args()

    copy_modular_sources(args.bundle_root, args.firmware_root)
    patch_activity_manager_h(args.firmware_root)
    patch_activity_manager_cpp(args.firmware_root)
    patch_home_activity_h(args.firmware_root)
    patch_home_activity_cpp(args.firmware_root)
    print("\nAll CrossPoint Collections hooks applied cleanly!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
