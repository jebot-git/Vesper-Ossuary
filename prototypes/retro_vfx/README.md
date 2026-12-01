# Retro visual effects

The four source groups contain the authored effect GLBs, manifests, textures and flipbook strips used by the native game: `melee_cues`, `projectiles`, `impacts_and_spells` and `study_themes`. With Python, NumPy and Pillow installed, run `python3 tools/cook_retro_vfx.py` to regenerate the runtime `effects/retro-vfx.bin` and flipbook atlas from these committed inputs. See [the production effects contract](../../effects/README.md) for runtime usage.

The earlier art-comparison renders are retired; keep the manifests, source GLBs, embedded textures and flipbook strips when rebuilding.
