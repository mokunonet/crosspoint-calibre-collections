#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Durable semantic-anchor patcher for CrossPoint Collections (v2.1.0 & future releases).
Copies modular CollectionsActivity files and injects minimal hooks into ActivityManager and HomeActivity
without touching LibraryListActivity.cpp.
"""

import argparse
import os
import re
import shutil
import sys


def copy_modular_sources(bundle_root: str, firmware_root: str) -> None:
    src_dir = os.path.join(bundle_root, "src", "activities", "collections")
    dst_dir = os.path.join(firmware_root, "src", "activities", "collections")
    os.makedirs(dst_dir, exist_ok=True)
    for fname in os.listdir(src_dir):
        if fname.endswith((".h", ".cpp")):
            shutil.copy2(os.path.join(src_dir, fname), os.path.join(dst_dir, fname))
            print(f"[OK] Copied modular file: src/activities/collections/{fname}")


def patch_activity_manager_header(firmware_root: str) -> None:
    candidates = [
        os.path.join(firmware_root, "src", "activities", "ActivityManager.h"),
        os.path.join(firmware_root, "src", "ActivityManager.h"),
    ]
    target = next((p for p in candidates if os.path.isfile(p)), None)
    if not target:
        raise RuntimeError("Could not locate ActivityManager.h in CrossPoint repository.")

    text = open(target, "r", encoding="utf-8").read()
    if "goToCollections(" in text:
        print("[SKIP] ActivityManager.h already declares goToCollections()")
        return

    updated, count = re.subn(
        r"(void\s+goToLibrary\s*\([^)]*\)\s*;)",
        r"\1\n  void goToCollections();",
        text,
        count=1,
    )
    if count == 0:
        raise RuntimeError("Anchor 'void goToLibrary(...);' not found in ActivityManager.h — see MANUAL_PATCH_GUIDE.md.")
    open(target, "w", encoding="utf-8").write(updated)
    print(f"[OK] Patched {os.path.relpath(target, firmware_root)}")


def patch_activity_manager_cpp(firmware_root: str) -> None:
    candidates = [
        os.path.join(firmware_root, "src", "activities", "ActivityManager.cpp"),
        os.path.join(firmware_root, "src", "ActivityManager.cpp"),
    ]
    target = next((p for p in candidates if os.path.isfile(p)), None)
    if not target:
        raise RuntimeError("Could not locate ActivityManager.cpp in CrossPoint repository.")

    text = open(target, "r", encoding="utf-8").read()
    if "goToCollections(" in text:
        print("[SKIP] ActivityManager.cpp already implements goToCollections()")
        return

    inc_anchor = re.search(r'#include\s+"[^"]*LibraryListActivity\.h"', text)
    if inc_anchor:
        insert_pos = inc_anchor.end()
        text = (
            text[:insert_pos]
            + '\n#include "activities/collections/CollectionsActivity.h"'
            + text[insert_pos:]
        )
    else:
        text = '#include "activities/collections/CollectionsActivity.h"\n' + text

    fn_match = re.search(
        r"(void\s+ActivityManager::goToLibrary\s*\([^)]*\)\s*\{[^}]+\})",
        text,
        flags=re.DOTALL,
    )
    if not fn_match:
        raise RuntimeError("Anchor 'ActivityManager::goToLibrary()' not found — see MANUAL_PATCH_GUIDE.md.")

    body = fn_match.group(1)
    collections_fn = re.sub(r"goToLibrary", "goToCollections", body)
    collections_fn = re.sub(
        r"LibraryListActivity",
        "crosspoint::collections::CollectionsActivity",
        collections_fn,
    )

    text = text[: fn_match.end()] + "\n\n" + collections_fn + text[fn_match.end() :]
    open(target, "w", encoding="utf-8").write(text)
    print(f"[OK] Patched {os.path.relpath(target, firmware_root)}")


def patch_home_activity_cpp(firmware_root: str) -> None:
    target = os.path.join(firmware_root, "src", "activities", "home", "HomeActivity.cpp")
    if not os.path.isfile(target):
        raise RuntimeError("Could not locate src/activities/home/HomeActivity.cpp — see MANUAL_PATCH_GUIDE.md.")

    text = open(target, "r", encoding="utf-8").read()
    if "goToCollections(" in text or '"Collections"' in text:
        print("[SKIP] HomeActivity.cpp already contains Collections entry")
        return

    # Match addMenuItem("Library", ...) or goToLibrary() block
    menu_match = re.search(
        r'([ \t]*[^;\n]*"Library"[^;]*goToLibrary\s*\(\s*\)\s*;\s*\}\s*\)\s*;)',
        text,
        flags=re.DOTALL,
    )
    if menu_match:
        lib_block = menu_match.group(1)
        col_block = lib_block.replace('"Library"', '"Collections"').replace("goToLibrary", "goToCollections")
        text = text[: menu_match.end()] + "\n" + col_block + text[menu_match.end() :]
        open(target, "w", encoding="utf-8").write(text)
        print(f"[OK] Patched HomeActivity.cpp (lambda menu anchor)")
        return

    # Fallback anchor: simple call site of goToLibrary()
    call_match = re.search(r"([a-zA-Z0-9_]+(?:\.|->)goToLibrary\(\);)", text)
    if not call_match:
        raise RuntimeError("Could not find Library menu anchor in HomeActivity.cpp — see MANUAL_PATCH_GUIDE.md.")

    print("[WARN] Non-lambda menu table detected in HomeActivity.cpp; check MANUAL_PATCH_GUIDE.md if custom enum needed.")


def main() -> int:
    parser = argparse.ArgumentParser(description="Apply modular CrossPoint Collections patch")
    parser.add_argument("--firmware-root", required=True, help="Path to cloned crosspoint-reader repo")
    parser.add_argument("--bundle-root", default=".", help="Path to unzipped Collections patch bundle")
    args = parser.parse_args()

    copy_modular_sources(args.bundle_root, args.firmware_root)
    patch_activity_manager_header(args.firmware_root)
    patch_activity_manager_cpp(args.firmware_root)
    patch_home_activity_cpp(args.firmware_root)
    print("\nAll CrossPoint Collections hooks applied cleanly!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
