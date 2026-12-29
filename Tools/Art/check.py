"""Check exported Blender topology, scale and pivot groups without an engine."""
from pathlib import Path
import math
import struct
import zlib

folder = Path(__file__).resolve().parents[2] / 'Content' / 'Vehicles'
for model, layers, minimum, maximum in [
    ('Skyline', {'Body','Coachwork','Wheel','MirrorCenter','MirrorLeft','MirrorRight','FrontRotor','RearRotor','FrontCaliper','RearCaliper','FrontCaliperLeft','RearCaliperLeft','Steering','Speed','Tach','Fuel','Coolant','Oil','GearLever','Handbrake','FrontLower','FrontTension','FrontUpperA','FrontUpperB','FrontTie','RearLowerA','RearLowerB','RearUpperA','RearUpperB','RearTraction','RearToe','FrontDamper','RearDamper','FrontRod','RearRod','FrontCoil','RearCoil','TopMount','FrontBarArm','RearBarArm','DropLink','HalfShaft','PedalClutch','PedalBrake','PedalThrottle','FrontKnuckle','RearKnuckle','FrontKnuckleLeft','RearKnuckleLeft'}, 450, 480),
    ('Airliner', {'Body','Wing','NoseGear','NoseDoorL','NoseDoorR','MainGearL','MainGearR','WheelsUp','FlightDeck','Rudder',*(p+s for s in 'LR' for p in ('FlapIn','FlapOut','Slat','Spoiler','GroundSpoiler','Aileron','Elevator')),'BeaconLit','Fan','Yoke','YokeClip','McpLamp','McpPointer','GearHandle','DownLocks','ThrustLevers','Windshield','DeckSwitch','DeckKnob','DeckValueKnob','DeckGuard','DeckNeedle','DeckBreaker','FireHandle0','FireHandle1','FireHandle2','OxyDoor','OxyMask','WiperL','WiperR','DeckGlass','FlapHandle','FuelHandleL','FuelHandleR','Tiller','SpoilerHandle','TrimWheelL','TrimWheelR'}, 3930, 3970)
]:
    packed = (folder/(model+'.vmesh')).read_bytes()
    data = zlib.decompress(packed[4:])
    assert len(data) == struct.unpack_from('<I', packed)[0]
    if model=='Airliner':
        import overhead_layout
        layers = layers | {'Lamp%d' % i for i in range(len(overhead_layout.LAMPS))}
    version, count = struct.unpack_from('<II',data)
    assert version==2
    pos = 8
    groups = set()
    length = []
    shell = []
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
        vertices = list(struct.iter_unpack('<8f',data[pos:pos+32*nv]))
        for vertex in vertices:
            assert all(map(math.isfinite,vertex))
            if layer=='Body' or (model=='Airliner' and layer=='Windshield'): length.append(vertex[0])
            if layer=='Coachwork': shell.append(vertex[:3])
            if model=='Skyline' and layer=='Wheel' and finish in ('pbr:WHEEL_TREAD','pbr:WHEEL_SIDE'):
                tire_radius.append(math.hypot(vertex[0],vertex[2]))
                tire_axial.append(vertex[1])
        pos += nv*32
        indices = struct.unpack_from(f'<{ni}I',data,pos)
        assert max(indices)<nv
        if layer=='Coachwork':
            for i,j,k in zip(indices[::3],indices[1::3],indices[2::3]):
                a,b,c = vertices[i],vertices[j],vertices[k]
                u = (b[0]-a[0],b[1]-a[1],b[2]-a[2])
                v = (c[0]-a[0],c[1]-a[1],c[2]-a[2])
                area = math.hypot(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
                assert area>1e-6, (layer,finish,i,j,k)
        pos += ni*4
    assert pos==len(data) and groups==layers
    if model=='Skyline':
        # Nissan 1999 GT-R dimensions exclude the mirrors. The wheel contact
        # plane is z=0 and the V-spec lower lip is at 130 mm.
        bounds=[(min(axis),max(axis)) for axis in zip(*shell)]
        for (lo,hi),(expected_lo,expected_hi) in zip(bounds,[(-238,222),(-89.25,89.25),(13,136)]):
            assert abs(lo-expected_lo)<.02 and abs(hi-expected_hi)<.02, bounds
        length=[p[0] for p in shell]
        print('  Body %.0f x %.0f x %.0f mm, clearance %.0f mm'%((bounds[0][1]-bounds[0][0])*10,
              (bounds[1][1]-bounds[1][0])*10,bounds[2][1]*10,bounds[2][0]*10))
    assert count<=512  # FVehicleArt::Read refuses more
    assert minimum < max(length)-min(length) < maximum
    print(model,count,'sections, length %.2f m'%((max(length)-min(length))/100))
    if model=='Skyline':
        assert abs(max(tire_radius)-32.66)<.12
        assert 24.5 <= max(tire_axial)-min(tire_axial) < 25.3
        print('  Tire radius %.2f cm, sidewall width %.2f cm'%(max(tire_radius),max(tire_axial)-min(tire_axial)))
