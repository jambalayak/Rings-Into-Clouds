#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Content-verified, clean source checkpoint and fast baseline replay.

The checkpoint is produced ONLY after the complete Stage 13T clean suite
and independently validated package. Never cache native/host object files.
"""
import argparse,hashlib,json,os,stat,subprocess,sys,tarfile
from pathlib import Path,PurePosixPath
UPSTREAM="c76385794448a1f688e302674468ca41469696dd"
LOADER="42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"

def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024),b''):h.update(chunk)
    return h.hexdigest()
def canonical(v):return json.dumps(v,sort_keys=True,separators=(',',':')).encode()
def safe(name):
    p=PurePosixPath(name)
    assert name and not p.is_absolute() and '..' not in p.parts and str(p)==name,name
    return p
def source_files(root):
    skip={'.git','build','__pycache__','.pytest_cache','.venv'}
    for parent,dirs,files in os.walk(root,followlinks=False):
        dirs[:]=sorted(d for d in dirs if d not in skip)
        for d in dirs:assert not (Path(parent)/d).is_symlink(),("source symlink dir",d)
        for f in sorted(files):
            if f.endswith(('.pyc','.pyo')):continue
            p=Path(parent)/f
            assert p.is_file() and not p.is_symlink(),("nonregular source",p)
            yield p.relative_to(root).as_posix(),p
def fingerprint_toolchain():
    root=Path(os.environ['JIELI_TOOLCHAIN']).resolve(strict=True); rows={}
    for parent,dirs,files in os.walk(root,followlinks=False):
        for name in sorted(dirs+files):
            p=Path(parent)/name;key=p.relative_to(root).as_posix()
            if p.is_symlink():rows[key]=['link',os.readlink(p)]
            elif p.is_file():rows[key]=['file',digest(p),stat.S_IMODE(p.stat().st_mode)]
    assert rows and (root/'pi32v2/bin/clang').is_file()
    return hashlib.sha256(canonical(rows)).hexdigest()

def pcm(root,work,check=False):
    from stage13a_presets import build_host,run
    from stage13t_continuous_presets import LOAD,CHECK,DIAG,audio,replace
    host=root/'host/sim.c';raw=host.read_text();anchor='    if (str_eq(cmd, "rdeja"))'
    try:
        code=LOAD+(CHECK.replace('abort();',DIAG) if check else '')
        host.write_text(replace(raw,anchor,code+anchor));build_host(root,work)
        if check:
            try:out=run(root,['stage13tcheck']).stdout
            except subprocess.CalledProcessError as e:
                print(e.stdout or '',e.stderr or '',flush=True);raise
            assert 'STAGE13T PASS' in out,out
            print(out,flush=True)
        return [audio(root,work,i)['sha256'] for i in range(1,65)]
    finally:host.write_text(raw)

def capture(root,out):
    out.mkdir(parents=True,exist_ok=False)
    assert subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip()==UPSTREAM
    work=root/'build/stage13t'
    report=json.loads((work/'package-verification.json').read_text())
    integration=json.loads((work/'integration-verification.json').read_text())
    source=os.environ['GITHUB_SHA']
    assert report['source']==source and report['package_crc_checks'] and report['decoded_app_matches']
    assert report['preset_browser']['continuous_order'] and report['preset_browser']['exact_pcm_presets']==64
    assert report['ram_free']>=6004 and report['pool_free']>=10612
    assert digest(root/'build/app.bin')==report['app_sha256']
    assert digest(root/'build/loader/ota.bin')==LOADER
    assert digest(work/'RESONANT-SKY-stage13T.fwsc')==report['package_sha256']
    baseline=pcm(root,work)
    assert len(baseline)==64
    (out/'pcm.json').write_text(json.dumps(baseline)+'\n')
    sources=dict(source_files(root))
    # No stale binaries; only the verified immutable loader is carried.
    sources['build/loader/ota.bin']=root/'build/loader/ota.bin'
    files={'source/'+k:p for k,p in sources.items()}
    files.update({'evidence/pcm.json':out/'pcm.json','evidence/integration-verification.json':work/'integration-verification.json',
                  'evidence/package-verification.json':work/'package-verification.json'})
    rows={}
    archive=out/'source-checkpoint.tar.gz'
    with tarfile.open(archive,'w:gz',compresslevel=6) as tar:
        for name,p in sorted(files.items()):
            safe(name);mode=0o755 if p.stat().st_mode&0o111 else 0o644
            entry=tarfile.TarInfo(name);entry.size=p.stat().st_size;entry.mode=mode;entry.mtime=0
            with p.open('rb') as f:tar.addfile(entry,f)
            rows[name]={'sha256':digest(p),'bytes':entry.size,'mode':mode}
    manifest=dict(version=1,pipeline_commit=source,upstream_commit=UPSTREAM,
        archive_sha256=digest(archive),source_tree_sha256=hashlib.sha256(canonical(rows)).hexdigest(),
        toolchain_sha256=fingerprint_toolchain(),app_sha256=report['app_sha256'],
        package_sha256=report['package_sha256'],files=rows)
    mp=out/'source-checkpoint.json';mp.write_text(json.dumps(manifest,indent=2)+'\n')
    (out/'pcm.json').unlink()
    print('CHECKPOINT VERIFIED',json.dumps({k:v for k,v in manifest.items() if k!='files'}),flush=True)
    print('MANIFEST_SHA256',digest(mp),flush=True)
    if os.environ.get('GITHUB_OUTPUT'):
        with open(os.environ['GITHUB_OUTPUT'],'a') as f:
            for key,value in [('manifest_sha',digest(mp)),('toolchain_sha',manifest['toolchain_sha256']),('pipeline_commit',source)]:f.write(f'{key}={value}\n')

def restore(bundle,dest,expected_manifest,expected_pipeline):
    mp=bundle/'source-checkpoint.json'
    assert digest(mp)==expected_manifest,"wrong checkpoint manifest"
    m=json.loads(mp.read_text());assert m['version']==1 and m['pipeline_commit']==expected_pipeline and m['upstream_commit']==UPSTREAM
    rows=m['files'];assert hashlib.sha256(canonical(rows)).hexdigest()==m['source_tree_sha256']
    archive=bundle/'source-checkpoint.tar.gz';assert digest(archive)==m['archive_sha256']
    dest.mkdir(parents=True,exist_ok=False)
    seen=set()
    with tarfile.open(archive,'r:gz') as tar:
        for member in tar:
            n=member.name;parts=safe(n).parts
            assert n not in seen and n in rows and member.isfile() and parts[0] in ('source','evidence') and len(parts)>1,n
            row=rows[n];assert member.size==row['bytes'] and row['mode'] in (0o644,0o755)
            p=dest.joinpath(*parts);p.parent.mkdir(parents=True,exist_ok=True)
            with tar.extractfile(member) as f,p.open('xb') as o:
                import shutil;shutil.copyfileobj(f,o)
            assert digest(p)==row['sha256'],n
            p.chmod(row['mode']);seen.add(n)
    assert seen==set(rows)
    assert digest(dest/'source/build/loader/ota.bin')==LOADER
    assert not list((dest/'source').rglob('*.o')) and not list((dest/'source').rglob('*.fwsc'))
    (dest/'manifest.json').write_text(json.dumps(m,indent=2)+'\n')
    print('RESTORE PASS',len(seen),'verified source/evidence files',flush=True)

def replay(dest,out):
    from stage13m2_followup import native
    from stage13r_package import package_verified
    m=json.loads((dest/'manifest.json').read_text())
    assert fingerprint_toolchain()==m['toolchain_sha256'],"toolchain differs from verified checkpoint"
    root=dest/'source';evidence=dest/'evidence';out.mkdir(parents=True,exist_ok=False)
    before=json.loads((evidence/'pcm.json').read_text())
    after=pcm(root,out,check=True);assert before==after and len(after)==64,"checkpoint PCM changed"
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    base=json.loads((evidence/'package-verification.json').read_text())
    assert final['app_sha256']==m['app_sha256'],("native replay mismatch",final,base)
    assert final['ram_free']==base['ram_free'] and final['pool_free']==base['pool_free'] and final['flash_free']==base['flash_free']
    report=json.loads((evidence/'integration-verification.json').read_text())
    report['browser']['final']=final
    # Rebuild the package from the freshly linked native app and verified loader.
    # Keep this a replay artifact rather than a new user-facing firmware release.
    package_verified(root,out,report,name='RESONANT-SKY-stage13T-replay.fwsc')
    p=json.loads((out/'package-verification.json').read_text())
    assert p['package_sha256']==m['package_sha256'],("standalone replay mismatch",p['package_sha256'],m['package_sha256'])
    (out/'fast-verification.json').write_text(json.dumps(dict(exact_pcm_presets=64,continuous_browser=True,
        native_binary_exact=True,package_exact=True,final=final,baseline_pipeline=m['pipeline_commit']),indent=2)+'\n')
    print('FAST REPLAY PASS 64 exact PCM, continuous browser, native app and standalone firmware byte-exact',flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest='command',required=True)
    a=sub.add_parser('capture');a.add_argument('root',type=Path);a.add_argument('output',type=Path)
    a=sub.add_parser('restore');a.add_argument('bundle',type=Path);a.add_argument('destination',type=Path);a.add_argument('manifest_sha');a.add_argument('pipeline_commit')
    a=sub.add_parser('replay');a.add_argument('destination',type=Path);a.add_argument('output',type=Path)
    a=sub.add_parser('toolchain')
    x=p.parse_args()
    if x.command=='capture':capture(x.root.resolve(),x.output.resolve())
    elif x.command=='restore':restore(x.bundle.resolve(),x.destination.resolve(),x.manifest_sha,x.pipeline_commit)
    elif x.command=='replay':replay(x.destination.resolve(),x.output.resolve())
    else:print(fingerprint_toolchain())
