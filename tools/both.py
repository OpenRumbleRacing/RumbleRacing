#!/usr/bin/env python3
"""Check both versions after an edit: builds what changed, prints what no longer matches and what newly does.

    tools/both.py [-j JOBS]

Runs tools/quick.py for the prototype and the release.  `make match` stays the check that counts.
"""
import os
import subprocess
import sys

quick = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'quick.py')] + sys.argv[1:]
for version in 'proto', 'release':
    print('--', version, flush=True)
    subprocess.run(quick, env=dict(os.environ, VERSION=version), stdin=subprocess.DEVNULL)
