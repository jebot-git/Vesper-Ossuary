"""Stage 2 Real-Sample 48 kHz Foley & Item Handling SFX Builder.

Run via:
    python3 prototypes/sfx_redesign/foley_and_items/build.py

Generates 34 close-mic 48 kHz mono PCM16 WAVs into wav/ using 100% real recorded CC0
stems and measured MIT acoustic IRs via prototypes/sfx_redesign/dsp_kit.py.
ZERO oscillator synthesis!
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SFX_ROOT = ROOT.parent
if str(SFX_ROOT) not in sys.path:
    sys.path.insert(0, str(SFX_ROOT))

import dsp_kit as dk

WAV_DIR = ROOT / "wav"
RENDER_DIR = ROOT / "renders"
WAV_DIR.mkdir(parents=True, exist_ok=True)
RENDER_DIR.mkdir(parents=True, exist_ok=True)

# ---------------------------------------------------------------------------
# 34 Real-Sample Foley & Item Handling Recipes
# Each recipe specifies: id, name, group, target_dbfs, legacy_path, description, layers
# ---------------------------------------------------------------------------
RECIPES = [
    # === FOOTSTEPS: STONE (3 distinct takes) ===
    dict(
        id="step_stone_1", name="Footstep Stone 1", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_stone_1.wav",
        description="Crisp leather boot heel strike on flagstone followed by dry mineral toe grit.",
        layers=[
            dict(stem="boot", start_s=0.0, dur_s=0.22, speed=1.02, trim_db=-34, hp_hz=55, lp_hz=4800, gain_db=0.0, ir="cage_ir", ir_wet=0.08),
            dict(stem="grit1", start_s=0.02, dur_s=0.18, speed=1.08, delay_s=0.045, hp_hz=900, lp_hz=9500, gain_db=-8.0, fade_in_ms=6, fade_out_ms=35),
        ],
    ),
    dict(
        id="step_stone_2", name="Footstep Stone 2", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_stone_2.wav",
        description="Slightly heavier stone stride with mid-sole rock scuff and short vault tail.",
        layers=[
            dict(stem="boot", start_s=0.01, dur_s=0.24, speed=0.95, trim_db=-34, hp_hz=50, lp_hz=4400, gain_db=0.0, ir="cage_ir", ir_wet=0.09),
            dict(stem="grit2", start_s=0.04, dur_s=0.19, speed=1.00, delay_s=0.052, hp_hz=850, lp_hz=9000, gain_db=-7.5, fade_in_ms=5, fade_out_ms=40),
        ],
    ),
    dict(
        id="step_stone_3", name="Footstep Stone 3", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_stone_3.wav",
        description="Quick stone footfall with crisp heel-click and trailing grit brush.",
        layers=[
            dict(stem="cmb_boots_leather_jump_01", start_s=0.02, dur_s=0.20, speed=1.12, trim_db=-34, hp_hz=65, lp_hz=5200, gain_db=-1.0, ir="cage_ir", ir_wet=0.08),
            dict(stem="grit3", start_s=0.03, dur_s=0.17, speed=1.14, delay_s=0.040, hp_hz=1100, lp_hz=10500, gain_db=-8.5, fade_in_ms=5, fade_out_ms=30),
        ],
    ),

    # === FOOTSTEPS: IRON (3 distinct takes) ===
    dict(
        id="step_iron_1", name="Footstep Iron 1", group="footsteps", target_dbfs=-2.5,
        legacy_path="audio/foley/step_iron_1.wav",
        description="Boot heel landing on iron catwalk grating, exciting short metallic deck ring.",
        layers=[
            dict(stem="boot", start_s=0.0, dur_s=0.22, speed=1.04, trim_db=-34, hp_hz=70, lp_hz=6000, gain_db=-1.0),
            dict(stem="clank", start_s=0.0, dur_s=0.28, speed=0.88, delay_s=0.012, trim_db=-36, bp_hz=(280, 5200), gain_db=-6.5, ir="cage_ir", ir_wet=0.14, fade_out_ms=65),
            dict(stem="grit1", start_s=0.05, dur_s=0.12, speed=1.25, delay_s=0.055, hp_hz=1800, gain_db=-14.0),
        ],
    ),
    dict(
        id="step_iron_2", name="Footstep Iron 2", group="footsteps", target_dbfs=-2.5,
        legacy_path="audio/foley/step_iron_2.wav",
        description="Solid iron deck footfall with secondary grate rattle and crisp cage resonance.",
        layers=[
            dict(stem="boot", start_s=0.0, dur_s=0.23, speed=0.96, trim_db=-34, hp_hz=60, lp_hz=5600, gain_db=-1.0),
            dict(stem="cmb_clank1", start_s=0.0, dur_s=0.26, speed=0.94, delay_s=0.014, trim_db=-36, bp_hz=(320, 4800), gain_db=-7.0, ir="cage_ir", ir_wet=0.14, fade_out_ms=60),
            dict(stem="bsb_iron_chain", start_s=0.10, dur_s=0.10, speed=1.35, delay_s=0.048, hp_hz=2200, gain_db=-16.0, fade_out_ms=35),
        ],
    ),
    dict(
        id="step_iron_3", name="Footstep Iron 3", group="footsteps", target_dbfs=-2.5,
        legacy_path="audio/foley/step_iron_3.wav",
        description="Brisk iron bridge stride with tight metallic clatter and heel scrape.",
        layers=[
            dict(stem="cmb_boots_leather_jump_01", start_s=0.02, dur_s=0.20, speed=1.08, trim_db=-34, hp_hz=75, lp_hz=5800, gain_db=-1.5),
            dict(stem="clank", start_s=0.02, dur_s=0.24, speed=1.08, delay_s=0.010, trim_db=-36, bp_hz=(380, 6000), gain_db=-7.5, ir="cage_ir", ir_wet=0.12, fade_out_ms=55),
            dict(stem="grit2", start_s=0.04, dur_s=0.12, speed=1.20, delay_s=0.050, hp_hz=2000, gain_db=-14.5),
        ],
    ),

    # === FOOTSTEPS: WOOD (3 distinct takes) ===
    dict(
        id="step_wood_1", name="Footstep Wood 1", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_wood_1.wav",
        description="Hollow timber plank boot fall with dry wood creak and subtle toe dust.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.20, speed=1.18, trim_db=-34, bp_hz=(65, 1400), gain_db=-2.0),
            dict(stem="boot", start_s=0.0, dur_s=0.20, speed=0.92, trim_db=-34, hp_hz=120, lp_hz=3200, gain_db=-3.5),
            dict(stem="bsb_barn_creak", start_s=0.12, dur_s=0.14, speed=1.35, delay_s=0.045, bp_hz=(320, 2600), gain_db=-11.5, fade_in_ms=10, fade_out_ms=45),
        ],
    ),
    dict(
        id="step_wood_2", name="Footstep Wood 2", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_wood_2.wav",
        description="Warm oak floorboard stride with subtle plank settle and soft sole scuff.",
        layers=[
            dict(stem="thud", start_s=0.01, dur_s=0.22, speed=1.08, trim_db=-34, bp_hz=(60, 1250), gain_db=-2.0),
            dict(stem="boot", start_s=0.0, dur_s=0.21, speed=1.00, trim_db=-34, hp_hz=110, lp_hz=3000, gain_db=-4.0),
            dict(stem="bsb_twig_snap", start_s=0.02, dur_s=0.09, speed=0.82, delay_s=0.050, bp_hz=(400, 3200), gain_db=-12.5, fade_out_ms=25),
        ],
    ),
    dict(
        id="step_wood_3", name="Footstep Wood 3", group="footsteps", target_dbfs=-3.0,
        legacy_path="audio/foley/step_wood_3.wav",
        description="Quick dry wooden stair tread with board knock and light leather brush.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.18, speed=1.28, trim_db=-34, bp_hz=(75, 1600), gain_db=-2.5),
            dict(stem="cmb_boots_leather_jump_01", start_s=0.02, dur_s=0.18, speed=1.05, trim_db=-34, hp_hz=140, lp_hz=3600, gain_db=-3.5),
            dict(stem="bsb_barn_creak", start_s=0.35, dur_s=0.12, speed=1.45, delay_s=0.038, bp_hz=(380, 2800), gain_db=-13.0, fade_in_ms=8, fade_out_ms=35),
        ],
    ),

    # === FOOTSTEPS: WET GRAVEL (3 distinct takes) ===
    dict(
        id="step_wet_gravel_1", name="Footstep Wet Gravel 1", group="footsteps", target_dbfs=-3.0,
        legacy_path=None,
        description="Firm boot heel into wet dungeon gravel with damp mud squelch and grit scatter.",
        layers=[
            dict(stem="boot", start_s=0.0, dur_s=0.20, speed=0.98, trim_db=-34, hp_hz=55, lp_hz=3200, gain_db=-3.0),
            dict(stem="bsb_mud_squelch", start_s=0.15, dur_s=0.28, speed=1.10, delay_s=0.015, hp_hz=180, lp_hz=6800, gain_db=-1.5, fade_in_ms=6, fade_out_ms=55),
            dict(stem="grit1", start_s=0.03, dur_s=0.20, speed=0.96, delay_s=0.035, hp_hz=1100, gain_db=-7.5, fade_out_ms=45),
        ],
    ),
    dict(
        id="step_wet_gravel_2", name="Footstep Wet Gravel 2", group="footsteps", target_dbfs=-3.0,
        legacy_path=None,
        description="Damp cistern gravel stride with wet heel suction and crunching pebbles.",
        layers=[
            dict(stem="boot", start_s=0.0, dur_s=0.21, speed=1.05, trim_db=-34, hp_hz=60, lp_hz=3500, gain_db=-3.5),
            dict(stem="cmb_mud_steps_01", start_s=0.05, dur_s=0.28, speed=1.06, delay_s=0.012, hp_hz=160, lp_hz=7200, gain_db=-1.5, fade_in_ms=6, fade_out_ms=50),
            dict(stem="grit2", start_s=0.02, dur_s=0.20, speed=1.08, delay_s=0.042, hp_hz=1200, gain_db=-7.0, fade_out_ms=45),
        ],
    ),
    dict(
        id="step_wet_gravel_3", name="Footstep Wet Gravel 3", group="footsteps", target_dbfs=-3.0,
        legacy_path=None,
        description="Slick wet gravel step with trailing mud pull and fine shingle brush.",
        layers=[
            dict(stem="cmb_boots_leather_jump_01", start_s=0.02, dur_s=0.19, speed=1.02, trim_db=-34, hp_hz=65, lp_hz=3400, gain_db=-4.0),
            dict(stem="bsb_mud_squelch", start_s=1.20, dur_s=0.30, speed=1.18, delay_s=0.018, hp_hz=200, lp_hz=7600, gain_db=-1.0, fade_in_ms=8, fade_out_ms=60),
            dict(stem="grit3", start_s=0.04, dur_s=0.18, speed=1.04, delay_s=0.045, hp_hz=1000, gain_db=-7.5, fade_out_ms=40),
        ],
    ),

    # === BODY & TRAVERSAL (5 cues) ===
    dict(
        id="jump", name="Jump Push-Off", group="traversal", target_dbfs=-2.5,
        legacy_path="audio/foley/jump.wav",
        description="Leather boot spring off dungeon stone paired with cloth lift and quiet effort breath.",
        layers=[
            dict(stem="cmb_boots_leather_jump_01", start_s=0.0, dur_s=0.30, speed=1.08, trim_db=-36, hp_hz=55, gain_db=0.0),
            dict(stem="brush", start_s=0.0, dur_s=0.26, speed=1.15, delay_s=0.02, hp_hz=400, lp_hz=6500, gain_db=-7.0, fade_out_ms=45),
            dict(stem="effort", start_s=0.02, dur_s=0.24, speed=1.06, delay_s=0.03, bp_hz=(180, 3200), gain_db=-10.0, fade_out_ms=55),
        ],
    ),
    dict(
        id="land", name="Heavy Landing", group="traversal", target_dbfs=-1.5,
        legacy_path="audio/foley/land.wav",
        description="Grounded two-boot impact with stone weight, grit scatter, and leather gear settle.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.32, speed=0.88, trim_db=-36, hp_hz=35, lp_hz=1800, gain_db=-1.0, drive=1.25),
            dict(stem="boot", start_s=0.0, dur_s=0.28, speed=0.90, delay_s=0.010, trim_db=-34, hp_hz=60, gain_db=-1.5),
            dict(stem="grit2", start_s=0.0, dur_s=0.26, speed=0.95, delay_s=0.028, hp_hz=700, gain_db=-6.5, fade_out_ms=60),
            dict(stem="hide", start_s=0.08, dur_s=0.24, speed=1.10, delay_s=0.045, bp_hz=(260, 4200), gain_db=-9.0, fade_out_ms=55),
        ],
    ),
    dict(
        id="climb_grip", name="Climb Handhold Grip", group="traversal", target_dbfs=-2.5,
        legacy_path="audio/foley/climb.wav",
        description="Gloved hand seizing a rough stone ledge with leather creak and grit scrape.",
        layers=[
            dict(stem="hide", start_s=0.04, dur_s=0.26, speed=1.18, trim_db=-34, bp_hz=(200, 4800), gain_db=-2.0, fade_out_ms=45),
            dict(stem="grit3", start_s=0.02, dur_s=0.20, speed=1.15, delay_s=0.025, hp_hz=900, lp_hz=8500, gain_db=-5.0, fade_out_ms=40),
            dict(stem="effort", start_s=0.04, dur_s=0.26, speed=0.98, delay_s=0.055, bp_hz=(180, 2800), gain_db=-9.5, fade_out_ms=60),
        ],
    ),
    dict(
        id="player_hurt", name="Player Hurt Impact", group="traversal", target_dbfs=-1.2,
        legacy_path="audio/foley/hurt.wav",
        description="Blunt chest impact followed by a sharp winded human outbreath.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.26, speed=0.86, trim_db=-36, lp_hz=1500, gain_db=-1.0, drive=1.35),
            dict(stem="cmb_jaw0", start_s=0.0, dur_s=0.16, speed=0.82, delay_s=0.008, trim_db=-36, lp_hz=2600, gain_db=-5.5),
            dict(stem="breath", start_s=0.02, dur_s=0.46, speed=0.96, delay_s=0.042, trim_db=-38, bp_hz=(130, 4200), gain_db=0.0, fade_out_ms=75),
        ],
    ),
    dict(
        id="player_exert", name="Player Voluntary Exert", group="traversal", target_dbfs=-3.0,
        legacy_path="audio/foley/exert.wav",
        description="Short close-mic voluntary exhale paired with subtle cloth and leather shift.",
        layers=[
            dict(stem="effort", start_s=0.0, dur_s=0.38, speed=1.02, trim_db=-38, bp_hz=(150, 4400), gain_db=0.0, fade_out_ms=65),
            dict(stem="brush", start_s=0.02, dur_s=0.22, speed=1.08, delay_s=0.02, bp_hz=(400, 5000), gain_db=-11.5, fade_out_ms=50),
        ],
    ),

    # === SPATIAL PACK, HOLSTER & ARMOUR (7 cues) ===
    dict(
        id="pack_open", name="Trail Sack Open", group="inventory", target_dbfs=-2.0,
        legacy_path="audio/foley/pack_open.wav",
        description="Brass buckle click preceding creaking quiver hide and brushed canvas opening.",
        layers=[
            dict(stem="bsb_barn_lock", start_s=0.04, dur_s=0.12, speed=1.45, trim_db=-36, hp_hz=600, gain_db=-3.0, fade_out_ms=25),
            dict(stem="cmb_quiver_leather_squeeze_02", start_s=0.06, dur_s=0.38, speed=1.08, delay_s=0.065, bp_hz=(180, 5200), gain_db=-1.0, fade_in_ms=10, fade_out_ms=60),
            dict(stem="brush", start_s=0.02, dur_s=0.30, speed=1.02, delay_s=0.14, hp_hz=500, lp_hz=7200, gain_db=-5.5, fade_in_ms=12, fade_out_ms=55),
        ],
    ),
    dict(
        id="pack_close", name="Trail Sack Close", group="inventory", target_dbfs=-2.0,
        legacy_path="audio/foley/pack_close.wav",
        description="Brushed canvas fold and hide settle resolving on a crisp brass latch snap.",
        layers=[
            dict(stem="brush", start_s=0.02, dur_s=0.22, speed=1.10, hp_hz=450, lp_hz=6800, gain_db=-6.0, fade_out_ms=40),
            dict(stem="hide", start_s=0.05, dur_s=0.26, speed=1.04, delay_s=0.08, bp_hz=(180, 4600), gain_db=-3.5, fade_out_ms=45),
            dict(stem="cmb_closure_0", start_s=0.0, dur_s=0.09, speed=1.08, delay_s=0.22, trim_db=-36, hp_hz=400, gain_db=0.0),
            dict(stem="catch", start_s=0.04, dur_s=0.10, speed=1.25, delay_s=0.23, trim_db=-36, hp_hz=900, gain_db=-4.5, fade_out_ms=25),
        ],
    ),
    dict(
        id="stash_pocket", name="Stash in Torso Pocket", group="inventory", target_dbfs=-2.5,
        legacy_path="audio/foley/stash.wav",
        description="Quick cloth-and-hide pocket slide ending in a muffled tactile seat thump.",
        layers=[
            dict(stem="brush", start_s=0.0, dur_s=0.18, speed=1.22, hp_hz=450, lp_hz=6200, gain_db=-4.0, fade_out_ms=35),
            dict(stem="hide", start_s=0.10, dur_s=0.22, speed=1.16, delay_s=0.04, bp_hz=(200, 4400), gain_db=-3.0, fade_out_ms=40),
            dict(stem="thud", start_s=0.0, dur_s=0.14, speed=1.35, delay_s=0.11, trim_db=-34, lp_hz=1100, gain_db=-4.5, fade_out_ms=35),
        ],
    ),
    dict(
        id="holster_draw", name="Holster Weapon Draw", group="inventory", target_dbfs=-1.8,
        legacy_path="audio/foley/holster_draw.wav",
        description="Retention catch release followed by crisp leather-and-steel weapon draw.",
        layers=[
            dict(stem="cmb_closure_0", start_s=0.0, dur_s=0.08, speed=1.22, trim_db=-36, hp_hz=500, gain_db=-3.0),
            dict(stem="cmb_draw_1", start_s=0.0, dur_s=0.24, speed=1.02, delay_s=0.035, trim_db=-36, hp_hz=240, gain_db=0.0),
            dict(stem="bsb_blade_scrape", start_s=0.25, dur_s=0.18, speed=1.28, delay_s=0.055, hp_hz=1800, lp_hz=11000, gain_db=-9.5, fade_in_ms=10, fade_out_ms=40),
        ],
    ),
    dict(
        id="holster_seat", name="Holster Weapon Seat", group="inventory", target_dbfs=-1.8,
        legacy_path="audio/foley/holster_seat.wav",
        description="Leather slide and settled weight ending with the brass keeper snapping shut.",
        layers=[
            dict(stem="cmb_draw_2", start_s=0.0, dur_s=0.20, speed=0.92, reverse=True, trim_db=-36, bp_hz=(220, 5200), gain_db=-4.0, fade_in_ms=8, fade_out_ms=30),
            dict(stem="thud", start_s=0.0, dur_s=0.14, speed=1.24, delay_s=0.13, trim_db=-34, lp_hz=1300, gain_db=-3.5, fade_out_ms=35),
            dict(stem="bsb_barn_lock", start_s=0.06, dur_s=0.11, speed=1.50, delay_s=0.16, trim_db=-36, hp_hz=700, gain_db=-1.0, fade_out_ms=25),
        ],
    ),
    dict(
        id="armour_equip", name="Armour Plate Equip", group="inventory", target_dbfs=-1.8,
        legacy_path="audio/foley/armour_equip.wav",
        description="Armour plate sliding beneath a leather strap with iron links and buckle catch.",
        layers=[
            dict(stem="hide", start_s=0.02, dur_s=0.34, speed=1.00, bp_hz=(180, 4800), gain_db=-3.0, fade_out_ms=55),
            dict(stem="bsb_iron_chain", start_s=0.08, dur_s=0.24, speed=1.12, delay_s=0.06, hp_hz=900, lp_hz=8500, gain_db=-6.5, fade_out_ms=45),
            dict(stem="clank", start_s=0.0, dur_s=0.22, speed=1.08, delay_s=0.18, trim_db=-36, bp_hz=(350, 6200), gain_db=-2.5, fade_out_ms=50),
            dict(stem="catch", start_s=0.04, dur_s=0.12, speed=1.28, delay_s=0.26, trim_db=-36, hp_hz=800, gain_db=-2.0, fade_out_ms=30),
        ],
    ),
    dict(
        id="inventory_full", name="Inventory Full Rejection", group="inventory", target_dbfs=-2.5,
        legacy_path="audio/foley/inventory_full.wav",
        description="Blunt double knock on a full leather-and-wood pocket rejecting stowage.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.11, speed=1.35, trim_db=-34, lp_hz=1200, gain_db=-2.0, fade_out_ms=25),
            dict(stem="pane", start_s=0.0, dur_s=0.09, speed=0.72, delay_s=0.004, trim_db=-34, lp_hz=2200, gain_db=-5.0, fade_out_ms=20),
            dict(stem="thud", start_s=0.0, dur_s=0.13, speed=1.22, delay_s=0.125, trim_db=-34, lp_hz=1100, gain_db=-1.0, fade_out_ms=35),
            dict(stem="pane", start_s=0.0, dur_s=0.10, speed=0.68, delay_s=0.130, trim_db=-34, lp_hz=2000, gain_db=-4.5, fade_out_ms=25),
        ],
    ),

    # === LANTERNS & MATERIAL ITEM PICKUPS / DROPS (10 cues) ===
    dict(
        id="lamp_watch_on", name="Watch Lantern Shutter Open", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/watch_on.wav",
        description="Crisp watch-lantern brass shutter unlatching with a tiny warm ember flare.",
        layers=[
            dict(stem="bsb_barn_lock", start_s=0.05, dur_s=0.12, speed=1.55, trim_db=-36, hp_hz=750, gain_db=-1.0, fade_out_ms=25),
            dict(stem="catch", start_s=0.06, dur_s=0.10, speed=1.40, delay_s=0.04, trim_db=-36, hp_hz=1200, gain_db=-4.0, fade_out_ms=25),
            dict(stem="fire", start_s=0.40, dur_s=0.22, speed=1.18, delay_s=0.06, bp_hz=(400, 6800), gain_db=-8.5, fade_in_ms=12, fade_out_ms=55),
        ],
    ),
    dict(
        id="lamp_watch_off", name="Watch Lantern Shutter Close", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/watch_off.wav",
        description="Damped brass lantern shutter snapping closed with a brief warm snuffed hiss.",
        layers=[
            dict(stem="cmb_closure_0", start_s=0.0, dur_s=0.09, speed=1.05, trim_db=-36, hp_hz=400, gain_db=-1.0),
            dict(stem="clank", start_s=0.0, dur_s=0.15, speed=1.22, delay_s=0.015, trim_db=-36, bp_hz=(450, 4800), gain_db=-5.5, fade_out_ms=40),
            dict(stem="bsb_steam_hiss", start_s=0.10, dur_s=0.16, speed=1.30, delay_s=0.04, bp_hz=(1200, 7500), gain_db=-12.0, fade_in_ms=8, fade_out_ms=50),
        ],
    ),
    dict(
        id="tallow_ignite", name="Tallow Candle Ignite", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/tallow_on.wav",
        description="Sharp flint-steel spark igniting a soft tallow wick catch and wax crackle.",
        layers=[
            dict(stem="bsb_knife_ping", start_s=0.0, dur_s=0.09, speed=1.65, trim_db=-36, hp_hz=2400, gain_db=-3.0, fade_out_ms=20),
            dict(stem="bsb_steam_hiss", start_s=0.18, dur_s=0.28, speed=0.95, delay_s=0.045, bp_hz=(350, 4200), gain_db=-4.5, fade_in_ms=14, fade_out_ms=75),
            dict(stem="fire", start_s=1.10, dur_s=0.45, speed=1.06, delay_s=0.08, bp_hz=(500, 8200), gain_db=-4.0, fade_in_ms=18, fade_out_ms=95),
        ],
    ),
    dict(
        id="item_glass_phial_pickup", name="Glass Phial Pickup", group="lanterns_items", target_dbfs=-2.5,
        legacy_path="audio/foley/item_mercy_phial_pickup.wav",
        description="Delicate ringed glass phial chime lifted cleanly by a gloved hand.",
        layers=[
            dict(stem="bsb_bottle_clink", start_s=0.05, dur_s=0.22, speed=1.28, trim_db=-36, hp_hz=1200, gain_db=-1.0, fade_out_ms=55),
            dict(stem="brush", start_s=0.02, dur_s=0.15, speed=1.18, delay_s=0.015, bp_hz=(500, 5800), gain_db=-10.5, fade_out_ms=35),
        ],
    ),
    dict(
        id="item_glass_phial_drop", name="Glass Phial Drop", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/item_mercy_phial_drop.wav",
        description="Glass ampoule tapping dungeon stone with a crisp secondary rebound ring.",
        layers=[
            dict(stem="bsb_bottle_clink", start_s=0.05, dur_s=0.24, speed=1.16, trim_db=-36, hp_hz=900, gain_db=0.0, ir="cage_ir", ir_wet=0.10, fade_out_ms=55),
            dict(stem="pane", start_s=0.0, dur_s=0.12, speed=1.25, delay_s=0.004, trim_db=-34, hp_hz=600, gain_db=-6.5, fade_out_ms=25),
            dict(stem="bsb_bottle_clink", start_s=1.40, dur_s=0.18, speed=1.34, delay_s=0.115, trim_db=-36, hp_hz=1400, gain_db=-6.0, fade_out_ms=45),
        ],
    ),
    dict(
        id="item_brass_key_pickup", name="Brass Key Pickup", group="lanterns_items", target_dbfs=-2.5,
        legacy_path="audio/foley/item_lancet_key_pickup.wav",
        description="Bright brass ward-key ring and light metallic clink on pickup.",
        layers=[
            dict(stem="bsb_knife_ping", start_s=0.0, dur_s=0.22, speed=1.32, trim_db=-36, hp_hz=1400, gain_db=-1.5, fade_out_ms=55),
            dict(stem="bsb_iron_chain", start_s=0.12, dur_s=0.16, speed=1.42, delay_s=0.028, hp_hz=1800, gain_db=-6.5, fade_out_ms=40),
        ],
    ),
    dict(
        id="item_brass_key_drop", name="Brass Key Drop", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/item_lancet_key_drop.wav",
        description="Brass key hitting stone with two rapid metallic rebound skitters.",
        layers=[
            dict(stem="bsb_knife_ping", start_s=0.0, dur_s=0.22, speed=1.22, trim_db=-36, hp_hz=1100, gain_db=0.0, ir="cage_ir", ir_wet=0.12, fade_out_ms=50),
            dict(stem="clank", start_s=0.0, dur_s=0.14, speed=1.48, delay_s=0.088, trim_db=-36, hp_hz=1400, gain_db=-5.5, fade_out_ms=35),
            dict(stem="bsb_knife_ping", start_s=0.0, dur_s=0.14, speed=1.44, delay_s=0.155, trim_db=-36, hp_hz=1700, gain_db=-9.5, fade_out_ms=35),
        ],
    ),
    dict(
        id="item_porcelain_relic_pickup", name="Porcelain Relic Pickup", group="lanterns_items", target_dbfs=-2.5,
        legacy_path="audio/foley/item_pickup.wav",
        description="Crisp glazed ceramic tap and dry cloth-gloved handling of a porcelain relic.",
        layers=[
            dict(stem="pane", start_s=0.0, dur_s=0.16, speed=1.35, trim_db=-34, hp_hz=700, gain_db=-1.5, fade_out_ms=35),
            dict(stem="bsb_bottle_clink", start_s=0.80, dur_s=0.16, speed=0.92, delay_s=0.015, trim_db=-36, bp_hz=(1200, 6800), gain_db=-6.0, fade_out_ms=40),
            dict(stem="brush", start_s=0.04, dur_s=0.18, speed=1.12, delay_s=0.03, bp_hz=(400, 5200), gain_db=-9.5, fade_out_ms=40),
        ],
    ),
    dict(
        id="item_register_book_pickup", name="Register Book Pickup", group="lanterns_items", target_dbfs=-2.5,
        legacy_path="audio/foley/item_wake_register_pickup.wav",
        description="Dry parchment page rustle and stitched leather binding lifted in hand.",
        layers=[
            dict(stem="bsb_paper_rustle", start_s=0.08, dur_s=0.34, speed=1.08, trim_db=-36, hp_hz=350, lp_hz=10500, gain_db=0.0, fade_in_ms=8, fade_out_ms=65),
            dict(stem="hide", start_s=0.06, dur_s=0.22, speed=1.12, delay_s=0.035, bp_hz=(180, 3600), gain_db=-7.5, fade_out_ms=45),
        ],
    ),
    dict(
        id="item_coin_purse_drop", name="Coin Purse Drop", group="lanterns_items", target_dbfs=-2.0,
        legacy_path="audio/foley/item_mourning_coin_drop.wav",
        description="Soft leather pouch impact absorbing rebound with muted metallic coin clinks inside.",
        layers=[
            dict(stem="thud", start_s=0.0, dur_s=0.18, speed=1.16, trim_db=-34, lp_hz=1300, gain_db=-2.0, fade_out_ms=40),
            dict(stem="hide", start_s=0.04, dur_s=0.20, speed=1.15, delay_s=0.01, bp_hz=(200, 3800), gain_db=-5.0, fade_out_ms=45),
            dict(stem="bsb_iron_chain", start_s=0.15, dur_s=0.20, speed=1.48, delay_s=0.018, hp_hz=2000, gain_db=-5.5, fade_out_ms=50),
            dict(stem="bsb_knife_ping", start_s=0.0, dur_s=0.16, speed=1.60, delay_s=0.055, trim_db=-36, hp_hz=2600, gain_db=-8.5, fade_out_ms=40),
        ],
    ),
]


def main() -> None:
    manifest_cues = []
    cue_sources = {}
    reel_clips = []
    sheet_entries = []

    for spec in RECIPES:
        sig, sources = dk.layer_stems(spec["layers"])
        wav_path = WAV_DIR / f"{spec['id']}.wav"
        info = dk.export_wav48(sig, wav_path, sources_used=sources, target_dbfs=spec["target_dbfs"])
        print(
            f"[OK] {spec['id']:30s} dur={info['duration_s']:.3f}s "
            f"pk={info['peak_dbfs']:5.1f} dB rms={info['rms_dbfs']:5.1f} dB "
            f"stems={','.join(info['sources'])}"
        )

        cue_sources[spec["id"]] = dict(
            wav=f"wav/{spec['id']}.wav",
            sources=info["sources"],
            legacy_path=spec["legacy_path"],
            duration_s=info["duration_s"],
            peak_dbfs=info["peak_dbfs"],
            rms_dbfs=info["rms_dbfs"],
        )
        manifest_cues.append(
            dict(
                id=spec["id"],
                name=spec["name"],
                bank="foley_and_items",
                group=spec["group"],
                wav=f"wav/{spec['id']}.wav",
                legacy_path=spec["legacy_path"],
                duration_s=info["duration_s"],
                sample_rate=info["sample_rate"],
                channels=info["channels"],
                peak_dbfs=info["peak_dbfs"],
                rms_dbfs=info["rms_dbfs"],
                sources=info["sources"],
                description=spec["description"],
            )
        )
        reel_clips.append((wav_path, 0.28))
        sheet_entries.append((spec["id"], wav_path))

    # Export 48 kHz mono FLAC showcase reel
    reel_path = ROOT / "reel_foley_items.flac"
    dk.export_reel_flac(reel_clips, reel_path)
    print(f"\nExported reel: {reel_path} ({reel_path.stat().st_size / 1024:.1f} KB)")

    # Render curated 18-cue waveform + STFT spectrogram QA sheet (all key groups cleanly readable)
    selected_ids = [
        "step_stone_1", "step_iron_1", "step_wood_1", "step_wet_gravel_1",
        "jump", "land", "climb_grip", "player_hurt", "player_exert",
        "pack_open", "pack_close", "holster_draw", "holster_seat", "armour_equip",
        "lamp_watch_on", "tallow_ignite", "item_glass_phial_drop", "item_brass_key_drop",
    ]
    selected_entries = [(cid, WAV_DIR / f"{cid}.wav") for cid in selected_ids]
    sheet_path = RENDER_DIR / "foley_spectrogram.png"
    dk.render_waveform_sheet(
        selected_entries,
        sheet_path,
        title="FOLEY & ITEM HANDLING (48KHZ REAL-SAMPLE REDESIGN - 18 OF 34 CUES)",
        cols=3,
        cell_size=(430, 145),
    )
    print(f"Rendered spectrogram sheet: {sheet_path}")

    manifest = dict(
        bank_id="foley_and_items",
        title="Foley, Spatial Inventory, Lanterns & Items",
        sample_rate=dk.SR,
        channels=1,
        format="PCM16 WAV",
        cue_count=len(manifest_cues),
        reel="reel_foley_items.flac",
        spectrogram="renders/foley_spectrogram.png",
        cue_sources="cue-sources.json",
        cues=manifest_cues,
    )
    (ROOT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (ROOT / "cue-sources.json").write_text(json.dumps(cue_sources, indent=2) + "\n")
    print(f"Wrote manifest.json ({len(manifest_cues)} cues) and cue-sources.json")


if __name__ == "__main__":
    main()
