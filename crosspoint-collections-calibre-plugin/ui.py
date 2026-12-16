#!/usr/bin/env python
# -*- coding: utf-8 -*-

import os
from qt.core import QMenu, QFileDialog
from calibre.gui2 import info_dialog, error_dialog
from calibre.gui2.actions import InterfaceAction

from calibre_plugins.crosspoint_collections.config import prefs
from calibre_plugins.crosspoint_collections.device_sync import (
    fetch_remote_book_lpaths,
    resolve_wireless_connection_params,
    upload_collections_wireless,
)
from calibre_plugins.crosspoint_collections.tsv_writer import (
    build_collections_stream,
    collect_live_device_book_paths,
    write_collections_file,
)


def _wireless_upload_job(params, relative_output_path, content):
    return upload_collections_wireless(
        params=params,
        relative_output_path=relative_output_path,
        content=content,
    )


class CrossPointCollectionsAction(InterfaceAction):
    name = 'CrossPoint Collections Exporter'
    action_spec = (
        'CrossPoint Collections',
        'tags.png',
        'Sync overlapping collections directly to your connected CrossPoint X4/X3',
        None,
    )

    def genesis(self):
        self.menu = QMenu(self.gui)

        self.sync_device_action = self.create_menu_action(
            self.menu,
            'crosspoint_sync_connected_device',
            'Sync Collections to Connected CrossPoint Device',
            triggered=self.sync_to_connected_device,
        )
        self.sync_selected_device_action = self.create_menu_action(
            self.menu,
            'crosspoint_sync_selected_device',
            'Sync Only Selected Books to Connected Device',
            triggered=self.sync_selected_to_device,
        )
        self.menu.addSeparator()

        self.export_sd_action = self.create_menu_action(
            self.menu,
            'crosspoint_export_sd',
            'Save Collections to Folder / SD Card...',
            triggered=self.export_to_folder,
        )
        self.export_selected_action = self.create_menu_action(
            self.menu,
            'crosspoint_export_selected',
            'Save Only Selected Books to Folder...',
            triggered=self.export_selected_books_to_folder,
        )
        self.menu.addSeparator()

        self.configure_action = self.create_menu_action(
            self.menu,
            'crosspoint_configure_collections',
            'Configure Column & Sync Settings...',
            triggered=self.open_configuration,
        )

        self.menu.aboutToShow.connect(self._refresh_menu_labels)
        self.qaction.setMenu(self.menu)
        # Clicking the toolbar button directly syncs to the connected X4/X3!
        self.qaction.triggered.connect(self.sync_to_connected_device)

    def _refresh_menu_labels(self):
        dev = self._get_connected_device()
        if dev is not None:
            dev_name = getattr(dev, 'gui_name', None) or 'Connected Device'
            model = getattr(dev, 'device_model', None)
            if model:
                dev_name = f'{dev_name} ({model})'
            self.sync_device_action.setText(f'Sync Collections to {dev_name}')
        else:
            self.sync_device_action.setText('Sync Collections to Connected CrossPoint Device')

    def _get_connected_device(self):
        try:
            dm = getattr(self.gui, 'device_manager', None)
            if dm is not None:
                is_conn = bool(
                    getattr(dm, 'is_device_present', False)
                    or getattr(dm, 'is_device_connected', False)
                )
                if is_conn:
                    return getattr(dm, 'connected_device', None)
        except Exception:
            pass
        return None

    def open_configuration(self):
        self.interface_action_base_plugin.do_user_config(self.gui)

    def _get_selected_book_ids(self):
        rows = self.gui.library_view.selectionModel().selectedRows()
        if not rows:
            error_dialog(
                self.gui,
                'No Books Selected',
                'Select one or more books in your Calibre library first.',
                show=True,
            )
            return None
        return [self.gui.library_view.model().id(r) for r in rows]

    def _validate_source_column(self, db):
        source_col = prefs['source_column']
        field_keys = set(db.new_api.fields.keys())
        if source_col not in field_keys:
            available = ', '.join(sorted(k for k in field_keys if k.startswith('#') or k in ('tags', 'series')))
            error_dialog(
                self.gui,
                'Column Not Found',
                f'Column "{source_col}" does not exist in this Calibre library.\n\n'
                f'Available multi-value/custom columns: {available}',
                show=True,
            )
            return None
        return source_col

    def _build_stream_with_fallback(self, db, source_col, book_ids, live_paths, prefer_only_on_device):
        only_on_dev = bool(prefer_only_on_device and live_paths)
        content, stats = build_collections_stream(
            db=db,
            source_column=source_col,
            delimiter=prefs['delimiter'],
            path_template=prefs['path_template'],
            stream_format=prefs['stream_format'],
            book_ids=book_ids,
            live_device_paths=live_paths if live_paths else None,
            only_on_device=only_on_dev,
        )
        used_template_fallback = False
        if only_on_dev and stats['books_included'] == 0:
            # If 0 tagged books matched live device paths, fall back to exporting all tagged library books
            fb_content, fb_stats = build_collections_stream(
                db=db,
                source_column=source_col,
                delimiter=prefs['delimiter'],
                path_template=prefs['path_template'],
                stream_format=prefs['stream_format'],
                book_ids=book_ids,
                live_device_paths=live_paths if live_paths else None,
                only_on_device=False,
            )
            if fb_stats['books_included'] > 0:
                content, stats = fb_content, fb_stats
                used_template_fallback = True
        return content, stats, used_template_fallback

    def sync_to_connected_device(self):
        self._run_device_sync(book_ids=None)

    def sync_selected_to_device(self):
        book_ids = self._get_selected_book_ids()
        if book_ids is not None:
            self._run_device_sync(book_ids=book_ids)

    def export_to_folder(self):
        self._run_folder_export(book_ids=None)

    def export_selected_books_to_folder(self):
        book_ids = self._get_selected_book_ids()
        if book_ids is not None:
            self._run_folder_export(book_ids=book_ids)

    def _run_device_sync(self, book_ids=None):
        db = self.gui.current_db
        source_col = self._validate_source_column(db)
        if not source_col:
            return

        dev = self._get_connected_device()
        live_paths = collect_live_device_book_paths(self.gui, db) if prefs['use_live_device_paths'] else None

        # Case 1: Mounted USB / SD Card device with a local filesystem prefix (_main_prefix)
        main_prefix = getattr(dev, '_main_prefix', None) if dev is not None else None
        if main_prefix and os.path.isdir(main_prefix):
            content, stats, _ = self._build_stream_with_fallback(
                db=db,
                source_col=source_col,
                book_ids=book_ids,
                live_paths=live_paths,
                prefer_only_on_device=prefs['only_on_device'],
            )
            try:
                written_path = write_collections_file(
                    root_folder=main_prefix,
                    relative_output_path=prefs['relative_output_path'],
                    content=content,
                )
            except Exception as exc:
                return error_dialog(
                    self.gui,
                    'Device Sync Failed',
                    f'Could not write collections file to mounted device:\n{exc}',
                    show=True,
                )
            return info_dialog(
                self.gui,
                'CrossPoint Collections Synced',
                f'Synced {stats["total_memberships"]} collection entries across '
                f'{stats["unique_collections"]} collections ({stats["books_included"]} books).\n\n'
                f'Written directly to connected device: {written_path}',
                show=True,
            )

        # Case 2: Official CrossPoint Reader wireless Calibre plugin (or live CrossPoint Wi-Fi server)
        wireless_params = resolve_wireless_connection_params(connected_device=dev)
        if not wireless_params:
            return error_dialog(
                self.gui,
                'No CrossPoint Device Connected',
                'Calibre could not reach your Xteink X4 / X3 over Wi-Fi.\n\n'
                '• For wireless sync: Open File Transfer -> Calibre Wireless on your X4/X3 and wait '
                'for it to show its IP address.\n'
                '• For SD card export: Open the CrossPoint Collections dropdown menu and click '
                '"Save Collections to Folder / SD Card..." (select the SD card ROOT drive, not .crosspoint, '
                'and power-cycle/restart the X4 after reinserting the SD card).',
                show=True,
            )

        if prefs['use_live_device_paths'] and not live_paths:
            remote_lpaths = fetch_remote_book_lpaths(wireless_params['host'])
            if remote_lpaths:
                live_paths = collect_live_device_book_paths(self.gui, db, remote_lpaths=remote_lpaths)

        content, stats, used_fallback = self._build_stream_with_fallback(
            db=db,
            source_col=source_col,
            book_ids=book_ids,
            live_paths=live_paths,
            prefer_only_on_device=prefs['only_on_device'],
        )

        rel_out = prefs['relative_output_path']
        host_label = f'{wireless_params["host"]}:{wireless_params["port"]}'
        model_label = wireless_params.get('model') or 'CrossPoint Reader'
        extra_note = ''
        if stats['books_included'] == 0:
            extra_note = (
                f'\n\nNote: 0 books had values in column "{source_col}". '
                f'Add collection names to "{source_col}" or pick another column in Configure Settings.'
            )
        elif used_fallback:
            extra_note = (
                '\n\nNote: Used template SD paths because no tagged books matched the live device list yet.'
            )

        # Queue on Calibre's serialized device job thread so it waits cleanly behind any active book uploads
        dm = getattr(self.gui, 'device_manager', None)
        if dm is not None and hasattr(dm, 'create_job'):
            def _on_job_done(job):
                if getattr(job, 'failed', False):
                    return self.gui.job_exception(job, dialog_title='CrossPoint Collections Sync Failed')
                remote_dest = job.result or ('/' + rel_out.lstrip('/'))
                self.gui.status_bar.show_message(
                    f'Synced {stats["unique_collections"]} collections ({stats["books_included"]} books) '
                    f'to {model_label} ({remote_dest})',
                    6000,
                )
                info_dialog(
                    self.gui,
                    'CrossPoint Collections Synced & Verified',
                    f'Wirelessly synced {stats["total_memberships"]} collection entries across '
                    f'{stats["unique_collections"]} collections ({stats["books_included"]} books, '
                    f'{stats["matched_live_count"]} matched directly to on-device paths).\n\n'
                    f'Device: {model_label} ({host_label})\n'
                    f'Saved to: {remote_dest}\n'
                    f'Press Back/Exit on your X4 File Transfer screen to reboot and open Collections.{extra_note}',
                    show=True,
                )

            dm.create_job(
                _wireless_upload_job,
                _on_job_done,
                description=f'Syncing CrossPoint Collections to {model_label}',
                args=[wireless_params, rel_out, content],
            )
            self.gui.status_bar.show_message(f'Queued CrossPoint Collections sync to {model_label}...', 4000)
            return

        # Direct fallback if device_manager.create_job is unavailable
        try:
            remote_dest = upload_collections_wireless(wireless_params, rel_out, content)
        except Exception as exc:
            return error_dialog(
                self.gui,
                'Wireless Sync Failed',
                f'Could not upload collections to {host_label}:\n{exc}',
                show=True,
            )

        info_dialog(
            self.gui,
            'CrossPoint Collections Synced & Verified',
            f'Wirelessly synced {stats["total_memberships"]} collection entries across '
            f'{stats["unique_collections"]} collections ({stats["books_included"]} books).\n\n'
            f'Device: {model_label} ({host_label})\n'
            f'Saved to: {remote_dest}\n'
            f'Press Back/Exit on your X4 File Transfer screen to reboot and open Collections.{extra_note}',
            show=True,
        )

    def _detect_default_root(self):
        dev = self._get_connected_device()
        if dev is not None and getattr(dev, '_main_prefix', None):
            return dev._main_prefix
        return os.path.expanduser('~')

    def _run_folder_export(self, book_ids=None):
        db = self.gui.current_db
        source_col = self._validate_source_column(db)
        if not source_col:
            return

        start_dir = self._detect_default_root()
        target_root = QFileDialog.getExistingDirectory(
            self.gui,
            'Select CrossPoint SD Card Root Drive (or .crosspoint Folder)',
            start_dir,
        )
        if not target_root:
            return

        live_paths = collect_live_device_book_paths(self.gui, db) if prefs['use_live_device_paths'] else None

        try:
            content, stats = build_collections_stream(
                db=db,
                source_column=source_col,
                delimiter=prefs['delimiter'],
                path_template=prefs['path_template'],
                stream_format=prefs['stream_format'],
                book_ids=book_ids,
                live_device_paths=live_paths if live_paths else None,
                only_on_device=False,
            )
            written_path = write_collections_file(
                root_folder=target_root,
                relative_output_path=prefs['relative_output_path'],
                content=content,
            )
        except Exception as exc:
            return error_dialog(
                self.gui,
                'Save to Folder Failed',
                f'Could not write CrossPoint collections file:\n{exc}',
                show=True,
            )

        info_dialog(
            self.gui,
            'CrossPoint Collections Saved',
            f'Wrote {stats["total_memberships"]} collection entries across '
            f'{stats["unique_collections"]} collections ({stats["books_included"]} books).\n\n'
            f'Saved to: {written_path}\n\n'
            f'Important: Safely eject the SD card and restart/power-cycle your X4 after reinserting '
            f'the card (CrossPoint caches SD directory sectors in RAM until reboot).',
            show=True,
        )
