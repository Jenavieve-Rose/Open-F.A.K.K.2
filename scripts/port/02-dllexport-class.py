#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 3.2, error class "__declspec(dllexport) on a class":
# str.h declares "class __declspec( dllexport ) str", which no compiler but
# MSVC parses, so every file including it fails. The modules export only
# GetGameAPI / GetCGameAPI (cmake/Game.cmake hides the rest), so the
# attribute goes. The naked-assembly __declspec in q_math.c is chunk 3.4's.
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
import portlib

root = portlib.tree()
PATTERN = re.compile(r"\b(class|struct)\s+__declspec\s*\(\s*dllexport\s*\)\s+")
changed = [p for p in portlib.sources(root) if portlib.rewrite(p, lambda t: PATTERN.sub(r"\1 ", t))]
portlib.report("02-dllexport-class", changed)
