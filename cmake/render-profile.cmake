# Both supported ABIs: arm-none-eabi and x86_64 host profiling.
# Unused --wrap names have no effect. Lacon's revision is pinned by the owner.
set(PORTAOS_RENDER_WRAP_OPTIONS
    -Wl,--wrap=_ZN5lacon6Object13update_layoutEv
    -Wl,--wrap=_ZN5lacon15render_softwareERNS_5LayerE
    -Wl,--wrap=_ZNK5lacon4Font12bitmap_glyphEmmRNS_5GlyphEb
    -Wl,--wrap=_ZNK5lacon4Font12bitmap_glyphEjjRNS_5GlyphEb
    -Wl,--wrap=_ZN5lacon10blend_fillERNS_10DrawBufferERKNS_4AreaERKNS_8DrawTaskENS_5ColorEh
    -Wl,--wrap=_ZN5lacon11blend_glyphERNS_10DrawBufferERKNS_4AreaES4_RKNS_5GlyphExxNS_5ColorEh
    -Wl,--wrap=_ZN5lacon11blend_glyphERNS_10DrawBufferERKNS_4AreaES4_RKNS_5GlyphEllNS_5ColorEh)
