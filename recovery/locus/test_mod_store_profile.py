#!/usr/bin/env python3
"""Regression of actual four-slot storage, record migration, and default audio."""
from pathlib import Path
import sys
import mod_store_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
def main(root):
    s.verify(root)
    v=s.expected(root);b=s.prev.expected(root)
    work=root/"build/rs-mod-store";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
    probe=b"""
static void seed_v2(unsigned n)
{
    static bank_v2_t old;
    memset(&old,0,sizeof old);
    old.magic=BANK_MAGIC_V2;old.size=sizeof old;old.epoch=n+10u;old.valid=3;old.active=1;
    for(unsigned i=0;i<2;i++){
        unsigned slot=2*n+i;
        project_v2_t* p=&old.p[i];
        capture_core(&p->core);
        p->core.ls[LS_BPM]=100+slot;
        p->core.le[LP_RES_BRIGHT]=300+slot;
        p->orb[OP_BIAS]=400+slot;
        p->rev=1;p->send=100+slot;p->decay=500;
        p->kit=2;p->volume=800;p->drum_send=200+slot;p->clock=0;
        p->drums[7][31]=(uint8_t)(1u<<slot);
    }
    assert(!fw_store_save(n,&old,sizeof old));
}
static void migration_test(void)
{
    memset(host_store_len,0,sizeof host_store_len);
    project_active=-1;project_epoch=0;project_slot=0;
    mod_defaults(&mod_ui);mod_dirty=1;
    seed_v2(0);seed_v2(1);
    project_scan();
    assert(project_occupied==15&&host_store_len[0]==sizeof(bank_v2_t)&&host_store_len[1]==sizeof(bank_v2_t));
    project_load();
    assert(project_active==3&&ls_param[LS_BPM]==103&&le_param[LP_RES_BRIGHT]==303);
    assert(orb_param[OP_BIAS]==403&&le_master_amount==103&&le_drum_send==203&&ls_drums[7][31]==8);
    assert(!mod_ui.count);
    /* Save a routed project into old bank zero; sibling V2 record survives. */
    project_slot=0;
    mod_ui.attack=333;mod_ui.release=1234;mod_ui.count=2;
    mod_ui.lfo[2].increment=42950u*123u;
    mod_ui.route[0]=(le_mod_route_t){8,2,75};
    mod_ui.route[1]=(le_mod_route_t){6,7,-40};
    mod_dirty=1;
    ls_param[LS_BPM]=155;
    assert(project_save()&&host_store_len[0]==sizeof(bank_t));
    project_slot=1;assert(project_load_slot());
    assert(!mod_ui.count&&ls_param[LS_BPM]==101&&le_param[LP_RES_BRIGHT]==301&&ls_drums[7][31]==2);
    project_slot=0;assert(project_load_slot());
    assert(mod_ui.count==2&&mod_ui.attack==333&&mod_ui.release==1234&&mod_ui.route[1].amount==-40);
    assert(mod_ui.lfo[2].increment==42950u*123u&&ls_param[LS_BPM]==155);
    /* Second bank migrates independently and preserves both old slots. */
    project_slot=2;assert(project_load_slot());
    assert(!mod_ui.count&&ls_param[LS_BPM]==102&&ls_drums[7][31]==4&&host_store_len[1]==sizeof(bank_t));
    project_slot=3;assert(project_load_slot());
    assert(!mod_ui.count&&ls_param[LS_BPM]==103&&ls_drums[7][31]==8);
    project_slot=0;assert(project_load_slot());
    mod_defaults(&mod_ui);project_active=-1;project_epoch=0;project_load();
    assert(project_active==0&&mod_ui.count==2&&mod_ui.attack==333&&mod_ui.route[0].source==8);
    /* Invalid route data must not be exposed as a saved/recallable preset.
       Preserve the unaffected sibling and reject without modifying live state. */
    read_bank(0);bank.p[0].mod.route[1]=bank.p[0].mod.route[0];
    assert(!fw_store_save(0,&bank,sizeof bank));
    project_scan();assert(project_occupied==14);
    project_slot=0;assert(!project_load_slot()&&mod_ui.count==2);
    project_slot=1;assert(project_load_slot()&&!mod_ui.count);
    printf("PASS V2 migration all four slots, V3 modulation recall, siblings, restart, invalid route; bank %zu -> %zu bytes\\n",sizeof(bank_v2_t),sizeof(bank_t));
}
"""
    try:
        for label,files in (("base",b),("store",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext).read_bytes()
                z=(work/f"store-{name}").with_suffix(ext).read_bytes()
                assert a and a==z,(name,ext)
        print("PASS exact default audio after modulation preset migration")
        src=original.replace(b"static uint32_t host_store_len[FW_STORE_SLOTS];",b"static uint32_t host_store_len[FW_STORE_SLOTS];\nstatic int host_fail_write,host_bad_read;")
        src=src.replace(b"    memcpy(dst, host_store[slot], n);",b"    memcpy(dst, host_store[slot], n);\n    if(host_bad_read&&n){((uint8_t*)dst)[n-1]^=1;host_bad_read=0;}")
        src=src.replace(b"    memcpy(host_store[slot], src, len);",b"    if(host_fail_write==1){host_fail_write=0;return -1;}\n    if(host_fail_write==2){host_fail_write=0;host_bad_read=1;}\n    memcpy(host_store[slot], src, len);")
        fixture=(Path(__file__).parent/"presets/host_test.inc").read_bytes()
        src=src.replace(b"static int host_command(char *line)",fixture+probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    preset_test();\n    migration_test();\n    while")
        assert b"migration_test();" in src
        host.write_bytes(src)
        d.build(root,root/s.sky.ENGINE,v[s.sky.ENGINE],work)
    finally:
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
