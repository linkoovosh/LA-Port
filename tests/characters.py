"""Cross-check the importer and runtime without game assets."""
import errno,json,os,shutil
import hashlib
import struct
import zlib
from unittest.mock import patch
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools/characters'))
import pack
import installation
from installation import publish
import slot_contract
from gta6imp.name64 import name64
from gta6imp.autokit import joaat
from gta6imp.autofit import load_rig,REFERENCES

src = root / 'source/src'
assert '#include "slot_profiles.inc"' in (src/'characters/arms.inc').read_text()
assert '#include "characters/slot_kits.inc"' in (src/'imported.inc').read_text()
cpp = (src/'characters/slot_profiles.inc').read_text()
front = (src/'characters/slot_kits.inc').read_text()
slots=pack.slots()
assert [s['i'] for s in slots]==list(range(8))
assert len({k for s in slots for k in s['keys']+s['names']})==64
assert len({s['kit'] for s in slots})==8
with TemporaryDirectory() as tmp:
    d=Path(tmp)/"modmee_characters"
    d.mkdir()
    for i,s in enumerate(slots):
        assert joaat(s['stem'])==s['kit']
        base=s['stem']+'_whole'
        assert joaat(base)==s['mesh']
        assert s['names']==[name64(base+lod) for lod in ('','+hi','+lo')]
        assert f"0x{s['kit']:08x}u" in front
        line=next(line for line in cpp.splitlines() if s['stem'] in line)
        keys=s['names']+sorted(s['keys'])+[s['keys'][-1]]
        assert f"0x{s['kit']:08x}u" in line
        for key in keys:
            _,sep,line=line.partition(f'0x{key:016x}ULL')
            assert sep
        slot=d/str(i)
        (slot/'pack').mkdir(parents=True)
        (slot/'custom.txt').write_text('Test')
        try:pack.select(d,i)
        except ValueError:pass
        else:raise AssertionError('Selected an incomplete slot')
        ready=d/'ready'
        slot.rename(ready)
        mesh=ready/'kits/additem-arm3-f'
        mesh.mkdir(parents=True)
        lines=[f"kit {s['kit']:08x} {s['stem']}"]
        manifest={}
        for suffix in ('','+hi','+lo'):
            stem=base+suffix
            data=stem.encode()
            (mesh/(stem+'.zdd')).write_bytes(data)
            manifest[stem]=dict(bytes=len(data),sha256=hashlib.sha256(data).hexdigest())
            lines.append(f"file {stem}.zdd {len(data)}")
        (mesh/'additem.txt').write_text('\n'.join(lines))
        (mesh/'manifest.txt').write_text(json.dumps(manifest))
        (ready/'asked.txt').write_text('CUSTOM MODEL ATLAS')
        buf=bytearray(131328)
        buf[:4]=b'RDS5'
        buf[256:260]=b'ETPF'
        struct.pack_into('<5Q',buf,352,*sorted(s['keys']))
        (ready/'pack/variants.ttpf').write_bytes(buf)
        (ready/'pack/verified.txt').write_text(f"{len(buf)} {zlib.crc32(buf)} CUSTOM MODEL ATLAS")
        module=d/'character.bin'
        module.write_bytes(b'fixture')
        dest=d.parent/f'modmee_character_{i}.asi'
        prev=(d/'selected.txt').read_bytes() if i else None
        def check_rollback():
            assert not dest.exists() and not slot.exists() and ready.is_dir() and module.is_file()
            assert ((d/'selected.txt').read_bytes() if (d/'selected.txt').exists() else None)==prev
        installation.verify_assets(ready,s)  # --check has no installation or catalogue
        catalogue=ready/'modmee_people.txt'
        for contents in (None, "", "# comments only\n ; no names\n", " = Label"):
            if contents is not None: catalogue.write_text(contents)
            try: publish(ready,module,d,s)
            except ValueError as err: assert "catalogue" in str(err)
            else: raise AssertionError('Published slot without a usable character catalogue')
            check_rollback()
        catalogue.write_text("cs_test = Fixture\n")
        faults=[(installation,"select"),(installation.os,"fsync")]
        if installation.os.name!="nt": faults.append((installation.os,"link"))
        for target,method in faults:
            with patch.object(target,method,side_effect=OSError("busy")):
                try: publish(ready,module,d,s)
                except OSError:pass
                else:raise AssertionError('Publication fault ignored')
                check_rollback()
        dest.write_bytes(b'previous')
        try:publish(ready,module,d,s)
        except ValueError:pass
        else:raise AssertionError('Existing module replaced')
        assert dest.read_bytes()==b'previous' and not slot.exists()
        dest.unlink()
        publish(ready,module,d,s)
        for path in [*(slot/'kits/additem-arm3-f').glob('*.zdd'),slot/'pack/variants.ttpf',slot/'pack/verified.txt',slot/'kits/additem-arm3-f/additem.txt']:
            original=path.read_bytes()
            path.write_bytes(bytes([original[0]^1])+original[1:])
            try:pack.select(d,i)
            except ValueError:pass
            else:raise AssertionError(f'Changed input accepted {path.name}')
            path.write_bytes(original)
        metadata=slot/'kits/additem-arm3-f/manifest.txt'
        original=metadata.read_bytes()
        for changes in (dict(bytes=float(len(base))),dict(joaat_at=-1),dict(joaat_at=len(base)),
                        dict(joaat_at=False),dict(name="unknown")):
            altered={**manifest,base:{**manifest[base],**changes}}
            metadata.write_text(json.dumps(altered))
            try:pack.select(d,i)
            except ValueError:pass
            else:raise AssertionError("Invalid mesh metadata accepted")
        metadata.write_bytes(original)
        pack.select(d,i)
        previous=b'MZ old modmee_character_step\0'
        current=b'MZ new modmee_character_step\0modmee_character_status_v1\0'
        dest.write_bytes(previous)
        template=d/'replacement.bin'
        template.write_bytes(current)
        # The disk fills up while the backup is written (half of it reached the disk): the module stays as it was,
        # no part of the backup is left under its name, and once there is space the same command backs it up.
        def disk_full(fd):
            os.ftruncate(fd,os.fstat(fd).st_size//2)
            raise OSError(errno.ENOSPC,'No space left on device')
        with patch.object(installation.os,'fsync',side_effect=disk_full):
            try:installation.refresh_slot(d,s,template)
            except OSError:pass
            else:raise AssertionError('Backup write fault ignored')
        assert dest.read_bytes()==previous and not list(d.glob(f'module-{i}-*.bak')) and not (d/f'.install-{i}').exists()
        backup=installation.refresh_slot(d,s,template)
        assert backup.read_bytes()==previous and dest.read_bytes()==current
        assert installation.refresh_slot(d,s,template) is None
        shutil.copytree(slot,ready)
        (ready/'custom.txt').write_text('Updated')
        with patch.object(installation,'select',side_effect=OSError("selection interrupted")):
            try:installation.replace_slot(ready,d,s,template)
            except OSError:pass
            else:raise AssertionError("Missing rollback")
        assert (slot/'custom.txt').read_text()=='Test' and (ready/'custom.txt').read_text()=='Updated'
        old=installation.replace_slot(ready,d,s,template)
        assert (old/'custom.txt').read_text()=='Test' and (slot/'custom.txt').read_text()=='Updated'
        assert dest.read_bytes()==current
        assert (d/'selected.txt').read_text().split()==[str(i),str(s['kit'])]
    # The same model imported again after F5 Remove (models/slots.hpp). A slot the game had loaded keeps its folder
    # with remove-pending.txt until the next game start; its module moves to the backup folder at once.
    assert 'Marker="remove-pending.txt"' in (src/'models/slots.hpp').read_text()
    slot,dest=d/'3',d.parent/'modmee_character_3.asi'
    credit=dict(assembled='a'*64,autoRig=False)
    (slot/'CREDIT.json').write_text(json.dumps(dict(source='Synthetic',**credit)))
    def duplicate():
        try:pack.check_duplicate(d,credit)
        except ValueError as e:return str(e)
    assert duplicate().startswith('Already imported in slot 3')
    removed=d/'removed'/'20261220-010000-slot3'
    removed.mkdir(parents=True)
    dest.rename(removed/dest.name)
    assert duplicate()=='Slot 3 needs module repair with the game closed'
    (slot/'remove-pending.txt').write_text(removed.name+'\n')
    assert duplicate() is None
    (removed/dest.name).rename(dest)
    (slot/'remove-pending.txt').unlink()
    assert duplicate().startswith('Already imported in slot 3')
    print('PASS the same model again: refused while installed or kept, accepted after Remove waits for the next game start')
    for name in REFERENCES:(d/(name+'.zdd')).write_bytes(b'wrong resource')
    try:load_rig(d,'fr1')
    except ValueError as e:assert 'Wrong reference' in str(e)
    else:raise AssertionError('Wrong game resources accepted')
print('PASS eight import slots, 32 incomplete catalogues, 64 distinct keys, rollback, occupied slots, 48 changed assets, 40 invalid mesh fields, selection and rig guards')

assert pack.joint_map(["root=Hips", "Body:chest=Chest"]) == {"root": "Hips", "Body:chest": "Chest"}
for bad in [["root=other"], ["root=Hips", "hip=Hips"], ["root=Hips", "root=Neck"], ["=Head"]]:
    try:
        pack.joint_map(bad)
    except ValueError:
        pass
    else:
        raise AssertionError("Invalid joint map accepted")
print("PASS joint overrides and ambiguous or invalid mappings")

for name, text in slot_contract.render(slots).items():
    assert (src/'characters'/name).read_text() == text, name

with TemporaryDirectory() as tmp:
    path = Path(tmp)/'invalid.json'
    def reject(text):
        path.write_text(text)
        try:
            slot_contract.load(path)
        except ValueError:
            return
        raise AssertionError('Invalid slot manifest accepted')
    reject('{"version":1,"version":1,"rig":"fr1","slots":' + json.dumps(slots) + '}')
    for version, rig, rows in [(2,'fr1',slots), (True,'fr1',slots), (1,'mr1',slots), (1,'fr1',slots[:-1])]:
        reject(json.dumps(dict(version=version,rig=rig,slots=rows)))
    for patch in [dict(i=True),dict(extra=0),dict(names=[]),dict(keys=[1]*5),
                  dict(keys=slots[1]['keys']),dict(keys=[2**64,1,2,3,4]),dict(kit=45),
                  dict(mesh=0),dict(seed=slots[1]['seed']),dict(stem='bad')]:
        reject(json.dumps(dict(version=1,rig='fr1',slots=[dict(slots[0],**patch), *slots[1:]])))
print("PASS both generated tables and 15 invalid slot manifests")
