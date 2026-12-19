"""Pocket Hub: the Desktop Hub of Pocket Brain (Windows and Linux).

A local web page, served on 127.0.0.1 only, to see the reader and to plan
operations on it. The bench is simulated. Since 0.9.0 (Loop 024) one panel,
« My device » (mydevice.py), identifies and backs up the owner's real reader,
on the port they chose, after a plan and a typed phrase. Since 0.10.0 (Loop 025)
it can also install a verified firmware and restore a backup of the same reader,
only once the owner opened the write lock for this launch (D-072, proposed); and
« MCP / My device » reads the reader's notes over the home Wi-Fi, read-only,
simulated by default (D-074, proposed).
"""

__version__ = "0.10.0"
