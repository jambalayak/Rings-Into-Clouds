#!/usr/bin/env python3
"""Rank linked native allocations without changing firmware."""
import argparse, json, re
from pathlib import Path
from compile_reference import symbol

def main(root):
    report=json.loads((root/'build/stage13j/verification.json').read_text())
    candidates=list((root/'build').rglob('app.sym'))
    assert candidates, 'native symbol table missing'
    path=max(candidates,key=lambda p:p.stat().st_mtime_ns)
    syms=path.read_text()
    ram_end=symbol(syms,'_bss_end')
    pool_start=symbol(syms,'_pool_start')
    pool_end=symbol(syms,'_pool_end')
    assert 98304-(ram_end-0x01C08000)==report['ram_free']
    assert 344064-(pool_end-pool_start)==report['pool_free']
    groups={}
    for name,lo,hi in [('ram',0x01C08000,ram_end),('pool',pool_start,pool_end)]:
        rows=[]
        for line in syms.splitlines():
            m=re.match(r'^([0-9a-fA-F]+)\s+.*?\s+(\.[\w.]+)\s+([0-9a-fA-F]+)\s+(.+)$',line)
            if not m: continue
            addr,section,size,label=m.groups()
            addr,size=int(addr,16),int(size,16)
            if size and lo<=addr and addr+size<=hi:
                rows.append(dict(address=hex(addr),section=section,bytes=size,symbol=label))
        rows.sort(key=lambda x:-x['bytes'])
        assert rows, name
        groups[name]=rows
        print(name, 'largest allocations:',json.dumps(rows[:30],indent=2))
    out=root/'build/stage13m';out.mkdir(parents=True,exist_ok=True)
    (out/'memory.json').write_text(json.dumps(dict(baseline=report,regions=groups),indent=2)+'\n')
    (out/'app.sym').write_text(syms)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference)
