"""Check metadata for the three wind requirements, without reading game memory."""
from pathlib import Path
import struct, sys
assert len(sys.argv)>1
for arg in sys.argv[1:]:
    p=Path(arg)
    b=p.read_bytes()
    assert b[:4]==b"CDAL" and struct.unpack_from("<H", b,6)[0]&9==9
    name=b[40:64].split(b"\0")[0].decode("ascii")
    assert p.name==f"cdal-{name}.cdal"
    count=struct.unpack_from("<I",b,16)[0]
    ids={i:(kind,ok,value) for i,kind,ok,_,_,value in
         struct.iter_unpack("<IBBHQQ",b[64:64+24*count])}
    for i in (143,1640,1641):
        kind,ok,value=ids[i]
        assert ok and value and kind==(1 if i==143 else 5),(i,kind,ok)
    print(f"PASS {name} stored BSX data, 3 required Wind IDs in {count} records")
