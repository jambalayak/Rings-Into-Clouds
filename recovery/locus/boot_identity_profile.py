#!/usr/bin/env python3
"""Stage 10B: static pre-init RESONANT SKY splash; no DSP or boot timing changes."""
import argparse
import base64
import hashlib
from pathlib import Path
import wet_dry_profile as prev
sky=prev.sky
rep=sky.replace
NAME="firmware/apps/locus/name.txt"
LOGO="firmware/apps/locus/logo.png"
GEN="tools/gen_logo.py"
LOGO_SHA="abeae309d000a9d3e82dd5dacd1b9fd91d99b23cdb590ddb1fe0efd4cf6647be"

def expected(root):
    files=prev.expected(root)
    git=sky.stage1.git
    files[NAME]=rep(git(root,"show",f"HEAD:{NAME}"),"LOCUS\n","RESONANT SKY\n")
    # Full-screen original art has no black border to blend into. Preserve its
    # dark petrol RGB565 colours instead of crushing them to black.
    files[GEN]=rep(git(root,"show",f"HEAD:{GEN}"),"BLACK_BELOW = 28","BLACK_BELOW = 0")
    asset=(Path(__file__).parent/"ui/boot_logo_png.b64").read_text()
    png=base64.b64decode("".join(asset.split()),validate=True)
    assert hashlib.sha256(png).hexdigest()==LOGO_SHA
    files[LOGO]=png
    return files

def verify(root,apply=False):
    if apply:
        prev.verify(root)
        assert not (root/LOGO).exists(),"unexpected upstream splash"
        for path,data in expected(root).items():(root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    git=sky.stage1.git
    storage=sky.storage
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())
    assert tracked==(set(files)-{LOGO})|{storage.PATH},tracked
    untracked=set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host").decode().splitlines())
    assert untracked<={LOGO},untracked
    # No runtime or engine data changed from the approved Stage 9L overlay.
    baseline=prev.expected(root)
    assert all(files[path]==data for path,data in baseline.items())

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)
