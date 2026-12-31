#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13A foundation: eight A/B objects, preserving the original two."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import sys


def replace(path, old, new):
    s = path.read_text()
    assert s.count(old) == 1, (path, old, s.count(old))
    path.write_text(s.replace(old, new))


def apply(root):
    replace(root / "firmware/sys/fw.h", "#define FW_STORE_SLOTS 2u",
            "#define FW_STORE_SLOTS 8u")
    storage = root / "firmware/sys/storage.c"
    replace(storage, "return ST_BASE + obj * 2u * ST_SECTOR + copy * ST_SECTOR;",
            """/* Object 0/1 retain their exact legacy addresses and header IDs.
     * New pairs occupy EA000..F5FFF, within USR and FL_USR4.
     * F6000 and FB000 remain untouched. Do not move the legacy pairs. */
    if (obj < 2u)
        return ST_BASE + obj * 2u * ST_SECTOR + copy * ST_SECTOR;
    return 0xEA000u + (obj - 2u) * 2u * ST_SECTOR + copy * ST_SECTOR;""")
    t = root / "host/storage_test.c"
    replace(t, "off >= 0xF7000u && off < 0xFB000u",
            "((off >= 0xEA000u && off < 0xF6000u) || (off >= 0xF7000u && off < 0xFB000u))")
    replace(t, "off >= 0xF7000u && off + n <= 0xFB000u",
            "((off >= 0xEA000u && off + n <= 0xF6000u) || (off >= 0xF7000u && off + n <= 0xFB000u))")
    replace(t, 'assert(st_save(2, a, sizeof a) == -1);', r"""
    assert(st_sector(0,0)==0xF7000u && st_sector(0,1)==0xF8000u);
    assert(st_sector(1,0)==0xF9000u && st_sector(1,1)==0xFA000u);
    assert(st_save(FW_STORE_SLOTS, a, sizeof a) == -1);
    /* Preserve original records and verify all eight banks at full capacity.
       Inject a torn write at every payload page and the commit header. */
    static uint8_t original[FW_STORE_MAX], changed[FW_STORE_MAX], check[FW_STORE_MAX];
    for (unsigned slot=0; slot<FW_STORE_SLOTS; ++slot) {
        for (unsigned i=0; i<FW_STORE_MAX; ++i) {
            original[i]=(uint8_t)(slot*23u+i);
            changed[i]=(uint8_t)~original[i];
        }
        assert(st_save(slot,original,sizeof original)==0);
        for (int cut=0; cut<=15; ++cut) {
            fail_after=cut;
            assert(st_save(slot,changed,sizeof changed)!=0);
            fail_after=-1;
            assert(st_load(slot,check,sizeof check)==sizeof original);
            assert(!memcmp(original,check,sizeof original));
        }
        assert(st_save(slot,changed,sizeof changed)==0);
        assert(st_load(slot,check,sizeof check)==sizeof changed);
        assert(!memcmp(changed,check,sizeof changed));
    }
    for (unsigned slot=0; slot<FW_STORE_SLOTS; ++slot) {
        assert(st_load(slot,check,sizeof check)==sizeof check);
        for (unsigned i=0; i<sizeof check; ++i)
            assert(check[i]==(uint8_t)~(uint8_t)(slot*23u+i));
    }
    for (unsigned i=0;i<sizeof flash;i++) {
        if ((i>=0xEA000u && i<0xF6000u) || (i>=0xF7000u && i<0xFB000u)) continue;
        assert(flash[i]==0xFFu);
    }
    puts("eight banks / sixteen project slots: isolated, all torn writes preserved");""")


def main(root):
    prev = json.loads((root / "build/stage12s/layout.json").read_text())
    assert prev["app_sha256"] == "cd83aaf9d1c13b50992d5b0639b0c85a74403462599950200c4460b9ecccc41e"
    apply(root)
    subprocess.run([sys.executable, "tools/sim.py", "--test"], cwd=root, check=True)
    spec = importlib.util.spec_from_file_location("build", root / "tools/build.py")
    build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build)
    build.set_app("locus"); build.set_fs("48")
    build.PRODUCT = "FM-1_902"; build.VERSION = "0.2"; build.fm1pkg_make.SDK = None
    img, syms, dis, rt, headers = build.build_app()
    errors, _ = build.check(img, syms, dis, rt, headers)
    errors += build.mmio_check()
    assert not errors, errors
    from compile_reference import symbol
    ram = 98304 - (symbol(syms, "_bss_end") - 0x01C08000)
    pool = 344064 - (symbol(syms, "_pool_end") - symbol(syms, "_pool_start"))
    assert ram >= 4096 and pool >= 8192
    dest = root / "build/stage13a"
    dest.mkdir(parents=True, exist_ok=True)
    report = dict(ram_free=ram, pool_free=pool, flash_free=build.APP_SLOT-len(img),
                  app_sha256=hashlib.sha256(img).hexdigest(),
                  objects=8, potential_user_slots=16, legacy_addresses_preserved=True,
                  library_ui_implemented=False, factory_presets_implemented=False)
    (dest / "storage.json").write_text(json.dumps(report, indent=2)+"\n")
    print(report)
    assert not list(build.OUT.rglob("*.fwsc"))


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("reference", type=Path)
    args = p.parse_args()
    main(args.reference.resolve())
