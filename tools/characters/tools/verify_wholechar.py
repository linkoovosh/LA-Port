"""Verify every stored detail level without the source GLB or builder's objects."""
import json
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools.wholechar_sheet import untile, extract, sha, K, W, np, PARTS
from tools.wholechar import SOURCES, NATIVE, segment_names, corner_records, corner_digest

def read_one(d,source=None):
    if not __debug__:raise ValueError('verification requires assertions')
    meta=json.loads((d/'offline.json').read_text())
    credit=json.loads((d/'credit.json').read_text())
    parts=('whole',)+PARTS
    segmented='segments' in meta
    if segmented:
        assert source is not None and meta['shared_frames'] is True
        parts=segment_names(meta['segments'])
        assert set(meta['parts'])==set(parts)
        assert 0<meta['triangles']<=262144
    if source is None:
        assert credit==SOURCES[meta['model']]
    else:
        assert meta['model']==source.name and credit['sha256']==sha(source)
        assert (segmented or 'whole' in meta['parts']) and set(meta['parts'])<=set(parts)
        parts=tuple(p for p in parts if p in meta['parts'])
        for part in parts:
            assert meta['sex'] in ('mr1','fr1')
            assert meta['parts'][part]['stem']=='modmee_imp_wc_'+credit['sha256'][:8]+'_'+meta['sex']+'_'+part
        assert set(meta['hashes'])=={'credit.json','diffuse.dds','diffuse.png','diffuse.bc1.s4k'}
        for path,digest in meta['hashes'].items():assert sha(d/path)==digest
    man=json.loads((d/'manifest.txt').read_text())
    assert len(man)==len(list(d.glob('*.zdd')))==3*len(parts)
    pieces=parts if segmented else parts[1:]
    assert sum(meta['parts'][p]['triangles'] for p in pieces)==meta['triangles']
    if not segmented:assert meta['triangles']==meta['parts']['whole']['triangles']
    pix=(d/'diffuse.dds').read_bytes()[128:]
    skin={K.joaat(n) for n in NATIVE}
    if 'bones' in meta:
        skin={int(h,16) for h in meta['bones']}
        assert 0x8133de19 in skin and len(skin)==len(meta['bones'])<=72
    matrix=[]
    max_delta=0
    for part in parts:
        levels=[]
        for suf in ('+hi','','+lo'):
            stem=meta['parts'][part]['stem']+suf
            f=d/(stem+'.zdd')
            data=f.read_bytes()
            m=man[stem]
            assert sha(f)==m['sha256'] and len(data)==m['bytes'] and K.base_offset(data,stem)==m['joaat_at']
            sz,gfx=[W.u32(data,k)&0x7ffffff0 for k in (8,12)]
            assert W.rsc8_header(sz,gfx)==data[:16] and sz+gfx+16==len(data)
            dr=W.Drawable(data[16:],sz,stem)
            assert untile(extract(dr))==pix
            assert len(dr.geos)==m['levels']==(1 if suf else 2)
            for i,table in enumerate(K.palettes(dr)):
                g=dr.geometry(i)
                assert 0<len(g['tris'])<=65535 and 0<g['nv']<=65535 and g['meshlets']['nremap']<=65535
                assert len(g['tris'])==m['triangles']==meta['parts'][part]['triangles'] and g['nv']==m['nv']
                assert g['tris'].min()>=0 and g['tris'].max()<g['nv']
                assert np.isfinite(g['pos']).all() and np.isfinite(g['uv0']).all()
                slots=2 if 7 in g['raw'] else 1
                def attrs(k):
                    return np.hstack([np.frombuffer(g['raw'][k+j][1],'u1').reshape(-1,4) for j in range(slots)])
                ix,wt=attrs(8),attrs(6)
                assert np.all(wt.sum(1)==255) and not wt[:,4:].any()
                assert ix.max()<len(table) and set(table[ix[wt>0]])<=skin
                values=np.column_stack([g['pos'],g['uv0'],table[ix[:,:4]],wt[:,:4]])
                if meta.get('shared_frames'):
                    assert np.isfinite(g['normal']).all()
                    packed=[np.frombuffer(g['raw'][k][1],'<u4') for k in (11,19) if k in g['raw']]
                    # Tangents are optional on this carrier. Only compare
                    # attributes which the native vertex layout stores.
                    assert all(np.array_equal(packed[0],t) for t in packed)
                    values=np.column_stack([values,g['normal']])
                    if packed:values=np.column_stack([values,packed[0]])
                if levels:
                    assert np.array_equal(levels[0][1],g['tris'])
                    common=min(levels[0][0].shape[1],values.shape[1])
                    assert np.array_equal(levels[0][0][:,3:common],values[:,3:common])
                    delta=float(np.max(np.abs(levels[0][0][:,:3]-values[:,:3])))
                    assert delta<2e-5
                    max_delta=max(max_delta,delta)
                levels.append((values,g['tris']))
        assert len(levels)==4
        matrix.append(levels)
    for lod in range(4):
        if segmented:
            records=[]
            for group in matrix:
                a,tri=group[lod]
                records.append(corner_records(a[:,:3],a[:,3:5],a[:,5:9],a[:,9:13],tri))
            assert corner_digest(np.concatenate(records))==meta['corners_sha256']
            continue
        def corners(group):
            values,tri=group[lod]
            return [c.tobytes() for c in np.ascontiguousarray(values[tri],'<f8')]
        assert sorted(corners(matrix[0]))==sorted(c for group in matrix[1:] for c in corners(group))
    coverage=(dict(segments=len(parts),corners_sha256=meta['corners_sha256'])
              if segmented else dict(split_and_merged_identical=True))
    return dict(files=len(man),levels=sum(map(len,matrix)),triangles=meta['triangles'],removed_degenerate=meta['skipped'],
                **coverage,max_level_delta_um=round(max_delta*1e6,5),
                byte_weight_sums=255,mips_equal=12,manifest_sha256=sha(d/'manifest.txt'))

if __name__=='__main__':
    if not __debug__:sys.exit('checks required')
    dirs=[f.parent for f in sorted(Path(sys.argv[1]).glob('*/offline.json'))]
    assert dirs
    print(json.dumps({d.name:read_one(d) for d in dirs},indent=2))
