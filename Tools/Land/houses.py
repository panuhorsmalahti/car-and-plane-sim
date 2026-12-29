"""The two bodies every distant building is made of, one metre in each direction: a flat roof with a parapet, and a gable along x.
blender --background --factory-startup --python Tools/Land/houses.py"""
import bpy,os
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'Meshes')
def make(name,verts,faces):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(verts,[],faces);mesh.validate();mesh.materials.append(bpy.data.materials.new('House'))
    body=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(body);body.select_set(True);bpy.context.view_layer.objects.active=body
    bpy.ops.object.mode_set(mode='EDIT');bpy.ops.mesh.select_all(action='SELECT');bpy.ops.mesh.normals_make_consistent(inside=False);bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT,name+'.fbx'),use_selection=True,object_types={'MESH'},mesh_smooth_type='FACE',axis_forward='X',axis_up='Z')
    print('HOUSE',name,len(mesh.polygons))
h=.5;box=lambda z:[(-h,-h,z),(h,-h,z),(h,h,z),(-h,h,z)]
i=.485;d=.975
make('SM_HouseFlat',box(-.3)+box(1)+[(-i,-i,1),(i,-i,1),(i,i,1),(-i,i,1)]+[(-i,-i,d),(i,-i,d),(i,i,d),(-i,i,d)],
     [(k,(k+1)%4,4+(k+1)%4,4+k) for k in range(4)]+[(4+k,4+(k+1)%4,8+(k+1)%4,8+k) for k in range(4)]+[(8+k,8+(k+1)%4,12+(k+1)%4,12+k) for k in range(4)]+[(12,13,14,15)])
e=.66;o=.53;t=e-(1-e)*.03/.5
walls=box(-.3)+box(e)+[(-h,0,1),(h,0,1)]
roof=[(-o,-o,t),(o,-o,t),(o,0,1.005),(-o,0,1.005),(o,o,t),(-o,o,t)];roof+=[(x,y,z-.02) for x,y,z in roof];n=len(walls)
faces=[(0,1,5,4),(2,3,7,6),(1,2,6,9,5),(3,0,4,8,7)]
faces+=[tuple(n+k for k in f) for f in ((0,1,2,3),(3,2,4,5),(7,6,9,8),(8,9,11,10),(0,6,7,1),(4,10,11,5),(1,7,8,2),(2,8,10,4),(0,3,9,6),(3,5,11,9))]
make('SM_HouseGable',walls+roof,faces)
