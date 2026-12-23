"""Check exported Blender topology, scale and pivot groups without an engine."""
from pathlib import Path
import math
import struct
import zlib

folder = Path(__file__).resolve().parents[2] / 'Content' / 'Vehicles'
for model, layers, minimum, maximum in [
    ('Skyline', {'Body','Wheel','MirrorCenter','MirrorLeft','MirrorRight','FrontRotor','RearRotor','FrontCaliper','RearCaliper','FrontCaliperLeft','RearCaliperLeft','Steering','Speed','Tach','Fuel','Coolant','Oil','GearLever','Handbrake'}, 450, 480),
    ('Airliner', {'Body','Gear','Fan','Yoke','YokeClip','Needle','GearHandle','DownLocks','ThrustLevers','Windshield','DeckSwitch'}, 3930, 3970)
]:
    packed = (folder/(model+'.vmesh')).read_bytes()
    data = zlib.decompress(packed[4:])
    assert len(data) == struct.unpack_from('<I', packed)[0]
    version, count = struct.unpack_from('<II',data)
    assert version==2
    pos = 8
    groups = set()
    length = []
    tire_radius = []
    tire_axial = []
    for _ in range(count):
        fields = struct.unpack_from('<24s24s7fII',data,pos)
        layer = fields[0].rstrip(b'\0').decode()
        finish = fields[1].rstrip(b'\0').decode()
        groups.add(layer)
        nv,ni = fields[-2:]
        pos += 84
        assert ni%3==0 and 0<nv and ni>0
        for vertex in struct.iter_unpack('<8f',data[pos:pos+32*nv]):
            assert all(map(math.isfinite,vertex))
            if layer=='Body': length.append(vertex[0])
            if model=='Skyline' and layer=='Wheel' and finish in ('pbr:WHEEL_TREAD','pbr:WHEEL_SIDE'):
                tire_radius.append(math.hypot(vertex[0],vertex[2]))
                tire_axial.append(vertex[1])
        pos += nv*32
        assert max(i[0] for i in struct.iter_unpack('<I',data[pos:pos+ni*4]))<nv
        pos += ni*4
    assert pos==len(data) and groups==layers
    assert minimum < max(length)-min(length) < maximum
    print(model,count,'sections, length %.2f m'%((max(length)-min(length))/100))
    if model=='Skyline':
        assert abs(max(tire_radius)-32.66)<.12
        assert 24.5 <= max(tire_axial)-min(tire_axial) < 25.3
        print('  Tire radius %.2f cm, sidewall width %.2f cm'%(max(tire_radius),max(tire_axial)-min(tire_axial)))
