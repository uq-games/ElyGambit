"""Negative controls for offline binding and sampling gates. No editor instance required."""
import unittest
from audit import HERE, read, evaluate, check_model
from evidence import trace, projection


class Bindings(unittest.TestCase):
    def setUp(self):
        self.models = read(HERE/"Systems.json")
        self.bindings = read(HERE.parent/"Cues.json")
        self.bullet = self.bindings["GameplayCue.Hero.VillV.Burst"]["appearance"]
        self.muzzle = self.bindings["GameplayCue.Hero.VillV.Basic"]["appearance"]

    def invalid(self, issue):
        with self.assertRaisesRegex(ValueError, issue):
            evaluate(self.models, self.bindings)

    def test_canonical(self):
        self.assertEqual(evaluate(self.models,self.bindings)["systems"],len(self.models))

    def test_domain_rejects_combat_ring(self):
        self.models["Human.StarSea"]["layers"][0]["material"] = "Prism"
        self.invalid("Bad ground plane Human.StarSea")

    def test_domain_rejects_short_cycle(self):
        self.models["Human.StarSea"]["layers"][0]["life"] = 3.03
        with self.assertRaisesRegex(ValueError, "Star sea must cover"):
            evaluate(self.models, self.bindings, full=True)

    def test_domain_rejects_missing_intro_time(self):
        self.models["Human.StarSea"]["layers"][0]["life"] = 8.0
        with self.assertRaisesRegex(ValueError, "Star sea must cover"):
            evaluate(self.models, self.bindings, full=True)

    def test_domain_rejects_instigator_rotation(self):
        self.bindings["GameplayCue.Hero.Human.StarSea"]["appearance"]["origin"] = "Contact"
        with self.assertRaisesRegex(ValueError, "Star sea grid must align"):
            evaluate(self.models, self.bindings, full=True)

    def test_wrong_contact(self):
        self.bindings["GameplayCue.Hero.Aponia.Projectile"]["appearance"]["contactSystem"] = self.bullet["system"]
        self.invalid("Stale Aponia.Contact")

    def test_lingering_impact(self):
        self.models["Griseo.Contact"]["layers"][0]["life"] = .24
        self.invalid("Surface response outlives")

    def test_swapped_floor_alignment(self):
        self.models["Eden.Contact"]["layers"][0]["floor"] = False
        self.invalid("Surface response outlives")

    def test_bad_stroke(self):
        look = self.bindings["GameplayCue.Hero.Aponia.Projectile"]["appearance"]
        for field, value in [("shotPath", "Beam"), ("spanLimit", 1251), ("contactHold", float("nan")),
                             ("contactHold", .26), ("sockets", ["Hand"]), ("arcLift", 10)]:
            before = look.copy()
            with self.subTest(field=field, value=value):
                look[field] = value
                self.invalid("Invalid stroke")
            look.clear()
            look.update(before)

    def test_no_rotation_into_the_board(self):
        self.bindings["GameplayCue.Hero.Griseo.Projectile"]["appearance"]["bankLimitDegrees"] = 1
        self.invalid("Invalid stroke")

    def test_chord_must_start_on_the_gun(self):
        self.bindings["GameplayCue.Hero.Eden.Projectile"]["appearance"]["sockets"] = []
        self.invalid("Invalid stroke")

    def test_no_afterimage_on_unrelated_shots(self):
        self.bullet["contactHold"] = .11
        self.invalid("Unexpected stroke")

    def test_shortened_body(self):
        ref = read(HERE/"Flight.json")["Hero.Human.Arrow"]
        ref["dimensions"][0] = ref["dimensions"][1]*1.55
        with self.assertRaisesRegex(ValueError, "Unclear longitudinal axis"):
            check_model(ref, None)

    def test_flight_source_identifies_selected_body(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory
        model = read(HERE/"Flight.json")["Hero.VillV.Burst"]
        with TemporaryDirectory() as folder:
            source = Path(folder)
            with self.assertRaisesRegex(ValueError, "Source drift"):
                check_model(model, source)
            (source/(model["name"]+".fbx")).write_bytes(b"other prop")
            with self.assertRaisesRegex(ValueError, "Source drift"):
                check_model(model, source)

    def test_invalid_arc(self):
        self.bullet["arcLift"] = float("nan")
        with self.assertRaisesRegex(ValueError, "Invalid arc"):
            evaluate(self.models,self.bindings,full=True)

    def test_arc_on_flash(self):
        self.muzzle["arcLift"] = 200
        with self.assertRaisesRegex(ValueError, "Invalid arc"):
            evaluate(self.models,self.bindings,full=True)

    def test_combat_template(self):
        source = self.bindings["GameplayCue.Board.Merge"]["appearance"]
        target = self.bindings["GameplayCue.Board.Spawn"]["appearance"]
        for prop in ("origin", "height", "lifetime", "scale"):
            target[prop] = source[prop]
        with self.assertRaisesRegex(ValueError, "Template tuning"):
            evaluate(self.models, self.bindings, full=True)

    def test_reused_hero_on_ordinary_evade(self):
        from audit import distinct_combat
        self.bindings["GameplayCue.Combat.Evade"]["appearance"]["system"] =             self.bindings["GameplayCue.Hero.Sakura.Evade"]["appearance"]["system"]
        with self.assertRaisesRegex(ValueError, "Reused effect"):
            distinct_combat(self.bindings)

    def test_missing_board_teleport(self):
        del self.models["Board.Teleport"]
        with self.assertRaisesRegex(ValueError, "shared cue"):
            evaluate(self.models, self.bindings, full=True)

    def test_unbound_ward(self):
        del self.bindings["GameplayCue.Hero.Griseo.Bubble"]["appearance"]["whileActive"]
        with self.assertRaisesRegex(ValueError,"Unbound active state"):
            evaluate(self.models, self.bindings, full=True)

    def test_lost_boss(self):
        del self.models["Corruption.Rage"]
        with self.assertRaisesRegex(ValueError,"Missing hero or boss"):
            evaluate(self.models, self.bindings, full=True)

    def test_wall_height(self):
        self.models["Corruption.Barrier"]["layers"][0]["wall"][1] = float("inf")
        self.invalid("Bad divider")

    def test_wrong_hero(self):
        self.bullet["system"] = self.muzzle["system"]
        self.invalid("Stale")

    def test_homonymous_emitter(self):
        self.models["Hua.Basic"]["layers"][1]["name"]=self.models["Hua.Basic"]["layers"][0]["name"]
        self.invalid("emitters")

    def test_no_trajectory(self):
        self.bullet["origin"]="Body"
        self.invalid("missing flight")

    def test_no_target(self):
        self.bindings["GameplayCue.Hero.Mobius.Link"]["appearance"]["bFollow"]=False
        self.invalid("detached")

    def test_missing_muzzle(self):
        self.muzzle["sockets"]=[]
        self.invalid("socket")

    def test_transient_area(self):
        for layer in self.models["Elysia.Rain"]["layers"]:
            layer["loop"]=False
        self.invalid("persist")

    def test_truncated_burst(self):
        self.bullet["lifetime"]=.01
        self.invalid("Premature")

    def test_bad_material(self):
        self.models["Hua.Impact"]["layers"][0]["design"][2]=float("nan")
        self.invalid("design")

    def test_no_ally_death(self):
        self.bindings["GameplayCue.Combat.Death"]["appearance"]["alliedSystem"] = \
            self.bindings["GameplayCue.Combat.Death"]["appearance"]["system"]
        self.invalid("Stale")

    def test_swapped_gun(self):
        self.bullet["flightMesh"]=self.bindings["GameplayCue.Hero.VillV.Cannon"]["appearance"]["flightMesh"]
        with self.assertRaisesRegex(ValueError,"Incorrect flight mesh"):
            evaluate(self.models, self.bindings, full=True)

    def test_ghost_gun(self):
        del self.bullet["flightMesh"]
        with self.assertRaisesRegex(ValueError,"Incorrect flight mesh"):
            evaluate(self.models, self.bindings, full=True)

    def test_spinning_muzzle(self):
        self.muzzle["spinDegreesPerSecond"]=11
        with self.assertRaisesRegex(ValueError,"Unexpected projectile"):
            evaluate(self.models, self.bindings, full=True)

    def test_copied_trail_with_different_paint(self):
        quill = self.models["Human.Bow"]["layers"][0]
        shot = self.models["Elysia.Projectile"]["layers"][0]
        quill["motion"][0] = shot["motion"][0]
        self.assertNotEqual(quill["light"],shot["light"])
        with self.assertRaisesRegex(ValueError, "Duplicate projectile contour"):
            evaluate(self.models, self.bindings, full=True)

    def test_wing_bank(self):
        for value in (float("nan"), -1, 45.1):
            self.bullet["bankLimitDegrees"] = value
            with self.assertRaisesRegex(ValueError, "Invalid bank"):
                evaluate(self.models, self.bindings, full=True)

    def test_invalid_inlay(self):
        for x in (float("nan"),0,123):
            self.bullet["inlay"]["a"]=x
            with self.assertRaisesRegex(ValueError,"Invalid inlay"):
                evaluate(self.models, self.bindings, full=True)

    def test_sideways_bullet(self):
        self.bullet["bSpinInPlane"]=True
        with self.assertRaisesRegex(ValueError,"Invalid spin"):
            evaluate(self.models, self.bindings, full=True)

    def test_live_prop(self):
        from evidence import physical
        key = "Prism_VillV_Burst_03"
        row = f"FX solid={key} prop=SM_Flight_Ratchet dot=1.0 offset=0.0"
        self.assertEqual(len(physical(row,[key],self.bullet)),1)
        for bad in ["",row.replace("Ratchet","Petal"),row.replace("1.0","-1.0"),
                    row.replace("0.0","5.0"),row+"\n"+row]:
            with self.assertRaises(ValueError):
                physical(bad,[key],self.bullet)

    def test_immobile_shot(self):
        positions = [(660.9,515.2)]*3
        self.assertEqual(projection("Impact","Floor",positions),0)
        with self.assertRaisesRegex(ValueError,"Stationary"):
            projection("Projectile","Flight",positions)
        with self.assertRaisesRegex(ValueError,"sustained"):
            projection("Arrow","Flight",positions[:1])
        self.assertGreater(projection("Shot","Flight",positions+[(679.8,540.)]),5)

    def test_device_instead_of_pilot(self):
        with self.assertRaisesRegex(ValueError,"Booster"):
            projection("VillV.Leap","Weapon",[(1115.5,498.8)]*5)

    def test_detached_shot_origin(self):
        name = self.bullet["system"]["refPath"].split(".")[-1]
        expected = {"VillV.Burst":(self.bullet,name)}
        row = f"FX start=VillV.Burst t=9.218 ns={name} socket=FirePoint2 gap=0.012 scale=1.0 at=V(0) flight=V(X=1) beam=V(0)"
        self.assertEqual(trace(row,expected)["VillV.Burst"][0]["gap_cm"],.012)
        with self.assertRaisesRegex(ValueError,"Wrong bone"):
            trace(row.replace("FirePoint2","None"),expected)
        with self.assertRaisesRegex(ValueError,"Transform"):
            trace(row.replace("0.012","1.000"),expected)

    def test_observed_wrong_socket(self):
        name = self.muzzle["system"]["refPath"].split(".")[-1]
        expected = {"VillV.Basic":(self.muzzle,name)}
        row = f"FX start=VillV.Basic t=9.218 ns={name} socket=FirePoint1 gap=0.000 scale=0.9 at=V(0) flight=V(0) beam=V(0)"
        self.assertEqual(len(trace(row,expected)["VillV.Basic"]),1)
        with self.assertRaisesRegex(ValueError,"Wrong bone"):
            trace(row.replace("FirePoint1","CannonFire"),expected)
        with self.assertRaisesRegex(ValueError,"Transform"):
            trace(row.replace("0.000","8.000"),expected)
        with self.assertRaisesRegex(ValueError,"Actual"):
            trace(row.replace(name,"Placeholder"),expected)


if __name__=="__main__":
    unittest.main()

