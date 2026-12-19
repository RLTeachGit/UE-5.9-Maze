WIRED GLASS | UE5 | 2048 x 2048 seamless procedural textures
Reference-inspired pebbled glass with dark square embedded wire. Eight cells per tile. For 12.5 mm wire spacing, repeat one tile per 100 mm of glass in both axes; adjust to taste. Keep UV aspect ratio proportional to physical dimensions.

Single material: Surface, Translucent, Default Lit, Surface ForwardShading. BaseColor -> Base Color; Opacity -> Opacity; Normal_DX -> Normal; ORM G -> Roughness, B -> Metallic (optional; set 0 if wire looks too reflective). Refraction method Pixel Normal Offset, start around 1.03 and adjust. Enable Two Sided for a single plane. BaseColor_Alpha is an alternative RGBA texture with the same opacity in alpha.

For more reliable opaque wire: use two planes with a small separation. Glass plane uses Glass_BaseColor, Glass_Opacity, Normal_DX, roughness scalar 0.25 and metallic 0. Wire plane uses a Masked material, WireMask -> Opacity Mask, dark grey base color, roughness 0.63, metallic 0.8. Enable Two Sided as needed. Avoid coplanar surfaces. This approximates embedded wire rather than physically simulating it.

sRGB ON: BaseColor, BaseColor_Alpha, Glass_BaseColor. OFF: all other maps. Normal_DX: Normalmap compression, no green flip. Masks: Masks compression. Height optional, not needed for basic setup. ORM red is neutral white (no baked AO). Use wrap addressing.

Procedural approximation, not a photograph extraction. Not tested in UE5. Translucency and refraction appearance depend on renderer, lighting and project settings.
