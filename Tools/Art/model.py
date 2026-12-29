"""Blender mesh construction helpers. Local coordinates in game cm, X forward, Y right."""
import bpy, bmesh, struct, zlib
from math import sin, cos, pi, tau, sqrt
from mathutils import Vector as V, Euler
from pathlib import Path
from functools import lru_cache

root = Path(__file__).resolve().parents[2]
X,Y,Z = V((1,0,0)),V((0,1,0)),V((0,0,1))
# Linear reflectance, metallic, roughness, emission, glazing opacity.
paint = {
    'blue': (.009,.078,.61,.58,.21), 'navy': (.004,.016,.075,.28,.31),
    'jet': (.71,.76,.81,.19,.28), 'ocean': (.006,.046,.34,.31,.24),
    'sky': (.038,.33,.79,.25,.24), 'silver': (.43,.47,.54,.88,.22),
    'chrome': (.71,.75,.80,.97,.13), 'alloy': (.24,.26,.29,.72,.36),
    'rim': (.105,.124,.15,.82,.26), 'brake': (.5,.031,.009,.43,.32),
    'black': (.004,.005,.007,.08,.54), 'rubber': (.012,.014,.017,0,.79),
    'leather': (.021,.025,.032,0,.48), 'suede': (.035,.045,.059,0,.83),
    'carbon': (.012,.018,.026,.29,.31), 'grey': (.085,.107,.129,.19,.48),
    'panel': (.15,.179,.20,.21,.56), 'ivory': (.48,.49,.45,.12,.43),
    'glass': (.028,.074,.115,.1,.11,0,.21), 'tint': (.013,.041,.067,.2,.17,0,.54),
    'screen': (.001,.005,.012,.17,.22), 'white': (.78,.82,.84,0,.34,.34),
    'red': (.56,.003,.006,.22,.21,.28), 'amber': (.92,.28,.005,.2,.21,.48),
    'led': (.64,.85,1.,.04,.24,1.35), 'green': (.022,.81,.27,0,.31,1.1),
    'cyan': (.012,.54,1.,0,.35,1.12), 'pink': (.87,.016,.51,0,.36,1.),
    'horizon': (.014,.168,.52,0,.43,.56), 'earth': (.29,.105,.032,0,.52,.45)
}
meshes = {}
exact = {}       # (layer, finish) -> face -> normals of its corners, where the surface is known as a formula
group = 'Body'

def part(name):
    global group
    group = name

def add(mat, vertices, faces, smooth=False, out=None, uvs=None):
    points, polys, flags, coords = meshes.setdefault((group,mat),([],[],[],[]))
    base = len(points)
    points.extend(map(V,vertices))
    coords.extend(uvs if uvs is not None else [(0.,0.)]*len(vertices))
    for f in faces:
        if out is not None:
            a,b,c = (points[base+i] for i in f[:3])
            if (b-a).cross(c-a).dot(V(out))<0:
                f = f[::-1]
        polys.append(tuple(base+i for i in f))
        flags.append(smooth)

def shade(mat,first,normals):
    """Give the faces added since first the normals of the true surface: normals(face, corner points) lists one a corner, or None."""
    points,polys,_,_=meshes[(group,mat)]
    for i in range(first,len(polys)):
        exact.setdefault((group,mat),{})[i]=[n and V(n).normalized() for n in normals(i-first,[points[k] for k in polys[i]])]

def faces_of(mat):
    return len(meshes[(group,mat)][1]) if (group,mat) in meshes else 0

def panel(m,a,b,c,d,out):
    add(m,[a,b,c,d],[(0,1,2,3)],out=out)

def texquad(m,tl,tr,br,bl,out=None,uv=(0.,0.,1.,1.)):
    """Textured quad in image order: top-left, top-right, bottom-right, bottom-left."""
    u0,v0,u1,v1=uv
    add(m,[tl,tr,br,bl],[(0,1,2,3)],out=out,uvs=[(u0,v0),(u1,v0),(u1,v1),(u0,v1)])

def texplane(m,center,right,up,width,height,out=None,uv=(0.,0.,1.,1.)):
    """Textured rectangle centred at center with image-right and image-up axes."""
    c,r,u=map(V,(center,right,up))
    r=r.normalized(); u=u.normalized()
    if out is None: out=-r.cross(u)
    tl,tr,br,bl=c-r*(width*.5)+u*(height*.5),c+r*(width*.5)+u*(height*.5),c+r*(width*.5)-u*(height*.5),c-r*(width*.5)-u*(height*.5)
    texquad(m,tl,tr,br,bl,out,uv)
    return lambda x,y: c+r*x+u*y

def disc_uv(m,center,right,up,radius,out=None,uv=(0.,0.,1.,1.),n=48):
    """Planar-UV disc for round gauge faces; texture fills the bounding square."""
    c,r,u=map(V,(center,right,up))
    r=r.normalized(); u=u.normalized()
    if out is None: out=-r.cross(u)
    u0,v0,u1,v1=uv
    cu,cv=(u0+u1)*.5,(v0+v1)*.5
    du,dv=(u1-u0)*.5,(v1-v0)*.5
    pts=[c]; coords=[(cu,cv)]
    for i in range(n):
        a=(i+.5)*tau/n
        pts.append(c+radius*(cos(a)*r+sin(a)*u))
        coords.append((cu+du*cos(a),cv-dv*sin(a)))
    add(m,pts,[(0,1+i,1+(i+1)%n) for i in range(n)],True,out,coords)

def grid(m,rows,wrap=False,out=None,smooth=True):
    n=len(rows[0])
    faces=[]
    for j in range(len(rows)-1):
        for i in range(n if wrap else n-1):
            a=j*n+i
            b=j*n+(i+1)%n
            faces.append((a,b,b+n,a+n))
    add(m,[v for row in rows for v in row],faces,smooth,out)

@lru_cache(None)
def bevel(size,r):
    bm=bmesh.new()
    bmesh.ops.create_cube(bm,size=1)
    for v in bm.verts:
        v.co=V([v.co[i]*size[i] for i in range(3)])
    bm.normal_update()
    if r:
        bmesh.ops.bevel(bm,geom=list(bm.edges),offset=min(r,min(size)*.48),segments=3,profile=.5,affect='EDGES')
    bm.verts.index_update()
    vs=[v.co.copy() for v in bm.verts]
    fs=[tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return vs,fs

def box(m,p,size,r=0,rot=(0,0,0)):
    pts,faces=bevel(tuple(size),r)
    M=Euler(rot).to_matrix()
    add(m,[V(p)+M@v for v in pts],faces,bool(r))

def basis(axis):
    n=V(axis).normalized()
    u=(Z if abs(n.z)<.95 else X)
    u=(u-u.dot(n)*n).normalized()
    return n,u,n.cross(u)

def lathe(m,p,axis,profile,n=48):
    a,u,v=basis(axis)
    grid(m,[[V(p)+a*t+(cos(i*tau/n)*u+sin(i*tau/n)*v)*r for i in range(n)] for t,r in profile],True)

def disc(m,p,axis,r,w,n=36):
    h=w*.5
    k=min(r*.06,w*.23)
    lathe(m,p,axis,[(-h,.001),(-h,r-k),(-h+k,r),(h-k,r),(h,r-k),(h,.001)],n)

def ring(m,p,axis,r,w,n=52):
    lathe(m,p,axis,[(sin(i*tau/10)*w,r+cos(i*tau/10)*w) for i in range(11)],n)

def line(m,points,r,n=8):
    # Shut lines and rubber lie in a gap, where a few sides are plenty.
    if m=='r34:seal': n=min(n,4 if r<.25 else 6)
    rows=[]
    pts=list(map(V,points))
    for i,p in enumerate(pts):
        a,u,v=basis(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)])
        rows.append([p+r*(u*cos(j*tau/n)+v*sin(j*tau/n)) for j in range(n)])
    grid(m,rows,True)

@lru_cache(None)
def letters(text):
    font=bpy.data.curves.new('Type','FONT')
    font.body=text
    font.align_x='CENTER'
    font.align_y='CENTER'
    font.resolution_u=3
    obj=bpy.data.objects.new('Type',font)
    bpy.context.collection.objects.link(obj)
    data=bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    pts=[v.co.copy() for v in data.vertices]
    faces=[tuple(f.vertices) for f in data.polygons]
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.curves.remove(font)
    bpy.data.meshes.remove(data)
    return pts,faces

@lru_cache(None)
def heavy_letters(text,weight=0.,spacing=1.):
    """Lettering with adjustable stroke weight and spacing, cut into cells of a tenth of its height."""
    font=bpy.data.curves.new('Type','FONT')
    font.body=text; font.align_x='CENTER'; font.align_y='CENTER'; font.resolution_u=4
    font.offset=weight; font.space_character=spacing
    obj=bpy.data.objects.new('Type',font)
    bpy.context.collection.objects.link(obj)
    data=bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    pts,faces=[v.co.copy() for v in data.vertices],[tuple(f.vertices) for f in data.polygons]
    bpy.data.objects.remove(obj,do_unlink=True); bpy.data.curves.remove(font); bpy.data.meshes.remove(data)
    return cells(pts,faces,.1)

def fine_letters(text,step):
    """Lettering cut into small cells, so it can be bent over a curved surface."""
    return cells(*letters(text),step)

def cells(pts,faces,step):
    bm=bmesh.new()
    vs=[bm.verts.new(v) for v in pts]
    for f in faces: bm.faces.new([vs[i] for i in f])
    for axis in (0,1):
        lo,hi=min(v[axis] for v in pts),max(v[axis] for v in pts)
        normal=V((1-axis,axis,0))
        for k in range(1,int((hi-lo)/step)+1):
            bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),
                plane_co=normal*(lo+k*step),plane_no=normal)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.verts.index_update()
    out=[v.co.copy() for v in bm.verts],[tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return out

def label(m,p,text,h,right=Y,up=Z):
    pts,faces=letters(text)
    add(m,[V(p)+h*(v.x*right+v.y*up) for v in pts],faces,out=up.cross(right))

def blended_normals(data,finish,known={},crease=50):
    """Shade separately built body patches as one pressed surface. Known normals, by face and vertex, stay as they are."""
    limit=cos(crease*pi/180)
    def key(i):
        return tuple(round(c*4) for c in data.vertices[i].co)
    around={}
    for poly in data.polygons:
        for corner,i in enumerate(poly.vertices):
            co=data.vertices[i].co
            a=data.vertices[poly.vertices[corner-1]].co-co
            b=data.vertices[poly.vertices[(corner+1)%len(poly.vertices)]].co-co
            angle=a.angle(b,0)
            around.setdefault(key(i),[]).append((poly.normal.copy(),angle))
    normals={}
    for poly in data.polygons:
        for i in poly.vertices:
            total=V((0,0,0))
            for n,angle in around[key(i)]:
                if n.dot(poly.normal)>limit: total+=n*angle
            normals[(poly.index,i)]=total.normalized() if total.length else poly.normal
    fixed={}
    for (face,i),n in known.items():
        normals[(face,i)]=n
        fixed.setdefault(key(i),[]).append(n)
    edge=cos(16*pi/180)
    held=set(known)
    for corner,n in normals.items():
        if corner in held or key(corner[1]) not in fixed: continue
        best=max(fixed[key(corner[1])],key=n.dot)
        if best.dot(n)>edge:
            normals[corner]=best
            held.add(corner)
    neighbours={}
    for poly in data.polygons:
        ring=[key(i) for i in poly.vertices]
        for corner,k in enumerate(ring):
            neighbours.setdefault(k,set()).update((ring[corner-1],ring[(corner+1)%len(ring)]))
    shared={}
    for (face,i),n in normals.items():
        shared.setdefault(key(i),[]).append(((face,i),n))
    close=cos(16*pi/180)
    for _ in range(8):
        updated={}
        for k,corners in shared.items():
            for corner,n in corners:
                if corner in held:
                    updated[corner]=n
                    continue
                total=n*2
                for other in neighbours[k]:
                    for _,m in shared.get(other,()):
                        if m.dot(n)>close: total+=m*.5
                updated[corner]=total.normalized()
        normals=updated
        for k,corners in shared.items():
            shared[k]=[(corner,normals[corner]) for corner,_ in corners]
    return normals

def export(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.scale_length=.01
    stream=bytearray(struct.pack('<II',2,len(meshes)))
    triangles=0
    for (layer,finish),(pts,faces,smooth,uvs) in meshes.items():
        data=bpy.data.meshes.new(layer+'_'+finish)
        # Reflect Y for Blender's right-handed coordinate system.
        data.from_pydata([(p.x,-p.y,p.z) for p in pts],[],[f[::-1] for f in faces])
        data.polygons.foreach_set('use_smooth',smooth)
        data.update()
        data.calc_loop_triangles()
        obj=bpy.data.objects.new(data.name,data)
        bpy.context.collection.objects.link(obj)
        values=paint[finish]+(0.,)*(7-len(paint[finish]))
        material=bpy.data.materials.new(finish)
        material.diffuse_color=(*values[:3],1.)
        material.metallic=values[3]
        material.roughness=values[4]
        obj.data.materials.append(material)
        verts=bytearray()
        indices=bytearray()
        lookup={}
        # Known normals in Blender's mirrored space, by face and vertex.
        known={(f,i):V((n.x,-n.y,n.z)) for f,ns in exact.get((layer,finish),{}).items() for i,n in zip(faces[f],ns) if n}
        blend=blended_normals(data,finish,known) if finish=='r34:paint' else None
        for tri in data.loop_triangles:
            if tri.area<1e-6: continue          # slivers left by cutting shapes into cells
            face=data.polygons[tri.polygon_index]
            for i in tri.vertices:
                if blend:
                    n=blend[(face.index,i)]
                    key=(i,tuple(round(c*64) for c in n))
                else:
                    n=data.vertices[i].normal if face.use_smooth else face.normal
                    key=(i,-1 if face.use_smooth else face.index)
                if key not in lookup:
                    lookup[key]=len(lookup)
                    a=data.vertices[i]
                    uv=uvs[i] if i<len(uvs) else (0.,0.)
                    verts.extend(struct.pack('<8f',a.co.x,-a.co.y,a.co.z,n.x,-n.y,n.z,uv[0],uv[1]))
                indices.extend(struct.pack('<I',lookup[key]))
        triangles+=len(indices)//12
        assert len(indices) and len(verts)
        stream.extend(struct.pack('<24s24s7fII',layer.encode(),finish.encode(),*values,len(lookup),len(indices)//4))
        stream.extend(verts)
        stream.extend(indices)
    dest=root/'Content'/'Vehicles'
    dest.mkdir(exist_ok=True)
    (dest/(name+'.vmesh')).write_bytes(struct.pack('<I',len(stream))+zlib.compress(stream,7))
    print(name,len(meshes),'sections',triangles,'triangles')
    bpy.ops.wm.save_as_mainfile(filepath=str(root/'Intermediate'/(name+'.blend')),compress=True)
