"""Reloadable optiC tool definitions; no connection or document state."""
def number(low,high):return {'type':'number','minimum':low,'maximum':high}
def triple(low,high):return {'type':'array','minItems':3,'maxItems':3,'items':number(low,high)}
ATTACHMENT_SCHEMA={
    'type':'object','required':['schema_version','source_path'],
    'properties':{
        'schema_version':{'const':'ray_atmosphere_attachment_v1'},
        'id':{'type':'string','minLength':1,'maxLength':63},
        'source_path':{'type':'string','description':'Contained project-relative VF3D, pack, cache manifest or bundle path; use atmosphere_import for external inputs.'},
        'source_kind':{'enum':['vf3d','pack','manifest','scene_bundle']},
        **{key:{'type':'boolean'} for key in ('enabled','visible','affects_lighting')},
        'appearance':{'type':'object','properties':{
            'density_scale':number(0,1000),'density_gamma':number(.01,100),
            'absorption_gain':number(0,1000),'scatter_gain':number(0,1000),
            'step_scale':number(.01,100),'opacity':number(0,1),'tint':triple(0,100)}},
        'optics':{'type':'object','additionalProperties':False,
            'required':['profile','sampling_layout','reference_concentration_kg_m3','mass_extinction_m2_kg','scattering_albedo','anisotropy','sky_illumination'],
            'description':'Explicit retained profile. Physical smoke requires Direct Light or Disney V2, caustics off and affects_lighting true. Legacy artistic retains dormant physical coefficients.',
            'properties':{'profile':{'enum':['legacy_artistic_v1','physical_smoke_v1']},
                'sampling_layout':{'enum':['legacy_node','cell_centered']},
                'reference_concentration_kg_m3':{'type':'number','exclusiveMinimum':0},
                'mass_extinction_m2_kg':{'type':'number','minimum':0},
                'scattering_albedo':number(0,1),'anisotropy':number(-.95,.95),
                'sky_illumination':{'type':'boolean'},'sky_error_budget':number(0,.0001)}},
        'placement':{'type':'object','description':'Volume only, relative to cache origin; water sidecars retain their authored coordinates. Volume caustic caches require identity placement in this slice.',
            'properties':{'translation':triple(-1e9,1e9),'rotation_degrees':triple(-36000,36000),'scale':triple(1e-6,1e6)}},
        'playback':{'type':'object','description':'Actual sorted cache IDs. Animated: floor(source_start + (scene_frame - timeline_start) * source_fps / scene_fps). Single-file inputs are static.',
            'properties':{'animated':{'type':'boolean'},'rate_numerator':{'type':'integer','minimum':1,'maximum':1000000},
                'rate_denominator':{'type':'integer','minimum':1,'maximum':1000000},
                'timeline_start':{'type':'integer','minimum':-1000000000,'maximum':1000000000},
                'source_start':{'type':'integer','minimum':0,'maximum':1000000000},'missing':{'enum':['hold','error']}}}
    }
}

METHODS={
    'viewport_read':('viewport.read','Read editor orbit, target, zoom and moving state. Independent of render camera.',{}),
    'viewport_frame':('viewport.frame','Compose the Scene viewport around stable object IDs or [] for all. Zero ms cuts. Poll viewport_read for motion. Does not edit the scene.',{
        'object_ids':{'type':'array','items':{'type':'string'},'maxItems':32},
        'yaw_degrees':number(-180,180),'pitch_degrees':number(-85,85),
        'fill':number(.25,.95),'transition_ms':{'type':'integer','minimum':0,'maximum':5000}}),
    'scene_connect':('scene.connect','Connect to an existing live optiC document by its absolute scene path. Refuses closed documents; does not open or overwrite files.',{'scene_path':{'type':'string'}}),
    'scene_open':('scene.open','Open a validated saved scene through the shared File command. Refuses a dirty document; read state then Save first.',{'scene_path':{'type':'string'}}),
    'scene_create':('scene.create','Create and open a new empty native 3D scene at a new absolute path; never overwrite. Refuses a dirty current document.',{'scene_path':{'type':'string'}}),
    'scene_save_as':('scene.save_as','Save the current working scene under a new name and attach it. Cross-directory copies contained working/Undo/Redo dependencies with verified hashes; never overwrite conflicting files. Copy budget 512 MiB/2048 files; unsafe or unsupported references refuse.',{'scene_path':{'type':'string'}}),
    'scene_read':('scene.read','Read scene revision, dirty state, playhead and retained atmosphere.',{}),
    'atmosphere_set':('atmosphere.set','Set the complete retained atmosphere using the shared editor validator.',{'attachment':ATTACHMENT_SCHEMA}),
    'atmosphere_import':('atmosphere.import','Import VF3D, pack, manifest or scene bundle with contained dependencies.',{'source':{'type':'string'}}),
    'atmosphere_generate':('atmosphere.generate','Create a static preset without running PhysicsSim. Presets: room_haze_v1, low_floor_fog_v1, cloud_bank_v1, mist_patch_v1, plume_column_v1.',{'preset':{'type':'string'}}),
    'atmosphere_remove':('atmosphere.remove','Remove the retained atmosphere; use scene_undo to restore it.',{}),
    'scene_undo':('scene.undo','Undo one shared editor command.',{}),
    'scene_redo':('scene.redo','Redo one shared editor command.',{}),
    'scene_save':('scene.save','Save using the same authoring save operation as File Save.',{}),
    'scene_seek':('scene.seek','Seek the shared timeline to an absolute frame.',{'frame':{'type':'integer'}}),
    'render_read':('render.read','Read editor frame-render settings and latest render ID without editing or saving the scene.',{}),
    'render_start':('render.start','Render one frame through the shared native UI command. Exclusive context while active; no scene Save. Unique request ID creates contained output under .optic-renders. Existing IDs never overwrite or resubmit. Native 3D, caustics off; dynamic dependencies remain refused.',{'request_id':{'type':'string','minLength':1,'maxLength':63},'width':{'type':'integer','minimum':16,'maximum':2048},'height':{'type':'integer','minimum':16,'maximum':2048},'temporal_frames':{'type':'integer','minimum':1,'maximum':32},'frame':{'type':'integer','minimum':0,'maximum':1000000000},'integrator':{'enum':['direct_light','disney_v2','disney_v3_spectral']}}),
    'render_start_seeded':('render.start_seeded','Render through the shared UI/native command with an explicit nonzero uint32 sampling sequence for repeatable comparisons. Generation/IDs remain independent; all other render restrictions still apply.',{'request_id':{'type':'string','minLength':1,'maxLength':63},'width':{'type':'integer','minimum':16,'maximum':2048},'height':{'type':'integer','minimum':16,'maximum':2048},'temporal_frames':{'type':'integer','minimum':1,'maximum':32},'frame':{'type':'integer','minimum':0,'maximum':1000000000},'integrator':{'enum':['direct_light','disney_v2','disney_v3_spectral']},'sample_sequence':{'type':'integer','minimum':1,'maximum':4294967295}}),
    'render_status':('render.status','Read progress and terminal state for a contained render ID attached to this scene.',{'job_id':{'type':'string'}}),
    'render_cancel':('render.cancel','Cancel the current active render by exact ID; canceled work publishes no final image.',{'job_id':{'type':'string'}}),
    'render_results':('render.results','Read output path, dimensions and SHA-256 and freshly verify the published BMP against its receipt. No render is started.',{'job_id':{'type':'string'}}),
    'lighting_read':('lighting.read','Read primary light and environment settings, editability and retained source without changing legacy scenes.',{}),
    'lighting_set_primary':('lighting.set_primary','Set the existing static primary light through shared UI commands. Refuses animated, disabled, moving or ambiguous primary lights. World position/radius in metres; intensity uses the existing UI scale.',{'position_m':triple(-1e9,1e9),'intensity':number(0,20),'radius_m':number(0,25)}),
    'lighting_set_environment':('lighting.set_environment','Patch retained environment settings through the shared UI command. Preserve omitted properties and producer metadata.',{'settings':{'type':'object','additionalProperties':False,'properties':{'light_mode':{'type':'integer','minimum':0,'maximum':2},'environment_preset':{'type':'integer','minimum':0,'maximum':2},'ambient_strength':number(0,1),'top_fill_strength':number(0,20),'background_brightness_auto':{'type':'boolean'},'background_brightness':number(0,4),'background_color':triple(0,1)}}}),
    'motion_plan_read':('motion_plan.read', 'Read retained plan intent/dependency for an attached target; null means no plan. Never activates legacy scenes.', {'target_id': {'type': 'string'}}),
    'motion_plan_preview':('motion_plan.preview', 'Preview a complete native movement request without changing scene, keys or playhead. Normalized progress, local seconds, world m/s and m/s^2. Returns effective limits and waypoint arrival/departure times; infeasible plans refuse.', {'target_id': {'type': 'string'}, 'request': {'type': 'object', 'additionalProperties': False, 'properties': {'start_time': {'type': 'number', 'minimum': 0}, 'max_speed': {'type': 'number', 'exclusiveMinimum': 0}, 'acceleration': {'type': 'number', 'exclusiveMinimum': 0}, 'braking': {'type': 'number', 'exclusiveMinimum': 0}, 'waypoints': {'type': 'array', 'minItems': 2, 'maxItems': 32, 'items': {'type': 'object', 'additionalProperties': False, 'properties': {'progress': {'type': 'number', 'minimum': 0, 'maximum': 1}, 'speed': {'type': 'number', 'minimum': 0}, 'hold': {'type': 'number', 'minimum': 0}, 'fixed_arrival': {'type': 'boolean'}, 'arrival': {'type': 'number'}}, 'required': ['progress', 'speed', 'hold', 'fixed_arrival', 'arrival']}}}, 'required': ['start_time', 'max_speed', 'acceleration', 'braking', 'waypoints']}}),
    'motion_plan_apply':('motion_plan.apply', 'Apply complete native movement intent through shared UI command, preserving original progress keys and metadata. Requires an attached target. Plan locks its route, progress keys, world scale and clock until Restore.', {'target_id': {'type': 'string'}, 'request': {'type': 'object', 'additionalProperties': False, 'properties': {'start_time': {'type': 'number', 'minimum': 0}, 'max_speed': {'type': 'number', 'exclusiveMinimum': 0}, 'acceleration': {'type': 'number', 'exclusiveMinimum': 0}, 'braking': {'type': 'number', 'exclusiveMinimum': 0}, 'waypoints': {'type': 'array', 'minItems': 2, 'maxItems': 32, 'items': {'type': 'object', 'additionalProperties': False, 'properties': {'progress': {'type': 'number', 'minimum': 0, 'maximum': 1}, 'speed': {'type': 'number', 'minimum': 0}, 'hold': {'type': 'number', 'minimum': 0}, 'fixed_arrival': {'type': 'boolean'}, 'arrival': {'type': 'number'}}, 'required': ['progress', 'speed', 'hold', 'fixed_arrival', 'arrival']}}}, 'required': ['start_time', 'max_speed', 'acceleration', 'braking', 'waypoints']}}),
    'motion_plan_restore':('motion_plan.restore', 'Remove the applied plan via shared Restore; original progress channels and keys remain exact. Shared Undo restores the plan.', {'target_id': {'type': 'string'}}),
    'follower_orientation_read':('follower_orientation.read', 'Read active follower up/roll and object direction/axis/offset or camera mode/focus without altering legacy defaults.', {'target_id': {'type': 'string'}}),
    'follower_orientation_set':('follower_orientation.set', 'Patch active follower orientation through shared native UI command. Omitted fields retained. Up vector dimensionless, roll/rotation in degrees; object-only direction/axis/rotation, camera-only mode/focus. Axis 0..5 means +X,-X,+Y,-Y,+Z,-Z. Zero up uses world +Z. Focus requires authored target; target_aim without focus uses native fallback.', {'target_id': {'type': 'string'}, 'settings': {'type': 'object', 'additionalProperties': False, 'properties': {'start_up': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'start_roll_degrees': {'type': 'number', 'minimum': -36000, 'maximum': 36000}, 'end_roll_degrees': {'type': 'number', 'minimum': -36000, 'maximum': 36000}, 'end_roll_enabled': {'type': 'boolean'}, 'follow_direction': {'type': 'boolean'}, 'forward_axis': {'type': 'integer', 'minimum': 0, 'maximum': 5}, 'rotation_offset_degrees': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'camera_mode': {'enum': ['authored', 'route', 'target_aim']}, 'use_focus_target': {'type': 'boolean'}}}}),
    'path_list':('path.list', 'Read retained 3D path identities, follower bindings and world scale without activating legacy scenes.', {}),
    'path_read':('path.read', 'Read one full typed path, stable point IDs, position and handle offsets in authored scene units.', {'path_id': {'type': 'string'}}),
    'path_create':('path.create', 'Create a two-point cubic route using the shared Paths command. Origin and positive length in authored scene units.', {'name': {'type': 'string', 'minLength': 1, 'maxLength': 127}, 'origin': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'length': {'type': 'number', 'exclusiveMinimum': 0}}),
    'path_rename':('path.rename', 'Rename a retained route; shared history and validation.', {'path_id': {'type': 'string'}, 'name': {'type': 'string', 'minLength': 1, 'maxLength': 127}}),
    'path_set_point':('path.set_point', 'Set position and incoming/outgoing offset vectors in authored scene units. Segment line/cubic. Retains handle mode; linked offsets must oppose collinearly, corner offsets must be zero. Use point_mode to change policy explicitly.', {'path_id': {'type': 'string'}, 'point_id': {'type': 'string'}, 'position': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'incoming': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'outgoing': {'type': 'array', 'minItems': 3, 'maxItems': 3, 'items': {'type': 'number'}}, 'segment': {'enum': ['line', 'cubic']}}),
    'path_point_mode':('path.point_mode', 'Explicit Smooth, Corner or Independent via shared Paths handle policy. Smooth seeds tangents; never normalizes legacy geometry on load.', {'path_id': {'type': 'string'}, 'point_id': {'type': 'string'}, 'mode': {'enum': ['smooth', 'corner', 'independent']}}),
    'path_add_point':('path.add_point', 'Insert after stable point ID: split the segment at its midpoint or extend the end, using the exact Paths UI geometry command. Returns point_id.', {'path_id': {'type': 'string'}, 'point_id': {'type': 'string'}}),
    'path_remove_point':('path.remove_point', 'Remove a stable route point. Retain at least two points; dependencies validate atomically.', {'path_id': {'type': 'string'}, 'point_id': {'type': 'string'}}),
    'path_remove':('path.remove', 'Remove a route only after all followers detach. Inactive references removed, disabled timing keys retained; shared Undo.', {'path_id': {'type': 'string'}}),
    'path_bind':('path.bind', 'Attach/detach object/<object_id>, camera/main, or the prepared primary light/<id> through shared UI commands. Keeps predecessor identities for detach and preserves orientation/intensity. Timing uses animation progress channels. Light requires prepare_light first.', {'target_id': {'type': 'string'}, 'path_id': {'type': 'string'}, 'attach': {'type': 'boolean'}}),
    'path_prepare_light':('path.prepare_light', 'Explicit shared light timeline setup. Requires an unambiguous existing animated light source; never silently replaces malformed sources. Run separately before bind/convert.', {}),
    'path_convert_legacy':('path.convert_legacy', 'Explicit atomic legacy camera or light route conversion via shared UI command. Keeps dormant legacy source and timing identity. Light requires prepare_light first.', {'target': {'enum': ['camera', 'light']}}),
    'animation_read':('animation.read','Read timeline presence, rate/range and stable channel IDs without activating legacy scenes.',{}),
    'animation_track_read':('animation.track_read','Read one full retained channel including keys, units, interpolation and temporal handles.',{'track_id':{'type':'string'}}),
    'animation_activate':('animation.activate','Set up animation through the shared UI command. Existing valid timeline is preserved; malformed timelines are refused.',{}),
    'animation_object_channels':('animation.object_channels','Add XYZ position channels through Animate object. Activate first; visible unlocked object required. Existing channels are selected.',{'object_id':{'type':'string'}}),
    'animation_key_focus':('animation.key_focus','Key the selected camera focus in meters at a render frame through the native Lens command. Requires saved Thin Lens defaults and an authored timeline.',{'frame':{'type':'integer'},'focus_distance_m':{'type':'number','minimum':1e-6,'maximum':1e6}}),
    'animation_add_channel':('animation.add_channel','Add camera yaw/pitch or light intensity from a matching existing channel through the UI command. Radians for yaw/pitch.',{'track_id':{'type':'string'},'property_id':{'enum':['camera/yaw','camera/pitch','light/intensity']}}),
    'animation_set_clock':('animation.set_clock','Set exact rational FPS and absolute start/frame_count through Timeline settings. Keeps key frames, refuses excluded keys (including disabled). No retiming. Playhead retained or clamped.',{'rate_numerator':{'type':'integer','minimum':1,'maximum':1000000},'rate_denominator':{'type':'integer','minimum':1,'maximum':1000000},'start_frame':{'type':'integer','minimum':-1000000000,'maximum':1000000000},'frame_count':{'type':'integer','minimum':1,'maximum':1000000001}}),
    'animation_set_channel_enabled':('animation.set_channel_enabled','Enable/disable retained channel through Timeline settings. Object XYZ axes act together. Refuses locked objects and required path bindings; keys and unknown metadata preserved.',{'track_id':{'type':'string'},'enabled':{'type':'boolean'}}),
    'animation_remove_channel':('animation.remove_channel','Remove retained channel through Timeline settings with shared Undo. Object XYZ axes removed together; dependent path/binding consumers refuse atomically.',{'track_id':{'type':'string'}}),
    'animation_set_key':('animation.set_key','Add/update a scalar key using declared channel units, preserving playhead. Shared property/range validator and Undo.',{'track_id':{'type':'string'},'frame':{'type':'integer'},'value':{'type':'number'}}),
    'animation_delete_key':('animation.delete_key','Delete one stable frame key through shared selected-key command; retain at least one key.',{'track_id':{'type':'string'},'frame':{'type':'integer'}}),
    'animation_move_key':('animation.move_key','Retime one key without moving playhead. Refuses collisions and frames outside retained range.',{'track_id':{'type':'string'},'frame':{'type':'integer'},'destination_frame':{'type':'integer'}}),
    'animation_interpolation':('animation.interpolation','Set segment interpolation through shared selected-key command.',{'track_id':{'type':'string'},'frame':{'type':'integer'},'mode':{'enum':['step','linear','cubic_bezier']}}),
    'animation_tangent':('animation.tangent','Set selected key tangent mode through shared UI command.',{'track_id':{'type':'string'},'frame':{'type':'integer'},'mode':{'enum':['broken','auto_smooth','auto_clamped','flat']}}),
    'animation_handles':('animation.handles','Set incoming/outgoing scalar Bezier offsets through shared UI command. Time offsets in frames, values in channel units; validator fits temporal extent.',{'track_id':{'type':'string'},'frame':{'type':'integer'},'incoming_frames':{'type':'number'},'incoming_value':{'type':'number'},'outgoing_frames':{'type':'number'},'outgoing_value':{'type':'number'}}),
    'camera_read':('camera.read','Read base render-camera pose in world metres/degrees and retained camera source; inspection never synthesizes legacy fields.',{}),
    'camera_set_pose':('camera.set_pose','Set static render-camera XYZ/yaw/pitch through the shared UI command. Refuses camera animation paths/bindings/channels; pitch -90 to 90 degrees.',{'position_m':{'type':'array','minItems':3,'maxItems':3,'items':{'type':'number'}},'yaw_degrees':{'type':'number'},'pitch_degrees':number(-90,90)}),
    'mesh_import':('mesh.import','Import a readable local STL through the shared asynchronous UI command. Copies source into scene assets; explicit source-to-meter scale; flat default shading. Persists current authoring first, then compiles and adopts as one Undo command. Poll mesh_import_status before editing/rendering.',{'source_path':{'type':'string'},'source_to_asset_scale':{'type':'number','exclusiveMinimum':0,'maximum':1e12}}),
    'mesh_import_status':('mesh.import_status','Read the latest import receipt scoped to the current scene. Completed returns object_id; failed/canceled never claims adoption. Older receipts are unavailable after another import.',{'import_id':{'type':'string'}}),
    'mesh_read':('mesh.read','Inspect retained managed source/recipe/hashes and loaded runtime triangle/vertex counts and local bounds. Legacy objects stay unchanged. Does not perform file integrity or topology checks.',{'object_id':{'type':'string'}}),
    'object_list':('object.list','Read stable object IDs, labels, types, visibility and locks; never creates legacy fields.',{}),
    'object_read':('object.read','Read the exact retained object including transforms and producer metadata.',{'object_id':{'type':'string'}}),
    'object_create':('object.create','Create a one-meter box or plane at the origin through the shared Add command; returns new object_id.',{'kind':{'enum':['box','plane']}}),
    'object_rename':('object.rename','Rename through the shared object-list command; 1 to 96 UTF-8 bytes.',{'object_id':{'type':'string'},'name':{'type':'string','minLength':1,'maxLength':96}}),
    'object_set_transform':('object.set_transform','Set complete base pose through the shared inspector/gizmo command; position in scene units, rotation XYZ degrees, scale positive. Animated position/rotation edits are refused.',{'object_id':{'type':'string'},'position':{'type':'array','minItems':3,'maxItems':3,'items':{'type':'number'}},'rotation_degrees':{'type':'array','minItems':3,'maxItems':3,'items':{'type':'number'}},'scale':{'type':'array','minItems':3,'maxItems':3,'items':{'type':'number','exclusiveMinimum':0}}}),
    'object_set_flag':('object.set_flag','Set visibility or lock through shared object-list commands. Unlock remains available on locked objects.',{'object_id':{'type':'string'},'flag':{'enum':['visible','locked']},'value':{'type':'boolean'}}),
    'object_duplicate':('object.duplicate','Duplicate through shared UI command, preserving material/mapping semantics; returns fresh object_id.',{'object_id':{'type':'string'}}),
    'object_remove':('object.remove','Remove an object through shared UI command; restore with scene_undo.',{'object_id':{'type':'string'}}),
    'material_response_read':('material.response_read','Read object dielectric response and retained material without editing. Reports graph roughness ownership; hit-dependent graph roughness is not one global number.',{'object_id':{'type':'string'}}),
    'material_response_set':('material.response_set','Patch optical response using the shared UI retained command. Choose base_preset glass to opt in. Preserves graph/mapping/source metadata. Base roughness is a fallback; graph roughness stays authoritative. RGB24 tint/color or null clears override.',{'object_id':{'type':'string'},'settings':{'type':'object','properties':{'base_preset':{'enum':['glass']},'transmission':{'type':'number','minimum':0,'maximum':1},'ior':{'type':'number','minimum':1,'maximum':2.5},'absorption_distance':{'type':'number','minimum':.25,'maximum':8},'thin_walled':{'type':'boolean'},'base_roughness':{'type':'number','minimum':0,'maximum':1},'interface_tint':{'description':'RGB24 integer 0..16777215, or null to clear; native command validates type.','minimum':0,'maximum':16777215},'absorption_color':{'description':'RGB24 integer 0..16777215, or null to clear; native command validates type.','minimum':0,'maximum':16777215}},'additionalProperties':False}}),
    'material_solid_catalog':('material.solid_catalog','Discover scalar solid graph nodes, inputs and typed controls.',{}),
    'material_solid_graph_read':('material.solid_graph_read','Read the effective mesh graph, its source and edit scope.',{'object_id':{'type':'string'}}),
    'material_solid_graph_edit':('material.solid_graph_edit','Apply one retained operation. set_controls takes a values object of numeric control assignments in one edit. publish_control takes a definition (id, label, node_id, parameter, minimum, maximum, default). set_control uses control_id and value (string). set_parameter uses node_id, parameter and value (string). connect uses node_id, input and source. add_node uses node_id, kind and required a/b/region_kind. set_layer_weight uses material_id and source.',{'object_id':{'type':'string'},'graph_digest':{'type':'string'},'scope':{'enum':['object','scene_shared']},'operation':{'type':'object'}}),
    'material_list_page':('material.list','Read the next material page at next_offset. Restart if revision changes.',{'offset':{'type':'integer','minimum':0}}),
    'material_list':('material.list','List stable object IDs, retained-row presence, locks and presets. Follow next_offset with material_list_page. Read only.',{}),
    'material_read':('material.read','Read the complete retained material row and mapping. Null retained means rowless legacy; does not create or normalize source.',{'object_id':{'type':'string'}}),
    'material_preset':('material.preset','Create or replace through the shared UI command. New refuses explicit source; Replace archives it.',{'object_id':{'type':'string'},'preset':{'enum':['noise3d','triplanar_checker','solid','composition','finish_wood','finish_canvas','finish_leather','finish_stock','finish_trace','finish_stamp','finish_recall', 'finish_paper', 'finish_plaster', 'restore_late', 'wear_late','timber', 'plaster', 'paper', 'leather', 'canvas', 'enamel', 'machined', 'glass_film', 'ceramic']},'replace':{'type':'boolean'}}),
    'material_assign':('material.assign','Assign a source object material to a recipient using fresh source identity.',{'object_id':{'type':'string'},'source_object_id':{'type':'string'}}),
    'material_duplicate':('material.duplicate','Duplicate material source identity on this object, as one shared history command.',{'object_id':{'type':'string'}}),
    'material_reset_source':('material.reset_source','Reset supported response/source parameters while preserving coordinates and unknown metadata.',{'object_id':{'type':'string'}}),
    'material_reset_mapping':('material.reset_mapping','Reset supported coordinates independently of source parameters.',{'object_id':{'type':'string'}}),
    'material_set_graph':('material.set_graph','Replace the typed surface graph through the same document validator as UI parameter edits. Use material_read first and preserve producer metadata.',{'object_id':{'type':'string'},'graph':{'type':'object'}}),
    'material_set_layer_value':('material.set_layer_value','Edit an enabled M3 layer by stable ID through the shared UI validator; unsupported source families are refused.',{'object_id':{'type':'string'},'layer_id':{'type':'string'},'group':{'enum':['','placement','parameters']},'property':{'type':'string'},'value':{'type':'number'}}),
}

METHODS.update({
 'sequence_read_section':('sequence.read_section','Read one bounded saved section or clock readback for large camera edits.',{'section':{'enum':['sequence','camera_rig','inspection_moves','sequence_volume','event_cameras','clocks']}}),
 'sequence_event_planner_read':('sequence.event_planner_read','Read transient event draft, independent clocks and drawn viewport token without scene mutation.',{}),
 'sequence_event_draft':('sequence.event_draft','Load a validated transient event draft and explicitly open the minimal Events tab. Scene/history unchanged until event_select.',{'intent':{'type':'object'}}),
 'sequence_event_pick':('sequence.event_pick','Query an actual recorded mesh surface in the drawn Events viewport at the selected event tick. Returns a body-local point; does not change the draft or scene.',{'x':{'type':'integer','minimum':0},'y':{'type':'integer','minimum':0},'viewport_token':{'type':'integer','minimum':1},'expected_revision':{'type':'integer','minimum':0}}),
 'sequence_event_candidates':('sequence.event_candidates','Resolve three event views from an immutable recorded state without editing the scene.',{'intent':{'type':'object'}}),
 'sequence_event_select':('sequence.event_select','Select a reviewed event proposal and retain a stationary lead-in, aimed orbit and explicit Resume policy through shared Undo.',{'intent':{'type':'object'},'candidate':{'type':'integer','minimum':0,'maximum':2},'proposal_sha256':{'type':'string','minLength':64,'maxLength':64}}),
 'sequence_event_remove':('sequence.event_remove','Remove an event plan and unlock its retained camera/shot seeds through shared Undo.',{'id':{'type':'string'}}),
 'sequence_read':('sequence.read','Read saved sequence, cameras, shot edit, inspection summaries and exact clock readback.',{}),
 'sequence_apply':('sequence.apply','Apply a complete typed authoring slice atomically through shared Undo; stale inspection dependencies refuse.',{'changes':{'type':'object','additionalProperties':False,'properties':{key:{'description':'Complete native-validated declaration, or null to remove.'} for key in ('sequence','camera_rig','inspection_moves','scene_timeline','motion_paths','motion_plans','sequence_volume','event_cameras')}}}),
 'sequence_source_setup':('sequence.source_setup','Bind the admitted rigid result with an explicit qualified prefix and final hold.',{}),
 'sequence_segment_split':('sequence.segment_split','Split the source segment at a local output frame, preserving mapping and duration.',{'frame':{'type':'integer','minimum':1}}),
 'sequence_segment_boundary':('sequence.segment_boundary','Move a source boundary while retaining total output duration; recompile source starts and enforce qualified coverage.',{'id':{'type':'string'},'end_frame':{'type':'integer','minimum':1}}),
 'sequence_segment_mode':('sequence.segment_mode','Set play/hold and recompute subsequent exact source starts; coverage and inspection locks are revalidated.',{'id':{'type':'string'},'kind':{'enum':['play','hold']}}),
 'sequence_setup':('sequence.setup','Create a named camera rig from the existing timeline and camera.',{}),
 'sequence_camera_upsert':('sequence.camera_upsert','Create or replace one complete camera definition.',{'camera':{'type':'object'}}),
 'sequence_camera_remove':('sequence.camera_remove','Remove an unreferenced named camera; dangling shots/locks refuse.',{'camera_id':{'type':'string'}}),
 'sequence_clock_set':('sequence.clock_set','Set a camera continuous, selected or clip clock with exact rational values.',{'camera_id':{'type':'string'},'clock':{'type':'object'}}),
 'sequence_shots_set':('sequence.shots_set','Replace the complete gap-free shot schedule without retiming simulation.',{'shots':{'type':'array','items':{'type':'object'}}}),
 'sequence_inspect':('sequence.inspect','Capture a recorded rigid target and source camera at an exact Hold; create a bounded orbit shot. Limits are world units and seconds.',{'id':{'type':'string','minLength':1,'maxLength':39,'description':'Stable letters/digits/underscore/hyphen identifier; native validator enforces it.'},'camera_id':{'type':'string'},'target_id':{'type':'string'},'start_frame':{'type':'integer','minimum':0},'frame_count':{'type':'integer','minimum':2},'angle':number(-25.132741228718345,25.132741228718345),'max_speed':{'type':'number','exclusiveMinimum':0},'acceleration':{'type':'number','exclusiveMinimum':0},'braking':{'type':'number','exclusiveMinimum':0}}),
 'sequence_inspection_remove':('sequence.inspection_remove','Remove an inspection lock through shared Undo. Its derived camera/shot remain editable.',{'id':{'type':'string'}}),
})


# Keep each tool's arguments fully required for the reloading bridge.
# Existing RGB and seeded tool signatures stay valid for older clients.
METHODS['render_start_spectral']=('render.start','Render a spectral photon scene using the native frame controls.',{
    **METHODS['render_start'][2], 'integrator':{'enum':['disney_v3_spectral']},
    'temporal_frames':{'const':1},
    'spectral_deposition':{'enum':['surface','surface_volume']},
    'photons_per_source_override':{'type':'integer','minimum':0,'maximum':262144},
    'exposure_stops':{'type':'integer','minimum':-1,'maximum':2}})

METHODS['render_start_spectral_gather']=('render.start','Render V3 surface photons with a selectable gather.',{
    **METHODS['render_start_spectral'][2],
    'gather_override':{'enum':['scene','fixed','adaptive_scattered']}})


METHODS['render_start_spectral_convergence']=('render.start','Render V3 with balanced edge sampling and measured convergence.',{
    **METHODS['render_start_spectral_gather'][2],
    'sampling_override':{'type':'integer','minimum':0,'maximum':2},
    'max_passes_override':{'type':'integer','minimum':0,'maximum':1048576}})


METHODS['render_start_v3']=('render.start','Render the saved/default ordinary V3 scene through the same native job as the UI. Zero camera_samples_override preserves the saved profile; no transport enable switches are needed.',{**METHODS['render_start'][2],'integrator':{'const':'disney_v3_spectral'},'temporal_frames':{'const':1},'camera_samples_override':{'type':'integer','minimum':0,'maximum':8192}})
_shutter_time = {'type':'object','properties':{'numerator':{'type':'integer','minimum':0},
                'denominator':{'type':'integer','minimum':1}},
                 'required':['numerator','denominator'],'additionalProperties':False}
_shutter_properties = {
    'mode':{'enum':['off','physical','held_world']},'alignment':{'enum':['center','open']},
    'duration_s':_shutter_time,'held_simulation_time_s':_shutter_time,
    'time_strata':{'type':'integer','minimum':1,'maximum':128},
    'camera_spp_per_stratum':{'type':'integer','minimum':1,'maximum':8192},
    'seed':{'type':'integer','minimum':0,'maximum':2147483647},'rigid_subtick':{'type':'boolean'},
}
_shutter_settings = {'type':'object','properties':_shutter_properties,
                     'required':list(_shutter_properties),'additionalProperties':False}
_shutter_job = {key:METHODS['render_start'][2][key] for key in ('request_id','width','height','frame')}
METHODS['render_shutter_read']=('render.shutter_read','Read the scene shutter defaults. Older scenes default to off.',{})
METHODS['render_shutter_set']=('render.shutter_set','Change scene shutter defaults through Undo, Redo and Save.',{'shutter':_shutter_settings})
METHODS['render_shutter_start']=('render.shutter_start','Render one V3 frame with the scene shutter defaults and authored shot camera.',_shutter_job)
METHODS['render_shutter_start_override']=('render.shutter_start_override','Render one V3 frame with explicit per-job shutter settings. The scene defaults stay saved separately.',{**_shutter_job,'shutter':_shutter_settings})
METHODS['render_profile_read']=('render.profile_read','Read the saved ordinary V3 profile or its pinned default without rendering or changing the scene.',{})
METHODS['render_profile_set']=('render.profile_set','Replace the ordinary V3 optical profile through the shared Undo/Redo and Save owner. Opaque surface_path_v1 and explicit legacy_direct_v1 are supported; validation and source ownership are shared with native rendering.',{'profile':{'type':'object'}})

_preview_frame = {'type':'integer','minimum':0,'maximum':1000000000}
_preview_job = {'job_id':{'type':'string','minLength':32,'maxLength':32}}
METHODS['preview_plan']=('preview.plan','Plan an inclusive Direct Light range on the saved scene. Poll preview_status for the plan ID and timing.',{
    'first':_preview_frame,'last':_preview_frame,'step':{'type':'integer','minimum':1},
    'pins':{'type':'array','items':_preview_frame},'width':{'type':'integer','minimum':16,'maximum':2048},
    'height':{'type':'integer','minimum':16,'maximum':2048},
    'ambient':{'description':'RGB ambient fill strength from 0 to 1, or null to inherit scene lighting.','minimum':0,'maximum':1}})
METHODS['preview_start']=('preview.start','Start the current exact preview plan. Poll preview_status for progress, the operation ID and verified results.',{'plan_id':{'type':'string','minLength':64,'maxLength':64}})
METHODS['preview_status']=('preview.status','Read current plan timing, progress and accepted or candidate video and receipt paths.',{})
METHODS['preview_results']=('preview.results','Verify and read a retained preview by job ID. Poll preview_status for the result.',_preview_job)
METHODS['preview_refresh']=('preview.refresh','Refresh verified results from disk and finish pending preview cleanup after reopening.',{})
METHODS['preview_cancel']=('preview.cancel','Request cancellation of the active preview render by operation ID.',{'operation_id':{'type':'integer','minimum':1}})
METHODS['preview_accept']=('preview.accept','Accept a verified candidate by job ID and retire the prior accepted preview.',_preview_job)
METHODS['preview_discard']=('preview.discard','Discard the current verified candidate by job ID.',_preview_job)
METHODS['preview_storage_inventory']=('preview.storage_inventory','Inventory retained preview media and dependencies without changing the review. Poll preview_status for the result.',{
    'kind':{'enum':['motion','optics','transition']}})
METHODS['preview_storage']=('preview.storage','Manage an exact accepted preview job. Use prune-plan before prune. Poll preview_status for the result.',{
    'kind':{'enum':['motion','optics','transition']},
    'operation':{'enum':['keep','unkeep','prune-plan','prune']},
    **_preview_job})

_preview_optical_settings = {
    'frame':{'type':'integer','minimum':-1,'maximum':1000000000},
    'mode':{'enum':['off','physical','both']},
    'quality':{'enum':['quick','fine']},
    'duration':{'type':'string','maxLength':45},
    'alignment':{'enum':['saved','center','open']},
    'crop':{'type':'array','items':{'type':'integer','minimum':0},'minItems':4,'maxItems':4},
}
METHODS['preview_optics_start']=('preview.optics_start','Render selected marked frames using the saved lens. A frame of -1 selects all marks. Empty duration inherits the saved shutter. Poll preview_status.',{
    'plan_id':{'type':'string','minLength':64,'maxLength':64},
    'options':{'type':'object','properties':_preview_optical_settings,
               'required':['frame','mode','quality','duration','alignment'],'additionalProperties':False}})
METHODS['preview_optics_results']=('preview.optics_results','Verify a retained optical comparison by job ID. Poll preview_status.',_preview_job)
METHODS['preview_optics_refresh']=('preview.optics_refresh','Refresh the separate saved optical review and recover pending cleanup.',{})
METHODS['preview_optics_accept']=('preview.optics_accept','Accept a verified optical comparison independently of the motion clip.',_preview_job)
METHODS['preview_optics_discard']=('preview.optics_discard','Discard an optical candidate without changing the motion clip.',_preview_job)

_preview_clip_settings = {
    **{key:value for key,value in _preview_optical_settings.items() if key != 'frame'},
    'mark':_preview_frame, 'before':_preview_frame, 'after':_preview_frame, 'step':{'type':'integer','minimum':1},
}
METHODS['preview_transition_start']=('preview.transition_start','Render a short V3 clip around a marked frame. The extent is clipped to the planned range. Poll preview_status.',{
    'plan_id':{'type':'string','minLength':64,'maxLength':64},
    'options':{'type':'object','properties':_preview_clip_settings,
               'required':['mark','before','after','step','mode','quality','duration','alignment'],'additionalProperties':False}})
METHODS['preview_transition_results']=('preview.transition_results','Verify a retained transition clip by job ID. Poll preview_status.',_preview_job)
METHODS['preview_transition_refresh']=('preview.transition_refresh','Refresh the separate saved transition review.',{})
METHODS['preview_transition_accept']=('preview.transition_accept','Accept a verified transition clip independently.',_preview_job)
METHODS['preview_transition_discard']=('preview.transition_discard','Discard a transition candidate without changing the other reviews.',_preview_job)
METHODS['preview_final_check']=('preview.final_check','Check the two accepted reviews against final V3 intent. Poll preview_status for the readback.',{
    'options':{'type':'object','properties':{
        'mode':{'enum':['off','physical']},'first':_preview_frame,'last':_preview_frame,
        'width':{'type':'integer','minimum':16},'height':{'type':'integer','minimum':16},
        'off_spp':{'type':'integer','minimum':1,'maximum':8192},
        'strata':{'type':'integer','minimum':1,'maximum':128}, 'spp':{'type':'integer','minimum':1,'maximum':8192},
        'duration':{'type':'string','maxLength':45},'alignment':{'enum':['center','open']}},
        'required':['mode'],'additionalProperties':False}})

def tool_list():
    result=[]
    for name,(method,description,fields) in METHODS.items():
        properties=dict(fields)
        if method not in ('viewport.read','preview.status','sequence.event_planner_read','sequence.event_pick','sequence.event_candidates','sequence.read','sequence.read_section','mesh.read','mesh.import_status','motion_plan.read','follower_orientation.read','path.list','path.read','animation.read','animation.track_read','scene.read','scene.connect','material.solid_graph_read','material.solid_catalog','material.list','material.read','material.response_read','object.list','object.read','camera.read','lighting.read','render.read','render.profile_read','render.shutter_read','render.status','render.results'):properties['expected_revision']={'type':'integer','minimum':0}
        result.append({'name':name,'description':description,'inputSchema':{
            'type':'object','properties':properties,'required':list(properties),'additionalProperties':False}})
    return result
