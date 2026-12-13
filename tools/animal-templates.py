# Builds outputs/CompleteEdition/BugFixes/ModObjectAnimals.h: spawn parameter strings for the Objects > Animals
# entries, taken from each animal's own native placement in the installed game's world files.
# Usage (workspace root): python work/CompleteEdition/mod-menu/animal-templates.py outputs/CompleteEdition/BugFixes/ModObjectAnimals.h
# Drops world-only keys (fade, Meridian placement IDs, quest components, async/transform flags, name).
import zipfile, re, sys
G = r"C:\Program Files (x86)\Steam\steamapps\common\Toy Story 3 Complete Edition\assets\worlds"
def blocks(world):
    t = zipfile.ZipFile(G + "\\" + world + ".zip").read(world + ".ap").decode("latin1")
    for b in re.split(r"\n\s*\[", t):
        kv = re.findall(r"^\s*([A-Za-z0-9_]+)\s*=\s*([^\r\n]*)", b, re.M)
        if kv: yield kv
drop = {"DistanceAlphaFadeStart", "DistanceAlphaFadeEnd", "cpName", "useAsSendPoint", "EnvInitClass", "ParameterSetName",
        "MeridianNameSpace", "MeridianActor_Uuid", "enableAsyncSpawn", "useCompleteTransform", "SpawnUp", "name"}
want = [  # (menu name, world, model file)
 ("Chicken", "westerntown", "Pets\\Chicken"), ("Pink pig", "westerntown", "Pets\\PigPink"), ("Brown pig", "westerntown", "Pets\\PigBrown"),
 ("Cow", "st_daycare", "Cow_Collapse\\Cow_Collapse_Bones"), ("Goat", "westerntown", "Goat\\Goat"),
 ("Cube bunny", "st_daycare", "Pets\\CubeBunny"), ("Cube cat", "st_daycare", "Pets\\CubeCat"), ("Cube dino", "st_daycare", "Pets\\CubeDino"), ("Cube octopus", "st_daycare", "Pets\\CubeOctopus"),
 ("Mr. Wobbles", "st_daycare", "Pets\\MrWobbles01"),
 ("Plastic cow", "st_daycare", "Pets\\PlasticCow"), ("Plastic elephant", "st_daycare", "Pets\\PlasticElephant"), ("Plastic giraffe", "st_daycare", "Pets\\PlasticGiraffe"),
 ("Plastic hippo", "st_daycare", "Pets\\PlasticHippo"), ("Plastic lion", "st_daycare", "Pets\\PlasticLion"), ("Plastic owl", "st_daycare", "Pets\\PlasticOwl"),
 ("Jack-in-the-box", "st_daycare", "Pets\\PlasticJack"), ("Toy phone", "st_daycare", "Pets\\PlasticPhone"),
]
cache = {}
out = []
for label, world, model in want:
    if world not in cache: cache[world] = list(blocks(world))
    hit = None
    for kv in cache[world]:
        d = dict(kv)
        if d.get("model_name", "").lower() == "characters\\" + model.lower() and d.get("PetType") != "PlasticRings":
            hit = kv; break
    assert hit, label
    parts = []
    for k, v in hit:
        if k in drop or k.endswith("_Uuid"): continue
        if k.startswith("AddComponent_") and k not in ("AddComponent_AiBehaviorControl",): continue
        if k == "shutdownDistance": v = "30"
        if k == "enableShutdown": v = "1"
        v = v.replace("\\", "/")
        if k == "model_name" and "MrWobbles01" in v: v = v.replace("MrWobbles01", "MrWobbles%02u")
        assert ";" not in v and ("%" not in v or "MrWobbles" in v), (label, k, v)
        parts.append(f"{k}={v}")
    s = ";".join(parts) + ";"
    out.append((label, s))
    print(f"{label:18} {len(s):4} {s}")
with open(sys.argv[1], "w", newline="\r\n") as f:
    f.write("// Animal spawn parameters, generated from each animal's own native placement (Western Town or\n")
    f.write("// Sunnyside) by work/CompleteEdition/mod-menu/animal-templates.py. Placement IDs and quest components are left out, so a\n")
    f.write("// spawned animal belongs to no mission. Mr. Wobbles' %02u is filled with one of its 12 colour variants.\n")
    f.write("static const char* const animalParams[]={\n")
    for label, s in out: f.write(f' "{s}", // {label}\n')
    f.write("};\n")
