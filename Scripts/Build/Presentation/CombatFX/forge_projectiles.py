"""Build the original, carved flight props in a clean Blender process (5.x).
Run blender -b --factory-startup --python-exit-code 1 -P forge_projectiles.py -- FBX_DIR REVIEW_DIR.
The .blend contact sheet is editable. Exports use one material slot and no textures.
"""
from math import cos, pi, radians, sin, tau
from mathutils import Matrix, Vector
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from flight_shapes import (
    Shape, abyss, auburn, azure, begin, black, blush, brass, bright, butter, cab, chrome, cinnabar,
    cobalt, copper, crown, cyan, facet, fir, fire, glint, gold, honey, hot, ice, ink, iris, join,
    lagoon, lav, leaf, lemon, lightrose, lilac, lip, mark, metal, navy, night, oak, onyx, orchid, pale,
    pearl, peony, periwinkle, petrol, petunia, plum, pool, red, reflect, ribbon, rose, ruby, saddle,
    save, scale_arc, seafoam, shadow, shard, sky, snow, store, teal, turn, twist, venom, violet, wine
)

begin()

# 01. An unfurling rose with a slim arrow behind it, set off by two ribbon leaves.
s=Shape()
s.lathe(8,[(-171,0),(-153,7),(-142,4.5),(-106,5),(-98,7),(-93,5),(31,6),(65,12),(165,0)],
        [chrome,brass,[lightrose,peony],gold,chrome,[wine,blush,pale,rose],[rose,pale],[lightrose,blush,pale,wine]],22.5)
p=mark(s)
ribbon(s,[(-172,31,.5),(-146,20,7),(-134,12,9),(-97,4,1)], [lightrose,rose,plum,cinnabar],2,.54)
ribbon(s,[(-183,15,.7),(-155,5,3),(-133,2,.8)],metal,2,.83)
ribbon(s,[(-41,36,.6,6),(-18,32,10,4),(5,23,12,0),(28,7,1,-1)],[rose,lightrose,plum,peony],2,.61)
ribbon(s,[(-37,36,.42,7),(-4,28,1.5,11),(21,11,.8,5)],metal,2,.88)
ribbon(s,[(18,60,.4,-1),(45,38,13,0),(77,23,13,4),(118,13,5,0),(165,0,.5,0)],
       [[peony,blush,plum,wine],[lightrose,pale,rose,peony],[rose,pale,plum,blush]],3,.75)
ribbon(s,[(23,56,1,7),(53,36,2.6,13),(89,22,2.2,14),(142,7,.7,4)],metal,2,1)
reflect(s,p)
# Rolled petals with an off-axis curl. Viewed from the board, they form a rosette.
for i in range(5):
    petal=Shape()
    ribbon(petal,[(2,0,3,12),(16,-11,9,17),(29,-8,12,21),(32,5,10,10),(23,20,5,7),(11,22,.6,14)],
           [[auburn,cinnabar,wine,rose],[rose,lightrose,peony,rose],[lightrose,blush,wine,rose]],2,.74)
    join(s,petal,Matrix.Rotation(tau*i/5,3,'Z'),(38,0,0))
for i in range(3):
    petal=Shape()
    ribbon(petal,[(3,0,2,24),(12,-5,5,26),(16,6,6,23),(6,15,.6,21)],
            [peony,pale,wine,blush],2,.86)
    join(s,petal,Matrix.Rotation(tau*i/3,3,'Z'),(38,0,0))
glint(s,38,0,31,11,10,[chrome,fire,gold,bright],36,5,.55)
cab(s,38,0,34,4,4,4,[pearl,fire])
crown(s,8,-106,-96,6,9,[gold,brass,chrome])
store('Petal',s,75,'Hero.Elysia.Projectile')

# 02. A hollow vow. Twin cast rails meet like a heart, with a free, double-cut
# pendant at its centre and an ivory lance suspended off the point.
s=Shape()
p=mark(s)
ribbon(s,[(-98,0,6),(-142,53,12),(-122,91,14),(-78,93,10),(-30,58,6),(65,0,2)],
       [[rose,peony,wine,rose],[rose,lightrose,plum,cinnabar],[lilac,blush,auburn,rose]],3,.94)
ribbon(s,[(-97,2,3,3),(-126,53,4,8),(-110,78,5,13),(-72,80,4,10),(-20,47,3,7),(79,0,1.4,3)],metal,3,.86)
ribbon(s,[(-226,58,.7,4),(-199,19,8,1),(-154,21,5,-2),(-97,20,2,4),(-66,0,1,12)],
       [lightrose,pale,plum,rose],3,.8)
ribbon(s,[(-158,106,.5),(-90,119,4),(-28,94,5),(18,60,.7)],[gold,chrome,brass,pearl],3,.93)
ribbon(s,[(-21,83,.6),(-3,60,11), (32,27,11),(71,10,2)],[orchid,pale,auburn,petunia],3,.79)
shard(s,(22,66,7),(150,13,1),10,8,[[gold,honey,brass],[chrome,pearl,gold]],.32)
shard(s,(32,26,-5),(244,0,0),12,9,[[blush,lav,rose],[pale,rose,orchid]],.26)
glint(s,-148,51,5,24,31,[chrome,fire,brass,honey],0,4,.26)
cab(s,-148,51,16,9,11,7,[rose,wine,pale,cinnabar])
reflect(s,p)
s.lathe(8,[(28,0),(44,13),(71,20),(91,16),(229,0)],
    [[rose,lav],[gold,chrome,honey],[pale,rose,wine],[lightrose,pale,rose,orchid]],22.5)
glint(s,-46,0,0,53,49,[chrome,honey,pearl,fire],0,4,.54)
facet(s,(-46,0,1),(36,34,29),8,[[plum,peony],rose,[cinnabar,blush,wine,blush],[rose,cinnabar,lightrose,rose]],0,.55)
glint(s,-48,0,31,14,21,[fire,pearl,pale],0,4,.22)
for a in (90,270):
    s.knife([(-29,48),(18,8),(121,14),(57,27)],a,17,[petunia,blush,pale,lav],(36,22))
store('HeartLance',s,-84,'Hero.Elysia.Charged')

# 03. An astrolabe enclosing a loose, asymmetrically cleaved purple crystal.
s=Shape()
s.lathe(7,[(-103,0),(-48,35),(-31,49),(21,51),(44,39),(125,0)],
        [[violet,iris,lav,plum],[night,petunia,violet],[iris,'7337fc4','c359fb4',night],
         [violet,lav,'8f4efe5',lilac],[violet,iris,violet,'8548ff4','bd6bff4',lav,night]],15,stretch=.94,helix=11)
loop=Shape()
scale_arc(loop,0,0,0,87,72,5,[lav,honey,plum,chrome],30,tilt=58)
join(s,loop,Matrix.Rotation(.46,3,'Z'))
loop=Shape()
scale_arc(loop,-1,0,0,100,68,3,[iris,lav,plum,petunia],28,tilt=-62)
join(s,loop,Matrix.Rotation(-.41,3,'Z'))
scale_arc(s,-14,0,0,113,89,5,[violet,lav,iris,plum],26,57,241,.94,15)
for a in (pi/2,-pi/2,pi):
    x,y=-14+113*cos(a),89*sin(a)
    glint(s,x,y,24*sin(a),14,18,[chrome,honey,pearl,fire])
    cab(s,x,y,24*sin(a)+5,6,7,6,[night,violet,lav])
for i in (-1,1):
    shard(s,(-53,62*i,16),(12,95*i,-2),6,5,[iris,[violet,lav,iris]])
turn(s,Matrix.Diagonal((1.12,.84,1.)))
store('Refraction',s,386,'Hero.Elysia.Bounce')




# 04. Rays in the upper ocean. The cambered wings form a single articulate
# silhouette with a scalloped rear edge and curled up-tips. A forked tail,
# eye masks, nacre details and a constellation on each wing catch the light.
s=Shape()
s.lathe(10,[(-106,0),(-64,12),(1,23),(64,42),(111,37),(147,13),(171,0)],
    [[ice,orchid],[cobalt,ice,azure,sky],[sky,ice,cobalt,azure],[ice,sky,snow,cobalt],
     [cobalt,sky,ice,lav],[snow,sky,ice]],18,stretch=.73)
p=mark(s)
for i,(y,lead,trail,z,h) in enumerate([
        (9,130,-48,-4,18),(29,138,-32,1,22),(51,116,-60,3,21),
        (71,87,-49,0,17),(97,42,-75,-2,13),(116,-4,-77,1,8),(135,-51,-99,9,6),
        (151,-106,-113,27,1)]):
    dx=trail-lead
    row=[s.point(lead+u*dx,y,z+a*h) for u,a in ((0,0),(.12,.6),(.4,1),(.61,.68),(.9,.31),(1,0),(.59,-.53),(.11,-.53))]
    if i:
        s.bridge(prev,row,[snow if i!=4 else ice,ice if i<=3 else periwinkle,
            azure if i!=5 else sky,abyss if i<6 else navy,lagoon if i%2 else ice,lilac,sky,ice])
    else:
        s.face(row[::-1],cobalt)
    prev=row
s.face(prev,ice)
ribbon(s,[(-110,151,1,27),(-42,129,3,11),(5,106,3,9),(72,68,5,19),(101,43,3,25),(94,21,1,29)],
       [chrome,pearl,teal,sky],2,.77)
ribbon(s,[(87,30,8,18),(144,31,7,13),(168,50,8,25),(149,67,.7,36)],
       [ice,sky,navy,orchid],3,.95)
ribbon(s,[(-35,9,12,-6),(-100,32,9,-11),(-144,27,6,-9),(-207,12,4,11),(-272,24,.65,22)],
       [[sky,ice,iris,navy],[periwinkle,lav,sky,azure],[lagoon,cyan,sky,cobalt]],3,.73)
shard(s,(-201,13,10),(-277,24,22),10,6,[[lav,ice,cobalt],[cyan,snow,azure]],.57)
cab(s,108,23,25,21,9,6,[navy,abyss,pearl,brass],8,8)
cab(s,111,23,31,10,4,4,[fire,chrome,gold])
for j,(x,y,z) in enumerate([(39,56,26),(-18,73,19),(-12,96,14),(-63,126,16)]):
    glint(s,x,y,z,12-j,10-j,[ice,snow,lav,chrome],9)
    if j:
        shard(s,prev,(x,y,z),1.5,1,[pearl,ice])
    prev=(x,y,z)
reflect(s,p)
# Broad nacre spine, separate from the darker membrane.
ribbon(s,[(-125,0,1,0),(-71,0,6,10),(-12,0,14,16),(57,0,12,31),(127,0,6,22),(171,0,1,0)],
       [sky,ice,periwinkle,snow],3,.68)
glint(s,49,0,40,54,30,[chrome,pearl,honey,gold],0,4,.26)
cab(s,49,0,48,17,13,12,[cobalt,sky,ice,snow])
turn(s,Matrix.Diagonal((1.06,.97,1.)))
store('Aster',s,52,'Hero.Human.Arrow')

# 05. A single bent flight feather, with gaps in the vane and an opal set
# in the quill. Individual barbs are wedge sections, never masked planes.
s=Shape()
ribbon(s,[(-188,-14,.7),(-100,-8,4),(6,4,8),(78,2,6),(144,-5,5),(191,-3,.5)],
         [ice,snow,cobalt,lagoon],4,.97)
for sign in (-1,1):
    for i in range(8):
        t=i/7
        x=-104+t*184
        root=4-10*(1.-t)**3
        size=(.36+.64*sin(pi*(.04+.89*t)))*(.93 if sign==-1 else 1.15)
        d=sign*57*size
        c=sign*7*sin(pi*t)
        path=[(x+45,root,3,0),(x+19,root+d*.32,10,5),(x-17,root+d*.74,9*(1-.7*(i in (2,6))),c),
              (x-(76-40*t)*size,root+d+(17 if sign==1 else 0),.46,c+sign*5)]
        ribbon(s,path,[[azure,sky,cobalt,navy],
              [ice if i%2 else sky,snow if sign==1 else orchid,iris,cobalt],
              [lav if i<3 else ice,cyan,azure,lav]],2,.64)
ribbon(s,[(-171,-12,.4,4),(-91,-6,1.8,8),(18,5,3.4,12),(85,1,2.8,10),(147,-5,1,6)],metal,3,.62)
scale_arc(s,108,-3,8,36,24,3.7,metal,n=17)
facet(s,(108,-3,9),(23,12,12),6,[cobalt,navy,[sky,iris,ice],[sky,snow,lav]],10,.55)
ribbon(s,[(-70,-15,.72,-4),(-98,-44,2,-4),(-149,-23,3,7),(-155,6,2.2,10),(-124,11,.4,5)],metal,4,1)
shard(s,(132,-4,0),(192,-3,0),9,8,[[sky,cobalt,navy],[snow,ice,lagoon]],.36)
store('Frostpin',s,-118,'Hero.Human.Bow')

# 06. A long rifled bolt. The offsets follow one helical groove rather
# than the stabilizers on the other, slower shell.
s=Shape()
s.lathe(10,[(-148,0),(-123,21),(-111,27),(-106,23),(-95,23),(-84,26),(-38,22),
            (-26,24),(-22,16),(0,14),(11,17),(101,16),(130,11),(167,0)],
        [[hot,fire],ink,brass,oak,chrome,[ink,onyx,black],brass,chrome,[hot,fire],brass,
         [gold,honey,lip,chrome],copper,[chrome,fire,gold]],18)
for i in range(3):
    part=Shape()
    for j in range(13):
        a=tau*(j/15.+i/3.)
        x=10+j*7.6
        row=[part.point(x+dx,cos(a)*r,sin(a)*r) for dx,r in [(0,15),(-5,22),(0,25),(6,22)]]
        if j:
            part.bridge(prev,row,[brass,honey,chrome,oak])
        else:part.face(row[::-1],brass)
        prev=row
    part.face(prev,gold)
    join(s,part)
for j in range(6):
    a=j*60
    s.lathe(4,[(-110,0,25),(-99,5,25),(-45,4,22),(-36,0,21)], [brass,[fire,hot,lemon,copper],chrome],a)
    s.knife([(-133,34),(-112,21),(-87,20),(-104,30)],a,9,[ink,brass,gold,copper])
crown(s,10,-89,-80,26,31,[gold,brass,chrome],18)
crown(s,10,-37,-26,24,31,[gold,oak,chrome],18)
store('Ratchet',s,884,'Hero.VillV.Burst')

# 07. An orrery shell with a visible clock, a domed cap, dark cooling ribs,
# a chambered muzzle and counterweights. Larger and blunt in profile.
s=Shape()
s.lathe(12,[(-152,0),(-129,29),(-141,47),(-121,51),(-110,39),(-88,39),(-72,61),
        (-14,64),(7,66),(54,62),(78,56),(88,56),(119,43),(139,23),(144,0)],
       [[fire,hot],oak,[honey,brass],ink,[hot,fire],copper,[ink,black,oak],brass,
       [lip,brass,oak],black,chrome,[honey,gold,lip],[gold,chrome,honey],[hot,fire]],15)
crown(s,12,-77,-58,57,74,[brass,[honey,oak,brass],chrome],15)
crown(s,12,54,73,59,67,[ink,lip,chrome],15)
for i in range(8):
    a=i*45
    s.knife([(-119,40),(-91,73),(-42,70),(-31,54)],a,23,[brass,honey,ink,copper],(-81,56))
    s.lathe(6,[(-148,0,59),(-118,11,57),(-92,11,57),(-85,0,54)],
            [[fire,hot],black,[gold,brass]],a)
    s.knife([(7,56),(54,78),(74,65),(101,44)],a,28,[gold,ink,brass,honey],(58,64))
# Brass rim with raised tick marks and two hands.
facet(s,(0,0,64),(58,58,13),16,[brass,honey,[gold,chrome],ink])
scale_arc(s,0,0,76,47,47,6,[chrome,honey,brass,oak],18)
for i in range(12):
    a=i*pi/6
    shard(s,(29*cos(a),29*sin(a),79),(42*cos(a),42*sin(a),79),
          3.4 if i%3 else 5.8,3,[gold,pearl])
for a,b in [((0,0,80),(19,31,81)),((0,0,80),(-25,8,81))]:
    shard(s,a,b,4,3,[[gold,honey],[chrome,pearl]],.26)
cab(s,0,0,83,11,11,7,[red,ruby,fire])
store('Foundry',s,-296,'Hero.VillV.Cannon')

# 08. A coiled jade viper, rolling into the strike. The head is kept
# forward while the tail forms a reverse S behind it.
s=Shape()
ribbon(s,[(-203,53,.65,-7),(-139,21,6,-2),(-111,-35,10,-11),(-58,-67,15,-7),
          (-14,-51,21,9),(-13,-8,22,17),(-52,44,19,7),(-31,69,19,-12),
          (20,58,24,-19),(49,17,24,-11),(102,0,25,0)],
       [[pool,leaf,teal,fir],[petrol,pool,leaf,fir],[lagoon,fir,leaf,pool],[teal,pool,fir,leaf]],4,.93)
ribbon(s,[(-195,47,.42),(-143,17,1.4,5),(-115,-36,2,-2),(-59,-63,3,8),(-16,-49,4,29),(-16,-7,4,38),
          (-54,44,4,26),(-31,69,4,7),(20,58,4,5),(49,17,3,12),(75,0,.7,27)],
       [venom,leaf,petrol,seafoam],4,.89)
s.lathe(8,[(41,0),(76,34),(109,40),(155,21),(175,0)],
        [[fir,leaf],[teal,fir,lagoon],[leaf,pool,teal],[leaf,venom,petrol]],22.5,stretch=.69)
p=mark(s)
ribbon(s,[(23,82,.43,3),(54,62,11,5),(88,42,14,8),(97,21,3,0)],
       [petrol,teal,leaf,seafoam],3,.78)
ribbon(s,[(37,58,.45,16),(78,37,8,23),(128,29,5,21),(144,17,.5,12)], [leaf,venom,teal,pool],3,.65)
cab(s,110,24,20,16,9,6,[ink,petrol,onyx,ink],8,13)
cab(s,113,24,24,8,6,5,[venom,leaf,seafoam])
shard(s,(113,19,29),(114,29,29),2.5,1.7,[fir,ink])
ribbon(s,[(132,17,5,0),(159,22,6,7),(189,11,.38,13)],[venom,seafoam,pool,leaf],4,.81)
ribbon(s,[(157,0,3,2),(191,0,2,1),(216,11,.4,0)],[venom,leaf,lagoon,fir],3)
reflect(s,p)
facet(s,(89,0,28),(14,16,8),4,[honey,chrome,[teal,leaf],[pool,venom]])
store('Adder',s,-85,'Hero.Mobius.Projectile')


# 09. A pair of crescent sabres around a spinning handle. The two large
# negative spaces leave the centre of the chakram clear at board scale.
s=Shape()
for a in (0,180):
    p=Shape()
    scale_arc(p,0,-3,0,115,114,23,[pearl,honey,brass,oak],23,-23,148,.95)
    scale_arc(p,0,-3,15,120,119,6,[pool,lagoon,petrol,teal],19,-19,128,.94)
    scale_arc(p,0,-3,5,139,138,5,[pearl,chrome,gold,brass],16,1,108,.89)
    ribbon(p,[(6,0,6),(62,21,13),(96,1,9),(114,-37,1)], [gold,honey,brass,chrome],3,.88)
    ribbon(p,[(21,0,1),(55,45,5),(89,58,9),(101,42,1)],[lagoon,pool,ink,brass],3,.71)
    shard(p,(47,22,8),(59,-38,10),10,7,[gold,[pearl,honey,brass]],.61)
    cab(p,59,-20,14,6,7,6,[pool,fir,leaf])
    join(s,p,Matrix.Rotation(radians(a),3,'Z'))
s.lathe(8,[(-79,0),(-53,8),(-18,9),(0,14),(18,9),(53,8),(79,0)],
      [chrome,[ink,brass],gold,gold,[ink,brass],chrome],22.5)
glint(s,0,0,15,48,51,[chrome,honey,brass,gold],0,4,.34)
cab(s,0,0,28,18,19,17,[lagoon,leaf,pool,fir,seafoam])
store('Sunwheel',s,805,'Hero.Pardo.Throw',True)

# 10. A solid enamel cat token. Even the paw pads have bevels, with the
# four toes on the same side as the ears and a curled bell below the heel.
s=Shape()
facet(s,(0,0,0),(102,99,14),24,[oak,brass,teal,fir],rot=7.5,table=.91)
scale_arc(s,0,0,11,103,101,11,[chrome,gold,brass,honey],32)
scale_arc(s,0,0,16,88,87,3,[pool,seafoam,teal,lagoon],22)
p=mark(s)
s.knife([(29,69),(89,38),(115,100)],0,33,[chrome,honey,brass],(83,69))
part=Shape()
part.knife([(52,71),(86,56),(101,85)],0,19,[cinnabar,lightrose,peony])
join(s,part,offset=(0,0,11))
for x,y,a,rx,ry in [(50,23,5,24,19),(25,59,25,18,15)]:
    facet(s,(x,y,19),(rx,ry,15),10,[oak,honey,[lip,honey,chrome],[lightrose,'ff905a1','ffb5831']],a)
    cab(s,x+5,y-4,32,6,5,2,[fire,pearl])
reflect(s,p)
# A soft continuous three-lobed pad under the four toes.
outline=[(-73,0),(-79,18),(-74,34),(-63,45),(-44,46),(-30,34),(-21,28),
        (-7,24),(6,14),(10,0),(6,-14),(-7,-24),(-21,-28),(-30,-34),
        (-44,-46),(-63,-45),(-74,-34),(-79,-18)]
stack=[s.point(-37,0,9)]
for radius,z,cols in [(1,14,honey),(1,19,chrome),(.91,25,'e66c4f0'),(.74,30,'ff99611'),
        (.57,33,'ffaf841'),(.23,35,'ffb7891')]:
    ring=[s.point(-37+(x+37)*radius,y*radius,z) for x,y in outline]
    s.bridge(stack,ring,cols)
    stack=ring
s.bridge(stack,[s.point(-37,0,36)],'ffc0891')
glint(s,-31,0,36,10,18,[pearl,chrome,blush,fire])
scale_arc(s,-117,0,0,16,16,5,metal,12)
facet(s,(-144,0,0),(20,16,10),8,[brass,chrome,pool,teal])
store('LuckyPaw',s,-132,'Hero.Pardo.Leap',True)





# 11. A broad wash of pigment. Each sweep is supported on the board.
# The five coats have different brush directions and frayed leading edges.
s=Shape()
for i,(dye,shadow,top,x0,x1) in enumerate([
    (blush,plum,lightrose,-205,201),(periwinkle,navy,lilac,-229,234),
    (ice,sky,snow,-250,250),(seafoam,lagoon,cyan,-211,238),(butter,brass,lemon,-161,186)]):
    y=(2-i)*29
    knots=[(x0,y*.31,.5),(-128,y*.53-23,7),(-76,y*.81-14,13),(-32,y+2,16),
           (28,y*.93+19,14),(93,y*.74+4,16),(147,y*.83-19,14),(x1-22,.82*y-11,8),(x1,.8*y,.45)]
    ribbon(s,[(x,v,w,2-abs(i-2)*2.3) for x,v,w in knots],
         [[dye,shadow,dye,shadow],[top,dye,shadow,shadow],[dye,top,shadow,dye]],2,.34)
    ribbon(s,[(x,v+3,w*.19,8-i*.9) for x,v,w in knots[1:]], [top,dye,top,top],1,.66)
    for j in range(2):
        cx=x1+(8 if i!=2 else -43)-14*j
        cy=y*1.14+12*j-7
        cab(s,cx,cy,2,11-j*5,6-j*1.4,5,[dye,shadow,top],6,17)
for sign,x in [(1,49),(-1,-23)]:
    ribbon(s,[(x-68,sign*52,.47),(x-25,sign*90,2),(x+46,sign*99,3),
              (x+135,sign*52,.4)], [ice,sky,lilac,blush],3,.74)
for x,y,r in [(177,-8,26),(52,66,14),(-69,-57,18),(99,-67,8),(-175,25,7)]:
    glint(s,x,y,9,r*1.2,r,[pearl,lightrose,chrome,snow],18,5,.39)
    cab(s,x,y,14,r*.3,r*.3,5,[ice,snow,lav],5)
store('Polaris',s,-74,'Hero.Griseo.Projectile')

# 12. Five taut strings plucked at the muzzle, a travelling wave of
# brass harmonics and gilded eighth notes between them.
s=Shape()
for lane in range(-2,3):
    nodes=[]
    for j in range(9):
        t=j/8
        x=-252+504*t
        y=lane*(4+17*sin(pi*t)) + 17*sin(t*tau)*sin(pi*t)
        w=(2.65 if lane else 5.2)*(.21+sin(pi*t)**.49)
        nodes.append((x,y,w,lane*1.3+4*sin(t*tau+lane*.17)))
    ribbon(s,nodes, [bright,chrome,honey,fire] if lane else [fire,lemon,chrome,pearl],1,1)
for j,(x,r) in enumerate([(-71,31),(14,50),(107,73),(171,93)]):
    scale_arc(s,x,0,-1,31+j*4,r,3.8+j*.47,[ruby,gold,chrome,red],12,-91,182,.85,7)
    scale_arc(s,x-11,0,5,29+j*4,r*.91,1.8,[butter,chrome,honey,pearl],9,-75,150,.8,-6)
def quaver(x,y,z):
    cab(s,x,y,z,14,22,11,[pearl,ruby,cinnabar,ruby],8,27)
    shard(s,(x-6,y+12,z),(x+43,y,z+2),4.1,4.7,[bright,[ruby,hot]],.6)
    ribbon(s,[(x+43,y,3.2,z+2),(x+30,y-22,8,z),(x+12,y-35,.6,z)],
           [ruby,rose,chrome,cinnabar],2,.9)
for x,y in [(-143,37),(-47,-60),(39,60),(123,-53)]:
    quaver(x,y,19)
glint(s,205,0,5,44,21,[pearl,fire,lemon,bright])
ribbon(s,[(-208,0,1,0),(-105,-37,3,7),(-32,-25,5,3),(22,-6,2,-9),
          (63,35,4,-6),(102,52,6,0),(167,32,.4,3)],[red,wine,chrome,cinnabar],2)
store('Cadence',s,58,'Hero.Eden.Projectile')


# 13. The hanging gilded crest feeds the fork below it. A lightning
# discharge is always drawn from cloud to ground, never as a thrown moth.
s=Shape()
golden=["fff0996","ffea966","ef93284","ffe38c5"]
corona=["ffcd3d3","fc81212","90247c2","ca74ee3"]
stroke=[(-252,0,1),(-228,-5,4),(-200,4,5),(-167,-7,7),(-126,-3,6.5),
        (-103,-16,8),(-75,8,6),(-36,25,7),(-47,-9,9),(-6,-21,6),
        (42,-12,7),(79,-27,6),(53,11,7),(108,22,6),(128,12,5),(165,25,4),
        (185,-2,5),(210,-8,3),(252,0,.4)]
def discharge(knots, scale=1., height=0):
    line=[(x,y,w*scale,height+sin(i*2.37)*4) for i,(x,y,w) in enumerate(knots)]
    ribbon(s,[(x,y,w*1.64,z-3) for x,y,w,z in line],corona,1,.67)
    ribbon(s,[(x,y,w,z+4) for x,y,w,z in line],golden,1,.8)
discharge(stroke)
bends=[]
for limb in [
    [(-167,-7,3.3),(-150,-34,3),(-118,-42,2),(-112,-62,1.7),(-78,-71,.4)],
    [(-76,7,4),(-53,36,3),(-42,51,1.8),(-20,50,2.7),(-28,67,1.5),(7,98,.5)],
    [(-47,-9,4.4),(-13,-38,3.6),(31,-46,3.6),(25,-69,2.7),(66,-65,2),(103,-90,.45)],
    [(52,10,3),(74,35,2),(115,60,3.1),(145,51,3.2),(169,82,.7)],
    [(128,12,3.2),(160,-25,2.8),(193,-35,1.8),(200,-55,1.4),(234,-59,.36)],
    [(164,25,3.2),(200,24,2.5),(212,47,1.4),(242,54,.38)],
]:
    # The first forks open above the floating number. Leave the vertical
    # end points and the attachment of each branch unchanged.
    u=limb[0][0]
    lift=min(.86,max(0.,(.92-u/116.)*.49))
    expand=[(x-(20+84*lift)*sin(pi*i*.58/(len(limb)-1)),
             y*(1.+(.15+.23*lift)*i/(len(limb)-1)),w)
            for i,(x,y,w) in enumerate(limb)]
    bends.append(expand)
    discharge(expand,1.29,-3)
for (u,k),knot in zip([(0,3),(1,2),(2,3),(3,2),(4,2)], [[(-187,-72),(-196,-99),(-173,-111)],[(-88,61),(-99,80),(-68,102)],
             [(-40,-81),(-15,-102),(-5,-124)],[(84,67),(105,94),(158,120)],
             [(168,-35),(201,-32),(214,-54)]]):
    x0,y0,_=bends[u][k]
    knot=[(x+x0-knot[0][0],y+y0-knot[0][1]) for x,y in knot]
    ribbon(s,[(x,y,2.8-1.24*i,-2.) for i,(x,y) in enumerate(knot)], [lav,bright,iris,violet],1)
# A small heraldic butterfly, anchored near the upper tip of the arc.
p=mark(s)
ribbon(s,[(-178,5,4,5),(-192,33,8,5),(-202,55,5,9),(-214,75,.5,13)], [gold,pearl,iris,lav],2)
ribbon(s,[(-176,6,4,1),(-163,32,6,3),(-168,49,8,12),(-188,61,2,14),(-207,63,.5,14)],
       [navy,iris,violet,lav],2)
ribbon(s,[(-170,5,.5),(-146,18,5,0),(-132,32,.6)], [lav,iris,chrome,petunia],2)
scale_arc(s,-171,0,-5,22,86,2.4,[chrome,fire,pearl,lav],12,6,161,.94)
reflect(s,p)
glint(s,-174,0,9,37,18,[pearl,lemon,fire,chrome])
for x,y,r in [(-37,24,11),(58,11,13),(184,-3,9),(-150,-64,7),(120,98,7),(40,-73,5)]:
    glint(s,x,y,12,1.6*r,r,[gold,fire,lav,pearl],13)
store('Vesper',s,64,'Hero.Aponia.Projectile')


# 14. A rough ice floe cleaved along unequal prism axes. Short fractured
# shafts cross the large crystal, with pale pressure seams on its surface.
s=Shape()
s.lathe(6,[(-116,0),(-91,26),(-67,43),(-44,41),(64,24),(124,10),(161,0)],
    [[iris,azure,sky],[lagoon,ice,cobalt],[cyan,azure,ice],[sky,navy,ice,lagoon,azure,snow],
     [cyan,ice,cobalt],[ice,sky,snow]],30,stretch=.78,helix=3)
for i,(a,b,w) in enumerate([((-110,-71,8),(15,6,3),21),((-51,-73,-9),(31,0,8),14),
             ((-101,64,12),(-55,-3,6),18),((-103,4,-64),(-28,3,-4),14),
             ((-34,25,7),(12,80,24),22),((9,16,-14),(56,61,-14),12),
             ((34,9,24),(-25,-12,72),16),((-154,-36,21),(-108,-38,14),10)]):
    f=Vector(b)-Vector(a)
    obj=Shape()
    obj.lathe(5,[(0,0),(.31*f.length,w),(.76*f.length,w*.91),(f.length,0)],
             [[cobalt,ice,sky],[lagoon,azure,sky,ice,navy],[ice,cobalt,cyan]],i*7,stretch=.69)
    join(s,obj,Vector((1,0,0)).rotation_difference(f.normalized()).to_matrix(),a)
for a in (0,69,146,211,301):
    obj=Shape()
    for x,y in [(-50,28),(2,11)]:
        ribbon(obj,[(x-46,6,.5,37),(x,-6,1.8,35),(x+5,9,1,31),(x+53,y,.38,19)], [cyan,ice,azure,sky],2)
    join(s,obj,twist(a))
store('Rime',s,302,'Combat.Projectile')

# 15. A broken volcanic core. Each separated shell plate is a cooled
# basalt cap above a continuous incandescent inner surface.
s=Shape()
s.lathe(9,[(-103,0),(-31,41),(19,61),(73,54),(106,28),(112,0)],
       [[hot,fire],[copper,gold,fire],[hot,fire],[gold,bright,fire],[hot,fire]],19,helix=11)
for i in range(7):
    a=tau*i/7
    part=Shape()
    y=60+3*sin(i*8.)
    part.knife([(-34,y-10),(-7,y+10),(38,y+17),(69,y+6),(76,y-12),(10,y-6)],
        0,50,[red,oak,ink,black,saddle,lip],(15,y+4))
    part.knife([(69,y+1),(98,y-8),(111,16),(88,20)],0,40,[ink,red,copper,saddle],(91,39))
    join(s,part,twist(i*360/7+6))
# A broken cap with a long, single flame plume folding back into a spray.
ribbon(s,[(-254,28,.45,-8),(-200,-10,6,-14),(-150,-7,12,-19),
        (-105,33,14,-18),(-72,54,9,-2),(-22,41,19,6),(25,40,5,9)],
       [[red,hot,lip,oak],[lip,lemon,red,copper],[copper,chrome,red,hot]],3,.92)
ribbon(s,[(-152,-88,.45,0),(-120,-52,7,15),(-79,-47,15,10),(-35,-50,20,6),
        (-13,-34,11,14),(5,-42,.42,5)], [hot,copper,oak,gold],3,.75)
ribbon(s,[(-117,113,.5,6),(-63,76,6,0),(-17,84,12,1),(0,63,8,2),(22,42,.6,12)],
       [hot,copper,red,lemon],3,.94)
for i in range(7):
    x,y,z=((-188,54,4),(-85,-78,0),(-114,70,33),(-44,124,-10),
           (0,-98,32),(-165,-46,-31),(77,84,21))[i]
    shard(s,(x-16,y+8,z+1),(x+17,y-5,z-1),11,9,[[oak,black,red],[copper,hot,ink]],.56)
ribbon(s,[(-181,2,.6),(-138,-4,9),(-78,7,19),(-18,0,20)], [hot,fire,red,lemon],3,.91)
turn(s,Matrix.Diagonal((1.,.93,1.)))
store('CinderEye',s,125,'Monster.Eye.Blast')

# 16. The boss fires an opening eye, framed by jagged lashes. Discrete
# corruption blocks trail out of the heavy end of the barb.
s=Shape()
s.lathe(8,[(-211,0),(-123,8),(-38,12),(27,24),(102,28),(173,17),(221,0)],
       [[wine,ruby],[red,rose],[ruby,black,rose],[ruby,cinnabar],[rose,ruby],[ruby,rose,blush,wine]],22.5)
p=mark(s)
ribbon(s,[(-71,0,5,2),(-3,43,11,3),(61,70,17,-1),(130,53,13,6),(210,0,.8,4)],
      [[rose,red,ink,night],[ruby,black,wine,ink],[peony,auburn,wine,rose]],2,1)
ribbon(s,[(-64,0,1,9),(20,39,5,14),(62,51,5,16),(120,40,6,16),(197,0,1,9)],
      [cinnabar,ruby,peony,blush],2,.84)
for a,b,c in [((-26,41,0),(-167,79,14),19),((54,62,0),(-6,113,0),13),((120,48,0),(99,91,-14),10)]:
    shard(s,a,b,c,c*.61,[[auburn,red,night,wine],[black,wine,ruby,night]],.34)
shard(s,(-181,23,0),(27,24,2),10,7,[[night,wine],[wine,ruby]],.77)
reflect(s,p)
facet(s,(71,0,8),(84,40,16),12,[ink,black,[auburn,plum],[wine,red,peony,ruby]],0,.76)
facet(s,(71,0,26),(46,42,11),10,[ink,ruby,[rose,blush,cinnabar],[cinnabar,rose,ruby,lightrose]])
cab(s,71,0,38,13,41,9,[ink,black,night,plum])
glint(s,87,17,46,14,16,[lav,pale,blush,rose])
for i,(x,y,z,w) in enumerate([(-104,7,16,12),(-143,22,18,7),(-128,-21,4,12),(-173,-34,5,8),
           (-161,8,9,4),(-180,46,-6,6),(-68,-64,20,11),(-26,67,3,5),(-77,27,11,8),(-188,-15,3,8)]):
    box=Shape()
    box.lathe(4,[(-w,w*1.3),(w,w*1.3)],[[ink,ruby,wine,rose]],45)
    join(s,box,Matrix.Rotation(radians((i-4)*9),3,'Y'),(x,y,z))
store('Briar',s,-69,'Boss.Corruption.Basic')


save()
