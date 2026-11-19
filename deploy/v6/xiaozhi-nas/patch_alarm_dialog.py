#!/usr/bin/env python3
"""Patch the verified learning voice connection with per-connection alarm dialogue."""

import ast
import hashlib
from pathlib import Path
import sys


EXPECTED_SHA256 = "226ba043499e75a2435612e22b757a342894804fb545f7d98a34df74e4ab01b7"
REPLACEMENTS = (
    (
        "from core.utils.claw4_timer_voice import classify as classify_timer",
        "from core.utils.claw4_timer_voice import AlarmDialogue",
    ),
    (
        "        timer_request = classify_timer(query) if depth == 0 and learning_request is None else None",
        "        if depth == 0 and not hasattr(self, '_claw4_alarm_dialogue'):\n"
        "            self._claw4_alarm_dialogue = AlarmDialogue()\n"
        "        if learning_request is not None:\n"
        "            self._claw4_alarm_dialogue.cancel()\n"
        "        timer_request = (self._claw4_alarm_dialogue.classify(query)\n"
        "                         if depth == 0 and learning_request is None else None)",
    ),
)


def patch(path):
    original = path.read_bytes()
    if hashlib.sha256(original).hexdigest() != EXPECTED_SHA256:
        raise ValueError("learning voice connection source SHA-256 mismatch")
    source = original.decode("utf-8")
    for before, after in REPLACEMENTS:
        if source.count(before) != 1:
            raise ValueError("alarm dialogue connection anchor mismatch")
        source = source.replace(before, after, 1)
    ast.parse(source)
    path.write_bytes(source.encode("utf-8"))


if __name__ == "__main__":
    patch(Path(sys.argv[1]))
