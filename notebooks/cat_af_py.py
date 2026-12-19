# Copyright 2026 Timothy Place
"""The notebooks' bridge to cat-af's shipping C++: its C ABI (capi/cat_af_c.h), bound by catenae's
bridge (catenae's notebooks/catenae_py.py) under the prefix cat_af_c_.

    import cat_af_py as cat_af
    lib = cat_af.load()                   # build/capi/libcat_af_c.so, built here if it is missing
    call = lib.chain("echo_path")         # its shipped configuration, reset
    y = call.process(x, block=256)        # x: frames x channels, in calls of 256 frames
    loop = lib.chain("feedback")
    loop.send("begin_soundcheck")         # an event, between calls

CAT_AF_C_LIBRARY names another build of the shared target. catenae's scripts/notebooks.py runs
these notebooks with --root naming this tree, catenae's notebooks/ on the kernel's path.
"""
from __future__ import annotations

import os
import pathlib
import platform
import subprocess

import catenae_py
from catenae_py import CatenaeError, Library, agrees, bounded

__all__ = ["CatenaeError", "Library", "agrees", "bounded", "library_path", "load"]

ROOT = pathlib.Path(__file__).resolve().parents[1]


def library_path() -> pathlib.Path:
    """The shared target: CAT_AF_C_LIBRARY, or this tree's build/capi, built here if missing."""
    named = os.environ.get("CAT_AF_C_LIBRARY")
    if named:
        return pathlib.Path(named)
    suffix = {"Darwin": ".dylib", "Windows": ".dll"}.get(platform.system(), ".so")
    path = ROOT / "build" / "capi" / f"libcat_af_c{suffix}"
    if not path.exists():
        subprocess.run(
            ["cmake", "-S", str(ROOT), "-B", str(ROOT / "build"), "-DCMAKE_BUILD_TYPE=Release"],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        subprocess.run(["cmake", "--build", str(ROOT / "build"), "--target", "cat_af_c", "-j"], check=True)
    return path


def load(path: os.PathLike | str | None = None) -> Library:
    """cat-af's shared target, its entries bound by catenae's bridge."""
    return catenae_py.load(path or library_path(), prefix="cat_af_c_")
