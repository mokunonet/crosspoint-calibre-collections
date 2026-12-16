#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
CrossPoint Collections Exporter — Calibre Interface Plugin (v1.2.1)
Syncs overlapping book collections from any selected Calibre column directly to a
connected CrossPoint X4 / X3 (via the official CrossPoint Reader wireless device
plugin or USB/SD mount), with live on-device SD verification and a separate dropdown
option to save to any folder.
"""

from calibre.customize import InterfaceActionBase


class CrossPointCollectionsPlugin(InterfaceActionBase):
    name = 'CrossPoint Collections Exporter'
    description = (
        'Syncs /.crosspoint/collections.jsonl directly to a connected CrossPoint X4/X3 '
        '(via CrossPoint Reader wireless plugin or SD mount) or saves to a local folder.'
    )
    supported_platforms = ['windows', 'osx', 'linux']
    author = 'CrossPoint Collections Studio'
    version = (1, 2, 1)
    minimum_calibre_version = (6, 0, 0)

    actual_plugin = 'calibre_plugins.crosspoint_collections.ui:CrossPointCollectionsAction'

    def is_customizable(self):
        return True

    def config_widget(self):
        from calibre_plugins.crosspoint_collections.config import ConfigWidget
        return ConfigWidget()

    def save_settings(self, config_widget):
        config_widget.save_settings()
