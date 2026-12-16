#!/usr/bin/env python
# -*- coding: utf-8 -*-

from qt.core import (
    QWidget, QVBoxLayout, QFormLayout, QLineEdit,
    QComboBox, QCheckBox, QLabel
)
from calibre.utils.config import JSONConfig

prefs = JSONConfig('plugins/crosspoint_collections')
prefs.defaults['source_column'] = "#collections"
prefs.defaults['delimiter'] = ","
prefs.defaults['path_template'] = "/Books/{author_sort}/{title} - {authors}.epub"
prefs.defaults['relative_output_path'] = ".crosspoint/collections.jsonl"
prefs.defaults['stream_format'] = "jsonl"
prefs.defaults['only_on_device'] = True
prefs.defaults['use_live_device_paths'] = True


class ConfigWidget(QWidget):
    def __init__(self):
        super().__init__()
        layout = QVBoxLayout(self)
        form = QFormLayout()

        self.col_edit = QLineEdit(prefs['source_column'])
        self.col_edit.setPlaceholderText('#collections, #shelves, or tags')
        form.addRow('Calibre Column Lookup Name:', self.col_edit)

        self.delim_edit = QLineEdit(prefs['delimiter'])
        self.delim_edit.setMaxLength(4)
        form.addRow('Multi-Collection Delimiter:', self.delim_edit)

        self.tpl_edit = QLineEdit(prefs['path_template'])
        form.addRow('Fallback Folder Export Path Template:', self.tpl_edit)

        self.out_edit = QLineEdit(prefs['relative_output_path'])
        form.addRow('Output Path on Device / SD Card:', self.out_edit)

        self.fmt_combo = QComboBox()
        self.fmt_combo.addItems(['tsv', 'jsonl'])
        idx = self.fmt_combo.findText(prefs['stream_format'])
        if idx >= 0:
            self.fmt_combo.setCurrentIndex(idx)
        form.addRow('Stream File Format:', self.fmt_combo)

        self.live_paths_cb = QCheckBox(
            'Use exact on-device file paths from connected CrossPoint Reader (recommended)'
        )
        self.live_paths_cb.setChecked(bool(prefs['use_live_device_paths']))
        form.addRow('', self.live_paths_cb)

        self.on_device_cb = QCheckBox(
            'When syncing to a connected device, prefer books currently on the device'
        )
        self.on_device_cb.setChecked(bool(prefs['only_on_device']))
        form.addRow('', self.on_device_cb)

        layout.addLayout(form)
        hint = QLabel(
            'Tip: Keep Output Path set to ".crosspoint/collections.tsv" to match CrossPoint firmware. '
            'When your Xteink X4/X3 is connected via the CrossPoint Reader wireless plugin, exact SD '
            'card book paths are read from the device and the uploaded file is verified directly on the SD card.'
        )
        hint.setWordWrap(True)
        layout.addWidget(hint)

    def save_settings(self):
        prefs['source_column'] = self.col_edit.text().strip() or '#collections'
        prefs['delimiter'] = self.delim_edit.text() or ','
        prefs['path_template'] = self.tpl_edit.text().strip() or '/Books/{author_sort}/{title} - {authors}.epub'
        prefs['relative_output_path'] = self.out_edit.text().strip().lstrip('/\\') or '.crosspoint/collections.tsv'
        prefs['stream_format'] = self.fmt_combo.currentText()
        prefs['use_live_device_paths'] = self.live_paths_cb.isChecked()
        prefs['only_on_device'] = self.on_device_cb.isChecked()
