"""Shared Blender tools for the carved flight props. Call begin only in a clean background instance."""
from pathlib import Path
import sys
import json
from math import cos, sin, tau, radians, pi, sqrt
import hashlib
import bpy
import bmesh
from mathutils import Vector

from mathutils import Matrix

def begin():
    global folder, review, scene, args
    if not bpy.app.background or "--factory-startup" not in sys.argv:
        raise RuntimeError("Always use a separate background process with --factory-startup")
    args = sys.argv[sys.argv.index("--")+1:]
    folder, review = (Path(s).resolve() for s in args[:2])
    for d in (folder, review):
        d.mkdir(exist_ok=True, parents=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = .01
    props.clear()
    preview.clear()


# Last byte is a 0..7 radiance code, independent of base hue.
black, shadow, steel, rim = "20162a0", "5029480", "9095c80", "e8f3ff1"
brass, gold, chrome, fire = "9250350","f5a53e1","ffde892","fff2bc6"
red, copper, hot, ruby = "9b1c330", "e257241","ff7b154","e111453"
pale, blush, rose, wine = "ffdaef4","ff78b83","f60a713","92053d0"
lav, iris, night, violet = "e7bdff3","8053ed2","210d582","b569ff4"
ice, snow, cobalt, sky = "70cffe4","deffff5","344bc22","4092fa2"
pool, petrol, leaf, venom = "05d9c12","003a4a0","55ee403","c2ff884"
lilac, teal = "d877ee2", "1d7e900"

def pack(s):
    rgb = [int(s[k:k+2], 16)/255 for k in (0,2,4)]
    ix = round(rgb[0]*15) + round(rgb[1]*31)*16
    iy = round(rgb[2]*31) + int(s[6])*32
    return ix, iy, tuple(v**2.2 * 2.**(int(s[6])*.36-.46) for v in rgb) + (1.,)


class Shape:
    def __init__(self):
        self.points = []
        self.faces = []
        self.colors = []

    def point(self, x, y, z):
        self.points.append((x,y,z))
        return len(self.points)-1

    def face(self, ids, tone):
        self.faces.append(ids)
        self.colors.append(tone)

    def bridge(self, a, b, tones):
        if isinstance(tones,str):
            tones = [tones]
        n = max(len(a),len(b))
        for i in range(n):
            j = (i+1)%n
            self.face(([a[i],a[j]] if len(a)>1 else a) + ([b[j],b[i]] if len(b)>1 else b),
                      tones[i%len(tones)])

    def lathe(self, n, rings, tones, angle=0, center=(0,0), stretch=1., helix=0.):
        # Section keys are (x, radius), or (x, radius, radial centre offset).
        assert len(tones) == len(rings)-1
        prev = None
        for k,(x,r,*shift) in enumerate(rings):
            a = radians(angle+helix*k)
            dy,dz = center
            if shift:
                dy += shift[0]*cos(radians(angle))
                dz += shift[0]*sin(radians(angle))
            band = [self.point(x,dy+r*cos(a+tau*i/n),dz+stretch*r*sin(a+tau*i/n))
                    for i in range(n if r else 1)]
            if prev:
                self.bridge(prev,band,tones[k-1])
            elif r:
                self.face(band[::-1], black)
            prev=band
        if len(prev)>1:
            self.face(prev, tones[-1] if isinstance(tones[-1],str) else tones[-1][0])

    def knife(self, outline, angle, thickness, tones, ridge=None):
        # A solid spearhead, with opposed cutting bevels meeting along a spine.
        if isinstance(tones,str):
            tones=[tones]
        a = radians(angle)
        def pt(x,r,t):
            return self.point(x, r*cos(a)-t*sin(a), r*sin(a)+t*cos(a))
        contour=[pt(x,r,0) for x,r in outline]
        x,y = ridge or tuple(sum(s)/len(s) for s in zip(*outline))
        for face in (-1,1):
            top=pt(x,y,face*thickness*.5)
            for i in range(len(contour)):
                self.face([contour[i-1],contour[i],top] if face==1 else [contour[i],contour[i-1],top],
                          tones[i%len(tones)])

    def arc(self, r, w, height, start, sweep, turns, tones, shift=0, tilt=0, taper=0, center=(0,0)):
        # Closed diamond cross section. Partial arcs taper like crescent blades.
        prev=None
        c,s = cos(radians(tilt)),sin(radians(tilt))
        closed = abs(sweep)==360
        for j in range(turns+(0 if closed else 1)):
            u = j/turns
            a = radians(start+sweep*u)
            t = 1.-taper*(1.-sin(u*3.14159265))
            def pt(rad,z):
                x,y=rad*cos(a)+center[0],rad*sin(a)+center[1]
                return self.point(x,y*c-z*s,y*s+z*c+shift)
            row=[pt(r+w*t,0),pt(r,height*t),pt(r-w*t,0),pt(r,-height*t)]
            if prev:
                self.bridge(prev,row,tones)
            else:
                first=row
                if not closed:
                    self.face(first[::-1],tones[0])
            prev=row
        if closed:
            self.bridge(prev,first,tones)
        else:
            self.face(prev,tones[-1])

    def transform(self, mat):
        self.points=[tuple(mat @ Vector(p)) for p in self.points]


props = {}
preview = {}
def store(name, shape, roll, tag, flat=False):
    key = "SM_Flight_" + name
    m = bpy.data.meshes.new(key)
    m.from_pydata(shape.points,[],shape.faces)
    attr = m.color_attributes.new(name="Cut",type="FLOAT_COLOR",domain="CORNER")
    for poly,label in zip(m.polygons,shape.colors):
        x,y,color=pack(label)
        for j in poly.loop_indices:
            attr.data[j].color=color
    # Resolve outward windings separately on each solid. Preserve each flat
    # cut through import, including on the shafts and along the muzzle caps.
    bm=bmesh.new()
    bm.from_mesh(m)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    if any(not e.is_manifold for e in bm.edges) or any(f.calc_area()<.002 for f in bm.faces):
        raise ValueError("Open shell or degenerate triangle: " + name)
    bm.to_mesh(m)
    bm.free()
    m.update()
    if len(m.polygons) > 1500:
        raise ValueError(f"Flight budget exceeded for {name}: {len(m.polygons)}")
    if m.validate():
        raise ValueError("Mesh validation changed " + name)
    mat = bpy.data.materials.get("Inlay")
    if not mat:
        mat=bpy.data.materials.new("Inlay")
        if not mat.node_tree:
            mat.use_nodes=True
        nodes=mat.node_tree.nodes
        attr_node=nodes.new("ShaderNodeVertexColor")
        attr_node.layer_name="Cut"
        mat.node_tree.links.new(attr_node.outputs["Color"],nodes["Principled BSDF"].inputs["Base Color"])
    m.materials.append(mat)
    uvs=m.uv_layers.new(name="Radiance")
    attr=m.color_attributes["Cut"]
    codes={tuple(round(x,4) for x in pack(c)[2]):pack(c)[:2] for c in set(shape.colors)}
    for poly in m.polygons:
        rgb=attr.data[poly.loop_start].color
        ix,iy=codes[tuple(round(v,4) for v in rgb)]
        for j,(du,dv) in zip(poly.loop_indices,((.22,.22),(.78,.22),(.50,.78))):
            uvs.data[j].uv=((ix+du)/512,1.-(iy+dv)/256)
    obj=bpy.data.objects.new(key,m)
    scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj
    obj.select_set(True)
    target=folder/(key+".fbx")
    # X longitudinal, camera always shows the point to the right.
    bpy.ops.export_scene.fbx(filepath=str(target),use_selection=True, mesh_smooth_type="FACE",
        use_mesh_modifiers=True, object_types={"MESH"}, use_custom_props=False,
        add_leaf_bones=False, bake_anim=False, use_tspace=True, axis_forward="-Y",axis_up="Z",
        colors_type="NONE",use_metadata=False)
    obj.select_set(False)
    i=len(props)
    obj.location=((i%4-1.5)*610, (1.5-i//4)*322, 0)
    obj.rotation_euler.x=radians(10 if flat else 12)
    dims = [round(max(axis)-min(axis),2) for axis in zip(*shape.points)]
    if not flat and dims[0] <= dims[1]*1.55:
        raise ValueError(f'Unclear flight axis: {key} {dims}')
    props[tag]={"name":key,"spin":roll, "flat":flat,"triangles":len(m.polygons),
                "dimensions":dims, "sha256":hashlib.sha256(target.read_bytes()).hexdigest()}
    preview[key] = {"pos":[round(v,3) for p in m.vertices for v in p.co], "tri":[]}
    for f in m.polygons:
        uv = uvs.data[f.loop_start].uv
        preview[key]["tri"].extend([*f.vertices,int(uv.x*512)+512*int((1.-uv.y)*256)])
    print("Crafted",tag,key,len(m.polygons),dims)




# Helpers define sections and polishing only. Each projectile has its own silhouette.
ink, onyx, chalk, bone, pearl = '1012220','2623420','ecdde81','edc8a40','fff0ce2'
oak, saddle, lip, sun, honey = '38182c0','6b29280','c561332','fb97352','e298420'
auburn, peony, cinnabar, lightrose = '6d05410','c21d6f1','ff31722','ffabc71'
abyss, azure, navy, periwinkle = '0d11380','153eb31','251c680','8857cd1'
cyan, lagoon, seafoam, fir = '4ae8fa2','01a1b41','81ffca3','0b25350'
plum, petunia, orchid = '57174c0','c145972','c296ef2'
bright, lemon, butter = 'ffde644','ffbd012','ffeaa03'
metal = [bone,chrome,brass,honey]
enamel = [gold,honey,oak,brass]

def turn(s, mat, origin=(0,0,0), since=0):
    o=Vector(origin)
    s.points[since:]=[tuple(mat @ Vector(p)+o) for p in s.points[since:]]

def mark(s):
    return len(s.points),len(s.faces)

def reflect(s,start,axis=1):
    n,f=start
    for v in s.points[n:]:
        p=list(v)
        p[axis]*=-1
        s.point(*p)
    jump=(len(s.points)-n)//2
    for face,c in zip(s.faces[f:],s.colors[f:]):
        s.face([j+jump for j in reversed(face)],c)

def twist(angle):
    return Matrix.Rotation(radians(angle),3,'X')

def join(s,part,mat=None,offset=(0,0,0)):
    n=len(s.points)
    turn(part,mat if mat is not None else Matrix.Identity(3),offset)
    s.points.extend(part.points)
    for poly,c in zip(part.faces,part.colors):
        s.face([n+j for j in poly],c)

def ribbon(s,knots,tones,sub=2,rise=.7,angle=0):
    # Smoothly varying section along a Catmull-Rom path. Each control point
    # is (x,y,half width[,elevation]). The ridge and both flanks are solids.
    nodes=[Vector((x,y,z[0] if z else 0,w)) for x,y,w,*z in knots]
    rows=[]
    for k in range(len(nodes)-1):
        a,b,c,d=nodes[max(0,k-1)],nodes[k],nodes[k+1],nodes[min(len(nodes)-1,k+2)]
        for i in range(sub):
            t=i/sub
            p=.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t)
            rows.append(p)
    rows.append(nodes[-1])
    start=len(s.points)
    for i,v in enumerate(rows):
        a=rows[max(0,i-1)];b=rows[min(len(rows)-1,i+1)]
        di=Vector((b.x-a.x,b.y-a.y,b.z-a.z)).normalized()
        wing=Vector((-di.y,di.x,0)).normalized()
        ridge=di.cross(wing)
        c=Vector((v.x,v.y,v.z))
        w=max(.35,v.w)
        h=max(.34,w*rise)
        row=[s.point(*point) for point in (c+wing*w,c+ridge*h,c-wing*w,c-ridge*h)]
        tint=tones if isinstance(tones,str) or isinstance(tones[0],str) else tones[min(len(tones)-1,int((i-.5)*len(tones)/(len(rows)-1)))]
        if i:
            s.bridge(previous,row,tint)
        else:
            s.face(row[::-1],tint if isinstance(tint,str) else tint[0])
        previous=row
    s.face(row,tint if isinstance(tint,str) else tint[-1])
    if angle:
        turn(s,twist(angle),since=start)

def facet(s,at,radii,n,tones,rot=0,table=.57):
    # Double-sided brilliant with a raised table, a bevel and a narrow girdle.
    x,y,z=at
    w,h,t=radii
    first=[]
    for l,(ratio,height) in enumerate(((0,-1),(1,-.18),(1,.16),(table,.82),(0,1))):
        row=[]
        for i in range(n if ratio else 1):
            a=tau*i/n+radians(rot)
            row.append(s.point(x+w*ratio*cos(a),y+h*ratio*sin(a),z+height*t))
        if l:
            s.bridge(first,row,tones[(l-1)%len(tones)])
        first=row

def scale_arc(s,x,y,z,rx,ry,width,tones,n=24,rot=0,sweep=360,tip=0,tilt=0):
    # Ellipse cut from an octahedral tube. Off-centre arcs have real depth.
    obj=Shape()
    obj.arc(rx,width,width*.86,rot,sweep,n,tones,taper=tip)
    m=Matrix.Diagonal((1.,ry/rx,1.))
    join(s,obj,twist(tilt)@m,(x,y,z))

def cab(s,x,y,z,rx,ry,h,tones,n=8,rot=0):
    # Joined facets stop at the centre seam of this small embedded stone.
    row=[s.point(x+rx*cos(tau*j/n+radians(rot)),y+ry*sin(tau*j/n+radians(rot)),z) for j in range(n)]
    s.bridge([s.point(x,y,z-h)],row,tones)
    s.bridge(row,[s.point(x,y,z+h)],tones)

def glint(s,x,y,z,w,h,tones,rot=0,limbs=4,pinch=.28):
    contour=[]
    for j in range(limbs*2):
        a=tau*j/(limbs*2)+radians(rot)
        radius=pinch if j%2 else 1
        contour.append((x+cos(a)*radius*w,y+sin(a)*radius*h))
    tmp=Shape()
    tmp.knife(contour,0,min(w,h)*.85,tones,(x,y))
    join(s,tmp,offset=(0,0,z))

def crown(s,n,start,end,r1,r2,tints,offset=0):
    # Stepped, machined shoulders on a barrel.
    s.lathe(n,[(start,r1*.92),(start+(end-start)*.21,r2),
             (end-(end-start)*.19,r2),(end,r1*.94)],tints,offset)

def shard(s,a,b,w,h,tones,bias=.5,rot=0):
    # Point-cut strut on an arbitrary axis.
    f=Vector(b)-Vector(a)
    obj=Shape()
    obj.lathe(4,[(0,0),(f.length*bias,w),(f.length,0)],tones,rot,stretch=h/w)
    join(s,obj,Vector((1,0,0)).rotation_difference(f.normalized()).to_matrix(),a)


def save(name="ElyGambit_Flight"):
    """Persist the editable scene and the exact triangulation used to audit the exported FBX."""
    two = len(props) == 2
    if two:
        for i, spec in enumerate(props.values()):
            bpy.data.objects[spec["name"]].location = (0, (0.5-i)*394 + 29, 0)
    (review/"geometry.json").write_text(json.dumps({tag:preview[spec['name']] for tag,spec in props.items()},separators=(',',':')), encoding='utf8')
    (review/"props.json").write_text(json.dumps(props,indent=2)+"\n",encoding="utf8")
    skybox=bpy.data.worlds.new("Sky")
    scene.world=skybox
    skybox.color=(.019,.021,.052)
    cam=bpy.data.cameras.new("Orthographic")
    cam.type='ORTHO'
    cam.ortho_scale=860 if two else 2470
    cam.clip_end=8000.
    ob=bpy.data.objects.new("Review",cam)
    ob.location=(0,0,3600)
    scene.collection.objects.link(ob)
    scene.camera=ob
    scene.render.engine='BLENDER_WORKBENCH'
    scene.display.shading.light='STUDIO'
    scene.display.shading.color_type='VERTEX'
    scene.display.shading.show_specular_highlight=True
    scene.display.shading.show_cavity=True
    scene.display.shading.show_object_outline=False
    scene.display.shading.cavity_type='WORLD'
    scene.display.shading.background_type='WORLD'
    scene.render.resolution_x=1620 if two else 2860
    scene.render.resolution_y=1620 if two else 1536
    scene.render.resolution_percentage=100
    scene.render.filepath=str(review/"Casting.png")
    scene.view_settings.view_transform="Standard"
    bpy.ops.wm.save_as_mainfile(filepath=str(review/(name+".blend")))
    if "--render" in args:
        bpy.ops.render.render(write_still=True)
