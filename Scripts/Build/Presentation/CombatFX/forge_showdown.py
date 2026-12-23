"""Model the two chess masters' release props in a separate Blender background process.
Run blender -b --factory-startup --python-exit-code 1 -P forge_showdown.py -- FBX_DIR REVIEW_DIR --render.
Local X is the true arc tangent. Make negative space readable at board distances.
"""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from flight_shapes import (
    Shape, begin, save, store, mark, reflect, cab, glint, shard, ribbon, facet,
    scale_arc, brass, chrome, blush, ruby, iris, violet, fire, lightrose, azure,
    rose, auburn, pale, pearl, ink, sky, wine, lilac, lav,
    cyan, seafoam, night, plum, gold, snow, peony, black
)

begin()
# A gilded arrow with a vaulted pink glass point. The white feather tips diverge into a split
# lyre. Gold thread knots the two bows together behind the rose-cut opal.
s = Shape()
s.lathe(6, [(-265,0),(-161,8,0),(-122,15),(36,11),(97,16),(283,0)],
        [[pearl,chrome,brass], [blush,pale,ruby], [auburn,rose,wine,brass], [gold,chrome,brass],
         [pearl,gold,fire,rose,pale,ruby]],30)
k = mark(s)
# Two large sweeps and the hairline at the outer edge create a recognizable, open heart.
ribbon(s, [(276,0,1,1),(146,33,16,4),(74,60,13,3),(28,24,7,6),(54,16,1,8)],
       [[pale,blush,rose,peony],[pearl,lightrose,peony,ruby],[rose,peony,blush,pearl]],3,.82)
ribbon(s, [(266,5,1,4),(149,46,4,7),(78,73,5,8),(43,62,3,7),(21,34,1,9)],
       [pearl,chrome,gold,brass],2,.91)
shard(s, (141,9,4),(62,36,7),10,7,[[rose,peony,blush,pale],[pale,blush,rose,peony]],.48)
# The crown is swept back to keep the tip legible against a diagonal lane.
ribbon(s, [(39,11,2,1),(-42,70,23,8),(-101,80,22,0),(-159,87,11,-4),(-222,132,1,13)],
       [[wine,blush,peony,rose],[rose,pale,blush,peony],[pearl,pale,lightrose,blush]],3,.68)
ribbon(s, [(26,30,1,15),(-46,76,5,21),(-114,81,6,17),(-174,96,4,13),(-222,135,1,16)],
       [chrome,pearl,gold,brass],2,1.23)
ribbon(s, [(-39,26,1,-2),(-119,48,16,-2),(-177,46,12,2),(-236,76,1,9)],
       [blush,pale,rose,ruby],2,.66)
ribbon(s, [(-124,3,1,4),(-151,23,7,2),(-209,18,5,0),(-254,38,1,5)], [chrome,lightrose,ruby,auburn],2)
ribbon(s, [(-163,12,1,15),(-82,33,5,21),(-49,18,3,25),(-24,18,1,28)], [chrome,pearl,brass,gold],2)
glint(s,-26,96,14,13,26,[chrome,pale,gold,pearl],-25,pinch=.38)
reflect(s,k)
facet(s,(9,0,14),(60,45,26),8,[wine,brass,chrome,[gold,pearl]],0,.75)
facet(s,(8,0,34),(44,34,18),8,[ruby,peony,[blush,pale,rose,peony],[lightrose,rose,blush,pale]],0,.55)
glint(s,6,0,56,30,23,[snow,chrome,pearl,fire])
cab(s,-132,0,15,22,12,9,[chrome,brass,gold,pearl])
store('RoseLyre',s,-73,'Showdown.Crystal')

# Corrosion is a broken disk with a jade slit, surrounded by rotary chitin and
# notched horns. One ring passes behind the vitreous lens, one breaks over it.
s=Shape()
malachite='04c9982'
venom='48ffa54'
fluor='bcffd86'
greenblack='032a320'
dusk='2013390'
acid='7ef0655'
scale_arc(s,16,0,-12,137,137,11,[iris,night,plum,black],20,-132,288,.75,-12)
scale_arc(s,16,0,-6,148,148,4,[violet,lav,iris,sky],12,-104,192,.72,-10)
# Heavy mandible on the leading edge and the pair of open opposing claws.
ribbon(s, [(125,-115,2,-6),(149,-81,12,-5),(164,-29,24,9),(186,-1,29,4),(166,20,22,5),
            (151,94,11,-4),(97,150,1,-13)], [black,night,iris,plum],2,1.)
ribbon(s, [(167,-53,1,19),(181,-10,9,23),(193,3,9,19),(168,30,7,16),(156,65,1,6)],
       [violet,iris,lav,sky],2)
ribbon(s, [(148,79,2,9),(94,121,13,23),(37,123,23,22),(-8,152,17,8),(-56,212,1,5)],
       [[iris,plum,night,black],[violet,iris,night,ink],[iris,lav,violet,night]],2)
ribbon(s, [(124,75,3,27),(64,108,9,39),(-4,97,12,39),(-91,114,16,28),(-198,168,1,14)],
       [[cyan,iris,plum,night],[violet,night,iris,ink],[lav,iris,black,night]],3,.86)
ribbon(s, [(-155,94,1,0),(-91,89,22,5),(-61,51,21,23),(-98,13,10,18),(-165,-17,1,12)],
       [black,dusk,iris,plum],2)
ribbon(s, [(-51,-203,1,-8),(14,-150,19,13),(77,-138,29,0),(128,-91,12,7),(86,-51,1,15)],
       [night,ink,iris,violet],3,.86)
ribbon(s, [(157,-58,1,6),(93,-98,12,23),(34,-107,23,34),(-69,-136,10,18),(-190,-135,1,9)],
       [[ink,iris,violet,plum],[black,plum,night,iris],[iris,lav,night,ink]],2)
ribbon(s, [(-201,-58,1,14),(-130,-90,17,20),(-78,-95,18,16),(-47,-63,20,8),(-83,-37,2,10)],
       [iris,plum,night,black],2,.93)
for a,b,w in [((-32,72,15),(-145,176,1),18),((64,120,8),(8,187,14),12),
              ((-43,42,1),(-208,62,-12),26),((-42,14,3),(-196,9,18),12),
              ((42,-111,-7),(-83,-172,13),13),((-54,-77,14),(-194,-109,6),18)]:
    shard(s,a,b,w,w*.93,[[lav,iris,night,plum],[ink,plum,iris,black]],.44)
# Raised enamel and cut crystal in a swept, almond-shaped rim.
facet(s,(31,0,13),(117,94,37),10,[ink,black,[plum,night,iris,ink],[iris,black,night,ink]])
facet(s,(32,0,46),(86,65,18),10,[night,iris,[iris,lav,violet,sky],[violet,lilac,iris,azure]])
facet(s,(39,1,59),(48,53,12),10,[greenblack,ink,[malachite,seafoam,venom,greenblack],[venom,acid,fluor,seafoam]])
cab(s,37,0,75,18,66,11,[ink,black,night,greenblack])
glint(s,57,22,80,17,30,[fluor,snow,lav,cyan],-15)
ribbon(s, [(-87,-29,1,34),(-45,-58,10,44),(39,-75,7,43),(120,-27,5,49),(148,5,1,37)],
       [night,iris,lav,cyan],2)
ribbon(s, [(-97,49,1,29),(-31,69,10,52),(42,72,13,55),(103,43,7,44),(151,-12,1,29)],
       [black,night,plum,violet],2)
for i,(x,y,z,w) in enumerate([(-195,4,8,10),(-214,-21,-4,8),(-161,32,21,7),(-127,-32,25,11),
                (-218,42,0,13),(-165,-89,-2,11),(-220,-108,0,6),(-175,95,9,10),(-93,150,-8,5),
                (-142,-89,18,7),(-184,-40,27,8),(-127,105,6,4),(-143,-4,2,15),(-153,-53,18,8)]):
    tones=[ink,iris,violet,night] if i%3==0 else [night,ink,iris,plum] if i%3==1 else [cyan,venom,iris,malachite]
    s.lathe(4,[(x-w,w*1.37),(x+w,w*1.37)],[tones],45,(y,z))
store('VoidMandible',s,68,'Showdown.Corruption',flat=True)
save('ElyGambit_Showdown')

