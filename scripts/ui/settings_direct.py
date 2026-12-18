"""Settings rows of their own (#703): rows bound straight to a saved setting, with no classic control behind them.

The maintainer's rule (2026-12-07): no additions to the classic interface. Settings that classic Preferences never
had get rows here instead of a classic panel: the session (ssnewuiprefsadapter.cpp, owner "setting") reads and
writes the setting itself, resets it to its default and puts it back on Cancel. A row with no setting (Try a name)
keeps its text in the session and changes nothing.

Each row: name (its id, as '@' + name places a row without a setting), kind (combo_box, radio_group, line_editor,
check_box), label, binding, and for a list its choices as (value, label) -- the values are the setting's. Where
each row stands is settings_sections.py's (_put), its tip settings_tips.py's.
"""

AREA = 'Building & Uploads'

# Settings › Building and uploads › Uploads (board 32, decision 27).
DIRECT = [
    dict(name='lod_naming', kind='combo_box', label='Naming', binding='MeshLodNaming',
         choices=[('auto', 'Automatic'), ('sl', 'SL standard'), ('game', 'Game engine'),
                  ('game_lod0', 'Game engine with _LOD0 on High'), ('words', 'Words'), ('custom', 'Custom')]),
    dict(name='lod_unsure', kind='combo_box', label='When unsure', binding='MeshLodNamingUnsure',
         choices=[('sl', 'SL standard'), ('game', 'Game engine')]),
    dict(name='try_lod_name', kind='line_editor', label='Try a name', binding=''),
    dict(name='suf_high', kind='line_editor', label='High pattern', binding='MeshHighLodSuffix'),
    dict(name='suf_medium', kind='line_editor', label='Medium pattern', binding='MeshMediumLodSuffix'),
    dict(name='suf_low', kind='line_editor', label='Low pattern', binding='MeshLowLodSuffix'),
    dict(name='suf_lowest', kind='line_editor', label='Lowest pattern', binding='MeshLowestLodSuffix'),
    dict(name='suf_physics', kind='line_editor', label='Physics pattern', binding='MeshPhysicsSuffix'),
    dict(name='material_names', kind='combo_box', label='Material names', binding='UploadMaterialNames',
         choices=[('own', 'Their own name'), ('file', 'File and material')]),
    dict(name='texture_names', kind='combo_box', label='Texture names', binding='UploadTextureNames',
         choices=[('image', "The file's image names"), ('material', 'Material and map')]),
    dict(name='text_files_as', kind='radio_group', label='Text files', binding='UploadTextFilesAs',
         choices=[('read', 'As read'), ('scripts', 'Scripts'), ('notecards', 'Notecards')]),
    dict(name='gltf_as', kind='combo_box', label='.glb with materials', binding='UploadGltfAs',
         choices=[('both', 'Model and materials'), ('model', 'Model'), ('materials', 'Materials')]),
    dict(name='collides_as', kind='combo_box', label='Collides as', binding='MeshBulkUploadPhysicsFallback',
         choices=[('bounding_box', 'Bounding box'), ('lowest', 'Lowest detail'), ('low', 'Low detail'),
                  ('medium', 'Medium detail'), ('none', 'Convex hull')]),
    dict(name='full_size_pictures', kind='check_box', label='Pictures at full size', binding='BulkUpload2KTextures'),
    dict(name='flat_textures', kind='check_box', label='Flat textures', binding='UploadFlatTextures'),
    dict(name='materials_go_on', kind='combo_box', label='Materials go on', binding='UploadMaterialsGoOn',
         choices=[('first_rez', 'On first rez'), ('never', 'Never')]),
    dict(name='blinn_fallback', kind='check_box', label='Also set Blinn-Phong', binding='UploadMaterialsBlinnFallback'),
    dict(name='next_owner_copy', kind='check_box', label='Next owner can copy', binding='UploadsNextOwnerCopy'),
    dict(name='next_owner_modify', kind='check_box', label='Next owner can modify', binding='UploadsNextOwnerModify'),
    dict(name='next_owner_transfer', kind='check_box', label='Next owner can transfer', binding='UploadsNextOwnerTransfer'),
]


def rows():
    """The catalog rows (prefs_catalog.py), in the classic rows' shape."""
    out = []
    for d in DIRECT:
        out.append(dict(file='settings.xml', name=d['name'], kind=d['kind'], label=d['label'], label_source='settings row',
                        binding=d['binding'], scope='global' if d['binding'] else 'action', area=AREA, group='Uploads',
                        owner='setting', ancestors=[], instance_name=d['name'], occurrence=0, tooltip='', restart='',
                        minimum='', maximum='', increment='', password=False, xui_hidden=False, path='',
                        choices=[dict(label=label, value=value, enabled=True) for value, label in d.get('choices', [])]))
    return out


def choices_text(row):
    """A row's choices for the C++ catalog (Placement::directChoices): "value\\tlabel" lines."""
    if row.get('owner') != 'setting':
        return ''
    return '\n'.join(c['value'] + '\t' + c['label'] for c in row['choices'])
