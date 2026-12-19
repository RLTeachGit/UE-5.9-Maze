# Volcano skydome for Unreal Engine 5

This starter creates an unlit, two-sided skydome material from the included 2:1 equirectangular PNG and places an Engine Basic Shapes sphere around the level origin.

## Files

- `volcano_sky_2to1.png` — stylized, equirectangular volcano sky texture.
- `create_volcano_skydome.py` — Unreal Editor Python script that imports the texture, creates `/Game/VolcanoSkydome/M_VolcanoSkydome`, and places the dome actor.
- `generate_sky_texture.py` — optional Pillow-based texture generator.

## Install

1. In the Unreal Editor, enable **Python Editor Script Plugin** (and **Editor Scripting Utilities** if your UE version asks for it), then restart the editor.
2. Copy `create_volcano_skydome.py` and `volcano_sky_2to1.png` together into a folder in the project.
3. Open the level where you want the dome, then run the script with **Tools → Execute Python Script**.
4. Save the level. The imported texture and material are saved under `/Game/VolcanoSkydome`.

The script expects the player/camera to stay near the world origin, since it places the dome there. Move the generated `Volcano Skydome` actor if your level is centered elsewhere. Its material is unlit, so it supplies the visible sky background but does not light the scene; use your normal Directional Light, Sky Light, and atmosphere setup for scene lighting. For a different look, replace the PNG with another 2:1 equirectangular sky texture of the same name and run the script again.

## License

MIT. See `LICENSE`; replace the copyright name there if redistributing under a different holder.
