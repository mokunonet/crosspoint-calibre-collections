#!/usr/bin/env python
# -*- coding: utf-8 -*-

import json
import os
import re


def sanitize_segment(text):
    cleaned = re.sub(r'[<>:"/\\|?*\x00-\x1f]', '_', str(text or '').strip())
    return re.sub(r'\s+', ' ', cleaned).strip() or 'Unknown'


def normalize_sd_path(path_str):
    forward = str(path_str or '').replace('\\', '/').strip()
    collapsed = re.sub(r'/+', '/', forward)
    if not collapsed.startswith('/'):
        collapsed = '/' + collapsed
    return collapsed


def resolve_book_sd_path(mi, book_id, path_template):
    """
    Formats an offline fallback SD path when no live device BookList is connected.
    First tries CrossPoint Reader plugin's configured upload_template + base path if
    installed in Calibre, otherwise falls back to path_template.
    """
    try:
        from calibre.utils.config import JSONConfig
        from calibre.library.save_to_disk import get_components
        from calibre.utils.filenames import ascii_filename

        cp_prefs = JSONConfig('plugins/crosspoint_reader')
        if os.path.exists(cp_prefs.file_path):
            base_path = (cp_prefs.get('path') or '/').replace('\\', '/').strip()
            if not base_path.startswith('/'):
                base_path = '/' + base_path
            if base_path != '/' and base_path.endswith('/'):
                base_path = base_path[:-1]

            if cp_prefs.get('send_to_root'):
                title_seg = ascii_filename(getattr(mi, 'title', None) or 'Untitled').strip() or 'Untitled'
                return normalize_sd_path(f'{base_path}/{title_seg}.epub')

            tpl = (cp_prefs.get('upload_template') or '').strip()
            if tpl:
                components = get_components(
                    tpl, mi, book_id, '%b %Y', 250,
                    ascii_filename, to_lowercase=False,
                    replace_whitespace=False, safe_format=True,
                    last_has_extension=False,
                )
                components = [c.strip() for c in components if c and c.strip()]
                if components:
                    rel = '/'.join(components[:-1] + [components[-1] + '.epub'])
                    return normalize_sd_path(f'{base_path}/{rel}')
    except Exception:
        pass

    title = sanitize_segment(getattr(mi, 'title', None) or 'Untitled')
    authors_list = getattr(mi, 'authors', None) or ['Unknown']
    authors = sanitize_segment(' & '.join(authors_list))
    author_sort = sanitize_segment(getattr(mi, 'author_sort', None) or authors)
    series = sanitize_segment(getattr(mi, 'series', None) or 'Standalone')

    rendered = path_template
    replacements = {
        '{title}': title,
        '{authors}': authors,
        '{author}': authors,
        '{author_sort}': author_sort,
        '{series}': series,
        '{id}': str(book_id),
    }
    for token, val in replacements.items():
        rendered = re.sub(re.escape(token), lambda _, v=val: v, rendered, flags=re.IGNORECASE)

    return normalize_sd_path(rendered)


def extract_collections_from_metadata(db_api, book_id, column_key, delimiter=','):
    raw_val = db_api.field_for(column_key, book_id, default_value=None)
    if raw_val is None:
        return []

    items = []
    if isinstance(raw_val, (list, tuple, set)):
        for entry in raw_val:
            if entry:
                for sub in str(entry).split(delimiter):
                    items.append(sub)
    else:
        for sub in str(raw_val).split(delimiter):
            items.append(sub)

    seen = set()
    result = []
    for item in items:
        clean = re.sub(r'[\t\r\n]+', ' ', item).strip()
        if not clean:
            continue
        key = clean.lower()
        if key not in seen:
            seen.add(key)
            result.append(clean)
    return result


def collect_live_device_book_paths(gui, db, remote_lpaths=None):
    """
    Maps Calibre book_id -> list of exact on-device SD card paths (lpath)
    from Calibre's live device_view BookList (and gui.book_db_uuid_path_map)
    when a CrossPoint X4/X3 or SD card is connected, with an optional list of
    live remote_lpaths fetched directly from CrossPoint's HTTP /api/files.
    """
    path_map = {}
    db_api = db.new_api
    all_lib_ids = list(db_api.all_book_ids())
    lib_id_set = set(all_lib_ids)

    def add_mapping(bid, raw_path):
        if bid is None or not raw_path:
            return
        try:
            bid_int = int(bid)
        except Exception:
            return
        if bid_int not in lib_id_set:
            return
        norm_p = normalize_sd_path(raw_path)
        existing = path_map.setdefault(bid_int, [])
        if norm_p not in existing:
            existing.append(norm_p)

    # 0. Calibre's primary {book_id: set(lpaths)} map populated by set_books_in_library
    try:
        uuid_path_map = getattr(gui, 'book_db_uuid_path_map', None)
        if isinstance(uuid_path_map, dict):
            for bid, lpaths in uuid_path_map.items():
                if lpaths:
                    for lp in lpaths:
                        add_mapping(bid, lp)
    except Exception:
        pass

    booklist = None
    try:
        dev_view = getattr(gui, 'device_view', None)
        dev_model = dev_view.model() if dev_view is not None else None
        booklist = getattr(dev_model, 'db', None) if dev_model is not None else None
    except Exception:
        booklist = None

    if not booklist and not remote_lpaths:
        return path_map

    uuid_to_bid = {}
    title_to_bids = {}
    try:
        from calibre.utils.filenames import ascii_filename
        norm_fn = lambda s: ascii_filename(s or '').strip().lower()
    except Exception:
        norm_fn = lambda s: str(s or '').strip().lower()

    uuids = db_api.all_field_for('uuid', all_lib_ids)
    titles = db_api.all_field_for('title', all_lib_ids)
    for bid in all_lib_ids:
        u = uuids.get(bid)
        if u:
            uuid_to_bid[str(u).strip().lower()] = bid
        t = norm_fn(titles.get(bid) or '')
        if t:
            title_to_bids.setdefault(t, []).append(bid)

    def match_by_lpath_stem(lpath_str):
        stem = os.path.splitext(os.path.basename(str(lpath_str)))[0]
        candidates = list(title_to_bids.get(norm_fn(stem), ()))
        if not candidates and ' - ' in stem:
            # Try "Title - Author" first, then "Author - Title"
            candidates = list(title_to_bids.get(norm_fn(stem.rsplit(' - ', 1)[0]), ()))
            if not candidates:
                candidates = list(title_to_bids.get(norm_fn(stem.split(' - ', 1)[1]), ()))
        if len(candidates) == 1:
            return candidates
        if len(candidates) > 1:
            path_norm = norm_fn(str(lpath_str))
            narrowed = []
            for cid in candidates:
                for author in (db_api.field_for('authors', cid) or ()):
                    tokens = norm_fn(author).split()
                    if tokens and all(tok in path_norm for tok in tokens):
                        narrowed.append(cid)
                        break
            if len(narrowed) == 1:
                return narrowed
        return []

    if booklist:
        for dev_book in list(booklist):
            lpath = getattr(dev_book, 'lpath', None) or getattr(dev_book, 'path', None)
            if not lpath:
                continue

            matched_ids = []
            # 1. Calibre set_books_in_library application_id & db_ids
            app_id = getattr(dev_book, 'application_id', None)
            if app_id in lib_id_set:
                matched_ids.append(app_id)

            raw_db_ids = getattr(dev_book, 'db_ids', None)
            if raw_db_ids:
                for candidate_id in raw_db_ids:
                    if candidate_id in lib_id_set and candidate_id not in matched_ids:
                        matched_ids.append(candidate_id)

            # 2. UUID match
            if not matched_ids:
                dev_uuid = str(getattr(dev_book, 'uuid', '') or '').strip().lower()
                if dev_uuid and dev_uuid in uuid_to_bid:
                    matched_ids.append(uuid_to_bid[dev_uuid])

            # 3. Stem / Title - Author filename match (mirrors CrossPointDevice._match_from_library)
            if not matched_ids:
                matched_ids.extend(match_by_lpath_stem(lpath))

            for bid in matched_ids:
                add_mapping(bid, lpath)

    if remote_lpaths:
        for raw_lp in remote_lpaths:
            for bid in match_by_lpath_stem(raw_lp):
                add_mapping(bid, raw_lp)

    return path_map


def build_collections_stream(
    db,
    source_column,
    delimiter,
    path_template,
    stream_format='tsv',
    book_ids=None,
    live_device_paths=None,
    only_on_device=False,
):
    db_api = db.new_api
    all_ids = list(book_ids) if book_ids is not None else list(db_api.all_book_ids())

    pairs = []
    books_included = 0
    matched_live_count = 0

    for book_id in all_ids:
        has_live = bool(live_device_paths and book_id in live_device_paths)
        if only_on_device and live_device_paths is not None and not has_live:
            continue

        collections = extract_collections_from_metadata(db_api, book_id, source_column, delimiter)
        if not collections:
            continue

        if has_live:
            target_paths = live_device_paths[book_id]
            matched_live_count += 1
        else:
            mi = db_api.get_metadata(book_id)
            target_paths = [resolve_book_sd_path(mi, book_id, path_template)]

        books_included += 1
        for sd_path in target_paths:
            for col_name in collections:
                pairs.append((col_name, sd_path))

    pairs.sort(key=lambda item: (item[0].lower(), item[1].lower()))

    lines = []
    if stream_format == 'tsv':
        lines.append('# XPCOL v1 - CrossPoint Streamable Collections')
        lines.append(f'# source_column={source_column} format=tsv')
        for col_name, sd_path in pairs:
            lines.append(f'{col_name}\t{sd_path}')
    else:
        for col_name, sd_path in pairs:
            lines.append(json.dumps({'c': col_name, 'p': sd_path}, ensure_ascii=False))

    content = '\n'.join(lines) + '\n'
    unique_collections = len({p[0].lower() for p in pairs})
    return content, {
        'books_included': books_included,
        'matched_live_count': matched_live_count,
        'total_memberships': len(pairs),
        'unique_collections': unique_collections,
    }


def write_collections_file(root_folder, relative_output_path, content):
    """
    Writes collections.tsv cleanly to root_folder + relative_output_path.
    Automatically prevents double-nesting (.crosspoint/.crosspoint/collections.tsv)
    if the user navigated directly into the .crosspoint folder in the folder picker.
    """
    norm_root = os.path.normpath(root_folder)
    rel_clean = str(relative_output_path or '.crosspoint/collections.tsv').replace('\\', '/').lstrip('/')
    parts = [p for p in rel_clean.split('/') if p]
    if not parts:
        parts = ['.crosspoint', 'collections.tsv']

    root_basename = os.path.basename(norm_root)
    if len(parts) >= 2 and root_basename.lower() == parts[0].lower():
        # User selected "<SD>/.crosspoint" directly — write "<SD>/.crosspoint/collections.tsv"
        # and remove any accidental nested "<SD>/.crosspoint/.crosspoint/collections.tsv"
        stale_nested = os.path.join(norm_root, *parts)
        parts = parts[1:]
        try:
            if os.path.isfile(stale_nested):
                os.remove(stale_nested)
                nested_dir = os.path.dirname(stale_nested)
                if os.path.isdir(nested_dir) and not os.listdir(nested_dir):
                    os.rmdir(nested_dir)
        except Exception:
            pass

    target_path = os.path.join(norm_root, *parts)
    parent_dir = os.path.dirname(target_path)
    if parent_dir:
        os.makedirs(parent_dir, exist_ok=True)
    with open(target_path, 'w', encoding='utf-8', newline='\n') as handle:
        handle.write(content)
        handle.flush()
        try:
            os.fsync(handle.fileno())
        except Exception:
            pass
    return target_path
