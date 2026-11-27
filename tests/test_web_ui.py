"""Exercise the embedded page against a simulated DOM and device API."""

from pathlib import Path
import shutil
import subprocess

import pytest


def test_embedded_web_ui():
    node = shutil.which("node")
    if node is None:
        pytest.skip("Node.js is unavailable; embedded UI fixture requires Node")
    root = Path(__file__).resolve().parents[1]
    result = subprocess.run(
        [node, str(root / "firmware" / "test" / "web_ui_test.cjs")],
        cwd=root,
        capture_output=True,
        text=True,
        timeout=30,
        check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr
