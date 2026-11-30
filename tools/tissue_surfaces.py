"""Select exposed tissue on the original GLB, before skin joints are discarded."""
import numpy as np


# Joints which carry anatomical surfaces in the ordinary hide/blood swatches.
# The same swatches serve garments, seals, fluids, gemstones and red glass.
# Keep uncertain assignments dry. Each list refers to the matching asset recipe
# in library/beasts.py, denizens.py, visitor.py or oculus.py.
_FOREARMS = ("Forearm.L", "Forearm.R")
_FORE = ("fore.L", "fore.R")
_HIND = ("hind.L", "hind.R")
_AFT = ("aft.L", "aft.R")
_HIDE = {
    "flue_keeper": _FOREARMS, "vestry_porter": _FOREARMS,
    "cistern_diver": ("Forearm.R",), "latch_bailiff": _FOREARMS,
    "knuckle_pilgrim": _FOREARMS, "quay_knocker": _FOREARMS,
    "mortuary_bellows": _FOREARMS, "choir_twin": ("Head",),
    "candle_ewe": _FORE + _AFT + ("head1", "head2", "head3"),
    "grave_shingle": _FORE + _AFT + ("body",),
    "pallbearer_sow": _FORE + _HIND + ("head",),
    "processional_hart": _FORE + _HIND + ("body",),
    "siphon_courser": _FORE + _AFT + ("mid.L", "mid.R"),
    "triptych_lynx": _FORE + _HIND + ("tail1", "tail2", "tail3"),
    "cistern_cantor": _FORE, "peal_bat": ("body", "head", "wing.L", "wing.R"),
    "margin_mantis": ("body",), "sluice_beetle": ("body",), "vault_louse": ("body",),
    "reliquary_snail": ("body", "head"), "marrow_parasol": ("hood",),
    "hem_threader": tuple(f"segment{i:02d}" for i in range(10)),
    "cradle_widow": ("Root", "Jaw") + tuple(f"{part}{i}.{side}"
                        for part in ("Leg", "Shin") for i in range(4) for side in ("L", "R")),
    "pulpit_runner": ("Lectern",), "tide_chorister": ("Throat",),
    "carrion_chandler": ("Root",),
}
_BLOOD = {
    "bridle_hound": ("head", "mandible"), "grave_shingle": ("head",),
    "catafalque_kite": ("head",), "rosary_asp": ("head",),
    "triptych_lynx": ("head",), "chasuble_ray": ("head",),
    "siphon_courser": ("body", "head", "tail"), "votive_flea": ("body",),
    "hem_threader": _HIDE["hem_threader"] + ("head",),
    "choir_clam": ("choir",), "cistern_cantor": ("head",),
    "ambulance_star": ("body",), "lamp_medusa": ("lens",),
    "peal_bat": ("head",), "choir_twin": ("Head",),
    "hearth_chimera": ("FurnaceJaw",), "ink_surgeon": ("Head",),
    "tithe_weight": ("Forearm.L",), "cistern_diver": ("Forearm.R",),
    "night_cartographer": ("Head",), "urn_groom": ("Head",),
    "quay_knocker": _FOREARMS, "ossuary_surrogate": ("Head",),
    "mirrorgraft": ("ReturnIris",), "scarlet_almoner": ("Forearm.R",),
    "last_archivist": ("IndexArm",), "marrow_notary": ("QuillArm",),
    "tide_chorister": ("Throat",), "cradle_widow": ("Jaw",),
}
for _slug, _joints in (
    ("last_visitor", ("Pendulum",) + tuple(f"Arm{i}" for i in range(6))),
    ("widows_oculus", ("UpperLid", "LowerLid")),
):
    _HIDE[_slug] = _joints
    _BLOOD[_slug] = _joints
_BLOOD["widows_oculus"] += ("Lens",)


def tissue_mask(slug, role, tiles, rgb, joints):
    """Return one boolean per vertex for vascular albedo and tissue lighting."""
    tiles = np.asarray(tiles)
    rgb = np.asarray(rgb)
    joints = np.asarray(joints)
    if role == "melee" and slug == "rose_of_thorns":
        return (tiles == 5) & np.isin(joints, tuple(f"FlowerLobe{i}" for i in range(5)))
    if role == "ranged" and slug == "comet_brood":
        return (tiles == 5) & (joints == "CometPods")
    if role not in ("beast", "denizen", "apparition"):
        return np.zeros(tiles.shape, dtype=bool)
    if slug == "warden":
        # Legacy rings/ribbons use baked tints from build_warden.py. Scarlet
        # mantle faces on the same chest joint also occupy the blood swatch.
        # The exporter quantizes vertex colours after the rings' 0/.095/.19
        # alternating shade and the ribbons' .85/1 shading.
        def baked_tint(base):
            colours = np.rint(np.outer((1., .905, .81, .85), np.asarray(base) * 255.))
            # The legacy exporter rounds via an sRGB byte before the cook.
            return np.any(np.all(np.abs(rgb[:, None, :] - colours) <= 1, axis=2), axis=1)
        muscle = (tiles == 5) & baked_tint((.34, .05, .068))
        sinew = (tiles == 4) & baked_tint((.36, .19, .15))
        return (muscle | sinew) & np.isin(joints, ("Head", "Chest"))

    # These bytes are the authored choir_flesh, hide and blood sRGB tints
    # quantized to the linear COLOR_0 values stored by the native mesh cook.
    flesh = (tiles == 5) & np.all(rgb == (130, 39, 42), axis=1)
    if slug == "sexton_scorpion":
        # Only the duct through the bell uses shell_outer (the tail's armoured
        # joints and carapace use the darker base scale tint).
        flesh |= (tiles == 11) & (joints == "tail") & np.all(rgb == (56, 85, 78), axis=1)
    elif slug == "wax_arbitrator":
        # The speaking wax face and its drooping folds share this swatch;
        # the signet, crown seals, apron and wooden stamp remain dry.
        flesh |= (tiles == 10) & (joints == "Head") & np.all(rgb == (192, 124, 65), axis=1)
    hide = (tiles == 4) & np.all(rgb == (70, 35, 27), axis=1)
    blood = (tiles == 5) & np.all(rgb == (85, 13, 16), axis=1)
    # These exact joint/tile pairs are entirely exposed skin in their recipes.
    # Their painted colour varies from the elbow bruise to the palm, or from
    # back to belly. The almoner's red collection bowl remains on Forearm.L.
    if slug in ("flue_keeper","mortuary_bellows"):
        hide |= (tiles == 4) & np.isin(joints, _FOREARMS)
    elif slug == "peal_bat":
        hide |= (tiles == 4) & (joints == "body")
    elif slug == "scarlet_almoner":
        blood |= (tiles == 5) & (joints == "Forearm.R")
    return (flesh | (hide & np.isin(joints, _HIDE.get(slug, ())))
            | (blood & np.isin(joints, _BLOOD.get(slug, ()))))


# These recipes assign the eye ellipsoids to a dedicated bone+swatch pair.
# E.g. the Terrapin eyes sit on the head while its windows are on the body.
_RED_EYES = {
    "bridle_hound": "head", "catafalque_kite": "head", "rosary_asp": "head",
    "triptych_lynx": "head", "clockglass_widow": "head", "lamp_medusa": "lens",
    "mirrorgraft": "ReturnIris",
}
_GLASS_EYES = {
    "pallbearer_sow", "grave_shingle", "sacristy_terrapin", "obol_wasp",
    "margin_mantis", "incense_train", "sluice_beetle", "vault_louse",
    "votive_flea", "pall_crane", "lantern_garpike", "reliquary_snail", "cistern_cantor",
}


def wet_eye_mask(slug, role, tiles, rgb, joints, position=None):
    """Select optical surfaces for a moist highlight with clean pupil albedo."""
    if role not in ("beast", "denizen", "apparition"):
        return np.zeros(np.shape(tiles), dtype=bool)
    blood = (tiles == 5) & np.all(rgb == (85, 13, 16), axis=1)
    glass = (tiles == 7) & np.all(rgb == (18, 76, 71), axis=1)
    if slug in _RED_EYES:
        eye = joints == _RED_EYES[slug]
        if slug in ("mirrorgraft", "lamp_medusa"):
            # The pale central pupil is a separate wax inlay on the same iris.
            return eye & (blood | (tiles == 10))
        return eye & blood
    # BodyPlan.eye builds a glass cornea and separate iron pupil on these sockets.
    sockets = {"carrion_chandler": "WickHead", "cradle_widow": "Jaw", "shutter_saint": "Root"}
    if slug in sockets:
        return (joints == sockets[slug]) & glass
    if slug in _GLASS_EYES:
        return (joints == "head") & glass
    if slug == "candle_ewe":
        return np.isin(joints, ("head1", "head2", "head3")) & glass
    if slug == "font_hydra":
        return np.isin(joints, ("neck1", "neck2", "neck3")) & glass
    if position is not None:
        # Rest-space gaps between disconnected pieces separate eye and adjacent
        # tissue on the same named joint; the cook rejects any split triangles.
        if slug == "widows_oculus":
            return (joints == "Lens") & (glass | (blood & (position[:, 2] > .125)))
        if slug == "peal_bat":
            # The bat's mouth and tongue pass between the eyes. Match the
            # two rest ellipsoids authored by beasts.eyes().
            delta = np.column_stack((np.abs(position[:, 0]) - .078,
                                     position[:, 1] - 1.30, position[:, 2] - .214))
            radius = np.sum((delta / (.032, .032, .032 * .65)) ** 2, axis=1)
            return (joints == "head") & blood & np.isclose(radius, 1., atol=.0001)
        if slug == "chasuble_ray":
            return (joints == "head") & blood & (np.abs(position[:, 0]) > .10)
        if slug == "processional_hart":
            return (joints == "head") & glass & (np.abs(position[:, 0]) < .20)
    return np.zeros(np.shape(tiles), dtype=bool)
