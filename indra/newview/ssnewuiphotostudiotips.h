/**
 * @file ssnewuiphotostudiotips.h
 * @brief Photo Studio's tip cards in the new interface (#703): one short sentence per row, the slider's ends, a key row
 *        where a row has an action of its own. Camera mode's cards are the model. The catalog's tips stay the classic
 *        floater's.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#pragma once

#include <cstring>
#include <cctype>
#include <string>
#include <utility>

namespace ssphoto
{
// A row's card: what it does in one sentence; a slider's left and right ends; key rows ("Click\tchoose a color", rows
// split by '\n'). Named by the row's first control, as the catalog names it.
struct RowTip
{
    const char* name;
    const char* what;
    const char* low;
    const char* high;
    const char* keys;
};

namespace tips
{
constexpr const char* kColor = "Click\tchoose a color";
constexpr const char* kSwitchGrade = "Off compares the picture without it. Nothing is saved, and it comes back on when Photo Studio closes.";

inline const RowTip* table(int& count)
{
    static const RowTip rows[] = {
        // ---- Look: Exposure ----
        { "tone_type_combo", "How the scene's brightness is fitted to your screen.", "", "", "" },
        { "tone_exposure", "How bright the picture is, before tone mapping.", "Darker", "Brighter", "" },
        { "tone_mix", "How much of the tone mapping is applied.", "None", "Full", "" },
        { "tone_aces_white", "The brightness that becomes white with ACES.", "Clips sooner", "Keeps highlights", "" },
        { "tone_reinhard_white", "The brightness that becomes white with Reinhard.", "Clips sooner", "Keeps highlights", "" },
        { "tone_filmic_white", "The brightness that becomes white with Filmic.", "Clips sooner", "Keeps highlights", "" },
        { "tone_agx_contrast", "The contrast of AgX.", "Flatter", "Punchier", "" },
        { "tone_agx_white", "The brightness that becomes white with AgX.", "Clips sooner", "Keeps highlights", "" },
        { "tone_autoexposure", "Adjusts the exposure to how bright the scene is, as your eyes do.", "", "", "" },
        { "tone_autoexp_coeff", "How strongly automatic exposure answers the scene's brightness.", "Gently", "Strongly", "" },
        { "tone_autoexp_speed_error", "How fast the exposure moves while it is far off.", "Slowly", "Quickly", "" },
        { "tone_autoexp_speed_target", "How fast the exposure settles once it is close.", "Slowly", "Quickly", "" },
        { "tone_autoexp_sky", "The sky's own settings set how far automatic exposure may go.", "", "", "" },
        // ---- White balance and tone ----
        { "basic_temp", "Shifts every color warmer or cooler.", "Warmer", "Cooler", "" },
        { "basic_tint", "Shifts every color toward magenta or green.", "Magenta", "Green", "" },
        { "basic_wb_pick", "Sets Temperature and Tint so a spot you pick looks neutral.", "", "",
          "Click\tthen click something in the world that should be white or gray" },
        { "basic_contrast", "How far the dark and light tones are pushed apart.", "Flatter", "Punchier", "" },
        { "basic_highlights", "Pulls back or brightens the brightest tones, the midtones kept.", "Recover", "Boost", "" },
        { "basic_shadows", "Deepens or lifts the darkest tones, the midtones kept.", "Deeper", "Lifted", "" },
        { "basic_whites", "The level that becomes pure white.", "Brighter", "Dimmer", "" },
        { "basic_blacks", "The level that becomes pure black.", "Lighter", "Deeper", "" },
        { "basic_brightness", "Makes the whole picture lighter or darker, after tone mapping.", "Darker", "Lighter", "" },
        { "basic_vibrance", "Strengthens muted colors more than strong ones, gentle on skin.", "Muted", "Vivid", "" },
        { "basic_saturation", "How strong every color is.", "Gray", "Vivid", "" },
        { "basic_hue_shift", "Turns every color around the color wheel.", "", "", "" },
        // ---- Tone curve, split toning, LUT ----
        { "tone_curve_channel", "Which curve the graph edits: all channels together, or one.", "", "", "" },
        { "curve_amount", "How much of the curves is applied.", "None", "Full", "" },
        { "split_amount", "How strong the shadow and highlight tints are.", "None", "Strong", "" },
        { "split_midtone_amount", "How strong the midtone tint is.", "None", "Strong", "" },
        { "split_balance", "Where the shadows end and the highlights begin.", "More shadows", "More highlights", "" },
        { "split_shadow_width", "How softly the shadow tint fades out.", "Hard", "Soft", "" },
        { "split_highlight_width", "How softly the highlight tint fades out.", "Hard", "Soft", "" },
        { "colorlut_combo", "The look-up table the picture is graded with. Your own go in the LUT folder.", "", "", "" },
        { "lut_strength", "How strongly the LUT changes the picture.", "None", "Full", "" },
        { "lut_open_folder", "Opens your LUT folder. New files are listed the next time Photo Studio opens.", "", "", "" },
        // ---- Grain and sharpening ----
        { "grain_style_combo", "The grain's character: mono, color, coarse film or sensor noise.", "", "", "" },
        { "grain_amount", "How much film grain there is.", "None", "Heavy", "" },
        { "grain_size", "How large the grains are.", "Fine", "Coarse", "" },
        { "grain_range", "Which tones the grain shows in most.", "Shadows", "Highlights", "" },
        { "grain_tint", "The grain's color. White is neutral.", "", "", kColor },
        { "grain_animated", "New grain every frame, as on real film.", "", "", "" },
        { "sharp_cas", "Sharpens fine detail where it is soft, without halos.", "Off", "Sharp", "" },
        // ---- Lens: Depth of field ----
        { "dof_fnumber", "The lens opening: a lower number blurs more around the focus.", "More blur", "Less blur", "" },
        { "dof_focal_length", "The lens's length: a longer lens blurs the background more.", "Wide", "Long", "" },
        { "dof_focus_locked", "Holds the focus where it is now. Not kept between sessions.", "", "", "" },
        { "dof_focus_pointer", "Focuses on whatever is under the pointer.", "", "", "" },
        { "dof_fov", "The field of view the blur is worked out for.", "Narrow", "Wide", "" },
        { "dof_max_cof", "Caps how strong the blur can get.", "Subtle", "Strong", "" },
        { "dof_res_scale", "The resolution the blur is worked out at.", "Faster", "Sharper", "" },
        { "dof_transition", "How long the focus takes to move to a new distance.", "At once", "Slowly", "" },
        { "dof_near_blur", "Blurs what is in front of the focus too.", "", "", "" },
        { "dof_edit_mode", "Keeps depth of field on while the build tools are open.", "", "", "" },
        // ---- Bokeh ----
        { "bokeh_blades_combo", "The shape of out-of-focus highlights: round, or the blades' polygon.", "", "", "" },
        { "bokeh_anamorphic", "Stretches out-of-focus highlights into ovals.", "Wider", "Taller", "" },
        { "bokeh_highlight_gain", "Makes bright out-of-focus spots stand out as discs.", "Even", "Distinct", "" },
        { "bokeh_cat_eye", "Clips out-of-focus highlights into slivers toward the edges.", "None", "Strong", "" },
        { "aberration_spherical", "Hollows out-of-focus highlights into rings, or fills them in.", "", "", "" },
        { "aberration_field", "Swirls out-of-focus highlights around the middle, or draws them into comets.", "Comets", "Swirl", "" },
        { "aberration_field_falloff", "How far in from the corners Field stretch reaches.", "Farther in", "Corners only", "" },
        { "aberration_coma", "Draws highlights near the corners into comets.", "None", "Strong", "" },
        { "bokeh_highlight_threshold", "How bright a spot must be for Highlight gain to lift it.", "All", "Brightest only", "" },
        { "bokeh_highlight_clamp", "Caps how far one bright spot spreads. Lower stops glints flickering.", "", "", "" },
        { "bokeh_blade_rotation", "Turns the aperture's polygon.", "", "", "" },
        { "bokeh_blade_curvature", "Rounds the blades back toward a circle.", "Straight", "Round", "" },
        { "bokeh_fringe_amount", "Colors the rims of out-of-focus highlights.", "None", "Strong", "" },
        { "bokeh_fringe_near_tint", "The rim color in front of the focus.", "", "", kColor },
        { "bokeh_fringe_far_tint", "The rim color behind the focus.", "", "", kColor },
        // ---- Distortion, chromatic aberration, vignette ----
        { "distortion_amount", "How much the lens bends the picture. Name tags and the interface stay straight.", "None", "Full", "" },
        { "distortion_k1", "Bows straight lines outward or inward.", "Barrel", "Pincushion", "" },
        { "distortion_squeeze", "Stretches the picture sideways, as an anamorphic lens does.", "Spherical", "Anamorphic", "" },
        { "distortion_k2", "Shapes the bend toward the corners.", "", "", "" },
        { "distortion_fit_combo", "How the bent picture is scaled: black corners left, fitted, or filled.", "", "", "" },
        { "vec3_RenderLensDistortionCenter_0", "Where the bend is centered.", "", "", "" },
        { "vec3_RenderLensDistortionTangential_0", "Tilts the bend, as a lens not quite square to the sensor.", "", "", "" },
        { "ca_strength", "How strong the color fringes toward the edges are.", "None", "Strong", "" },
        { "ca_falloff", "How quickly the fringes grow toward the edges.", "Across the frame", "Edges only", "" },
        { "ca_anisotropy", "Stretches the fringes along one direction.", "None", "Strong", "" },
        { "ca_angle", "The direction Anisotropy stretches the fringes.", "", "", "" },
        { "ca_offset_rx", "Which way red shifts, left or right.", "Left", "Right", "" },
        { "ca_offset_ry", "Which way red shifts, up or down.", "Down", "Up", "" },
        { "ca_offset_bx", "Which way blue shifts, left or right.", "Left", "Right", "" },
        { "ca_offset_by", "Which way blue shifts, up or down.", "Down", "Up", "" },
        { "vignette_amount", "How dark the corners get.", "None", "Dark", "" },
        { "vignette_radius", "How far in the vignette reaches.", "Tight", "Wide", "" },
        { "vignette_feather", "How the darkening spreads: a soft haze, or the corners only.", "Gentle", "Corners", "" },
        { "vignette_soft", "How soft the vignette's edge is.", "Hard", "Soft", "" },
        { "vignette_shape", "Round, or a rounded square.", "Round", "Square", "" },
        { "vignette_midpoint", "Where the middle color sits. At the left there is none.", "", "", "" },
        { "vignette_color", "The color at the edge.", "", "", kColor },
        { "vignette_midcolor", "The color between the middle and the edge.", "", "", kColor },
        { "vec3_RenderVignetteCenter_0", "Where the vignette is centered.", "", "", "" },
        { "vignette_aspect", "Keeps the vignette round on wide screens.", "", "", "" },
        // ---- Bloom, glow ----
        { "bloom_strength", "How strongly bright light spills over.", "None", "Strong", "" },
        { "bloom_threshold", "How bright light must be to bloom.", "More blooms", "Brightest only", "" },
        { "bloom_scatter", "How wide the bloom spreads.", "Tight", "Wide", "" },
        { "bloom_knee", "How gradually light starts to bloom below the threshold.", "Sharp", "Gradual", "" },
        { "bloom_alpha_boost", "How bright glowing objects bloom.", "Dim", "Bright", "" },
        { "bloom_mips", "How many layers the bloom is built from: more is wider and softer.", "Tight", "Wide", "" },
        { "bloom_res_scale_combo", "The resolution the bloom starts at: lower is faster and wider.", "", "", "" },
        { "bloom_halation", "A warm halo around bright highlights, as on film.", "", "", "" },
        { "bloom_halation_strength", "How strong the halo is.", "None", "Strong", "" },
        { "bloom_halation_tint", "The halo's color.", "", "", kColor },
        { "bloom_sat_preserve", "Keeps bloomed colors their own hue instead of washing out to white.", "Washes out", "Keeps color", "" },
        { "bloom_hue_highlights", "Keeps bright bloomed colors from bleaching, as far as Keep saturation says.", "", "", "" },
        { "glow_strength", "How strong the glow is.", "None", "Strong", "" },
        { "glow_width", "How wide the glow spreads.", "Narrow", "Wide", "" },
        { "glow_iterations", "How many blur passes: smoother and wider, but slower.", "Fewer", "More", "" },
        { "glow_max_alpha", "Caps the glow picked up from bright parts of the scene.", "Less", "More", "" },
        { "glow_min_lum", "How bright the scene must be to glow on its own.", "More glows", "Off", "" },
        { "glow_hdr", "Keeps the glow in high dynamic range.", "", "", "" },
        { "glow_warmth", "Picks what glows by brightness, or by warmth.", "Brightness", "Warmth", "" },
        { "vec3_RenderGlowLumWeights_0", "How much red, green and blue count toward brightness.", "", "", "" },
        { "vec3_RenderGlowWarmthWeights_0", "How much red, green and blue count toward warmth.", "", "", "" },
        { "glow_noise", "Dithers the glow to hide banding.", "", "", "" },
        // ---- Cross filter, lens flare, lens dirt ----
        { "crossfilter_points_combo", "How many arms each star has.", "", "", "" },
        { "crossfilter_strength", "Turns bright points into stars, as an etched filter does. Needs bloom.", "None", "Strong", "" },
        { "crossfilter_length", "How far the arms reach.", "Short", "Long", "" },
        { "crossfilter_angle", "Turns the whole star.", "", "", "" },
        { "crossfilter_falloff", "How quickly each arm fades.", "Long spokes", "Tight", "" },
        { "crossfilter_chromatic", "Rainbow colors along the arms.", "None", "Strong", "" },
        { "flare_strength", "How strong the sun's lens flare is.", "Off", "Strong", "" },
        { "flare_glow", "The soft glow around the sun.", "None", "Strong", "" },
        { "flare_starburst", "Spikes from the sun.", "None", "Strong", "" },
        { "flare_streak_tint", "The streak's color.", "", "", kColor },
        { "flare_streak_length", "How far the streak stretches across the picture.", "Short", "Full width", "" },
        { "flare_streak_falloff", "How quickly the streak fades toward its tips.", "Long tail", "Short", "" },
        { "flare_streak_thickness", "How thick the streak is.", "Hairline", "Soft band", "" },
        { "flare_streak_intensity", "How bright the streak is.", "Faint", "Bright", "" },
        { "flare_chromatic_spread", "How far red and blue split along the streak.", "None", "Rainbow", "" },
        { "flare_glow_radius", "How large the glow around the sun is.", "Small", "Large", "" },
        { "flare_glow_falloff", "How soft the glow around the sun is.", "Spread", "Tight", "" },
        { "flare_ghost", "Rings on the line from the sun through the middle of the picture.", "None", "Strong", "" },
        { "flare_ghost_count", "How many ghost rings there are.", "Few", "Many", "" },
        { "flare_ghost_spacing", "How far apart the ghost rings are.", "Close", "Far", "" },
        { "flare_halo", "The ring opposite the sun.", "None", "Strong", "" },
        { "flare_halo_radius", "How large the halo ring is.", "Small", "Large", "" },
        { "flare_halo_width", "How thick the halo ring is.", "Crisp", "Diffuse", "" },
        { "flare_starburst_spikes", "How many pairs of spikes there are.", "Few", "Many", "" },
        { "flare_starburst_sharpness", "Soft, wide rays or thin needles.", "Soft", "Needles", "" },
        { "flare_starburst_length", "How long the spikes are.", "Short", "Long", "" },
        { "flare_occlusion_scale", "How near the sun something must pass to dim the flare.", "Close only", "Farther out", "" },
        { "flare_fade_time", "How long the flare takes to appear when the sun comes out.", "Quick", "Calm", "" },
        { "lensdirt_strength", "How much the dirt on the lens catches bright light.", "None", "Strong", "" },
        { "lensdirt_grime", "How dirty the glass is.", "Clean", "Grimy", "" },
        { "lensdirt_mote_scale", "How large the dust specks are.", "Fine", "Large", "" },
        { "lensdirt_smudge", "The wipe marks a cloth leaves.", "None", "Strong", "" },
        { "lensdirt_scratches", "How scratched the glass is.", "None", "Many", "" },
        { "lensdirt_seed", "Shuffles where the dirt is.", "", "", "" },
        { "lensdirt_toe", "How much of the faint grime is left.", "More", "Brightest only", "" },
        { "lensdirt_gain", "How bright the dirt is.", "Dim", "Bright", "" },
        { "lensdirt_bloom_response", "How much bloom lights up the dirt.", "None", "Full", "" },
        { "lensdirt_flare_response", "How much the lens flare lights up the dirt.", "None", "Full", "" },
        // ---- Sky: Day cycle, haze, fog and mist ----
        { "day_freeze", "Holds the sky and water at one point of the day. Off puts back what you had.", "", "", "" },
        { "day_time", "Where in this region's day cycle the sky holds.", "Cycle start", "Cycle end", "" },
        { "day_sunrise", "Moves the held sky to a point of this region's day.", "", "", "Click\thold the sky there" },
        { "day_pause_clouds", "Stops the clouds drifting.", "", "", "" },
        { "day_restore_environment", "Drops your own sky and goes back to the parcel's or region's.", "", "", "" },
        { "haze_RenderVKHazeStartDistance", "How far away the height fog starts.", "", "", "" },
        { "haze_RenderVKHazeMaxOpacity", "The thickest the height fog gets.", "", "", "" },
        { "fog_ambient", "How much the sky lights the fog.", "None", "Bright", "" },
        { "fog_sun", "How strong the sun's and moon's shafts are. Needs shadows.", "None", "Strong", "" },
        { "fog_lamps", "How much lamps and projectors light the fog.", "None", "Strong", "" },
        { "fog_range", "How far shadows and lamps reach in the fog.", "Near", "Far", "" },
        { "fog_history", "Smooths the fog between frames: calmer, but slower to follow.", "Off", "Calm", "" },
        { "fog_water_mist", "Mist over water, following the sun and the weather.", "None", "Thick", "" },
        { "mist_on", "Low mist rolling over the ground. Experimental.", "", "", "" },
        { "mist_density", "How thick the mist is.", "Thin", "Thick", "" },
        { "mist_base", "How high above the water the mist is thickest.", "Low", "High", "" },
        { "mist_height", "How tall the mist is.", "Low", "Tall", "" },
        { "mist_breakup", "How much the mist breaks into banks and gaps.", "Even", "Patchy", "" },
        { "mist_bank", "How large the banks are.", "Small", "Large", "" },
        { "mist_roll", "How much the top of the mist rises and falls.", "Flat", "Rolling", "" },
        { "mist_speed", "How fast the mist drifts. Everyone sees the same drift.", "Still", "Fast", "" },
        { "mist_heading", "The compass direction the mist drifts toward.", "", "", "" },
        // ---- Particle fog, sky effects ----
        { "pfog_quality_combo", "How much work the fog gets: its steps and resolution.", "", "", "" },
        { "pfog_debug_combo", "Views for finding faults: conversion, erosion and lighting.", "", "", "" },
        { "pfog_density", "How thick the fog is.", "Thin", "Solid", "" },
        { "pfog_billow", "How much the fog breaks into lumps.", "Solid", "Lumpy", "" },
        { "pfog_bscale", "How large the lumps are.", "Small", "Large", "" },
        { "pfog_erosion", "How ragged the edges are.", "Smooth", "Wispy", "" },
        { "pfog_heavy", "How fast the fog sinks and pools on the floor.", "Light", "Heavy", "" },
        { "pfog_distance", "Past this distance particles stay plain particles.", "Near", "Far", "" },
        { "pfog_steps", "How finely the fog is sampled.", "Faster", "Finer", "" },
        { "pfog_res", "The resolution the fog is drawn at.", "Faster", "Sharper", "" },
        { "pfog_nearres", "The resolution while fog is near the camera.", "Faster", "Sharper", "" },
        { "pfog_history", "How many frames are blended: steadier, but it trails when the fog moves.", "Quick", "Steady", "" },
        { "pfog_shadowl", "How many lamps the fog casts shadows from.", "None", "More", "" },
        { "aurora_intensity", "Northern lights in the night sky, seen only by you.", "Off", "Vivid", "" },
        { "star_count_combo", "How many stars the night sky has.", "", "", "" },
        { "meteors_enable", "Shooting stars at night, seen only by you.", "", "", "" },
        { "meteor_max_count", "How many shooting stars there may be at once.", "Few", "Many", "" },
        { "meteor_spawn_interval", "The average time between shooting stars.", "Often", "Rarely", "" },
        // ---- Scene: Shadows and ambient occlusion ----
        { "shadow_detail_combo", "Which lights cast shadows.", "", "", "" },
        { "shadow_filter_combo", "How soft shadow edges are.", "", "", "" },
        { "shadow_res_scale_combo", "How sharp the sun's and moon's shadows are.", "", "", "" },
        { "shadow_avatar_combo", "How much of each avatar casts a shadow.", "", "", "" },
        { "shadow_translucent", "Glass casts shadows tinted by its color.", "", "", "" },
        { "shadow_sun_mode_combo", "How the sun and moon cast shadows: shadow maps or ray traced.", "", "", "" },
        { "shadow_proj_mode_combo", "How projector lights cast shadows.", "", "", "" },
        { "shadow_rt_res_combo", "The resolution ray-traced shadows are traced at.", "", "", "" },
        { "shadow_rt_softness", "How soft ray-traced shadow edges are.", "Sharp", "Soft", "" },
        { "shadow_proj_budget", "How many projectors cast shadows at once.", "None", "More", "" },
        { "shadow_ssao", "Darkens corners and creases, where less light reaches.", "", "", "" },
        { "godrays_combo", "Shafts of sun and moonlight through gaps.", "", "", "" },
        { "godrays_intensity", "How strong the light shafts are.", "Faint", "Strong", "" },
        { "shadow_bias", "Lifts sun shadows off surfaces. Raise it if they speckle.", "Closer", "Cleaner", "" },
        { "shadow_offset", "Moves sun shadow samples off the surface.", "", "", "" },
        { "shadow_spot_bias", "Lifts projector shadows off surfaces, along the surface.", "", "", "" },
        { "shadow_spot_offset", "Moves projector shadows toward the light.", "", "", "" },
        { "shadow_rt_bias", "Lifts ray-traced shadow rays off the surface.", "", "", "" },
        { "ssao_blur_size", "How soft the occlusion is.", "Sharp", "Soft", "" },
        { "ssao_scale", "How far the occlusion reaches.", "Near", "Far", "" },
        { "ssao_max_scale", "Caps how far the occlusion reaches on screen.", "", "", "" },
        { "ssao_factor", "How strong the occlusion is.", "Weak", "Strong", "" },
        { "vec3_RenderSSAOEffect_0", "How dark fully occluded places get.", "", "", "" },
        { "vec3_RenderSSAOEffect_1", "How much color fully occluded places keep.", "", "", "" },
        // ---- Reflections, detail and distance, anti-aliasing, preview ----
        { "reflect_detail_combo", "How reflection probes update.", "", "", "" },
        { "reflect_level_combo", "How much of the scene the probes cover.", "", "", "" },
        { "reflect_mirrors", "Mirror surfaces, at full quality.", "", "", "" },
        { "mirrors_res_combo", "How sharp mirrors are.", "", "", "" },
        { "mirrors_rate_combo", "How often mirrors update.", "", "", "" },
        { "ssr_iterations", "How many steps a reflection is searched for in: more is exact but slower.", "Faster", "Exact", "" },
        { "ssr_raystep", "How far each step goes.", "Short", "Long", "" },
        { "ssr_distance_bias", "How strictly far samples are turned away.", "", "", "" },
        { "ssr_depth_bias", "How strictly samples behind things are turned away.", "", "", "" },
        { "ssr_adaptive_step", "How much the steps grow as they go.", "", "", "" },
        { "reflect_count_combo", "The most reflection probes there may be.", "", "", "" },
        { "reflect_distance", "How far away probes are drawn and updated.", "Near", "Far", "" },
        { "perf_farclip", "How far the world is drawn.", "Near", "Far", "" },
        { "perf_volume_lod", "How far objects keep their detail.", "Low", "High", "" },
        { "perf_max_complexity", "Avatars costlier than this show as solid shapes. 0 is no limit.", "", "", "" },
        { "perf_max_nonimpostors", "How many avatars move fully; the rest are simpler. 0 is everyone.", "", "", "" },
        { "perf_texcomp_combo", "Compresses textures in video memory: far less memory, little visible loss.", "", "", "" },
        { "perf_complexity_mode_combo", "How the avatar limit is applied.", "", "", "" },
        { "perf_avatar_lod", "How far avatars keep their detail.", "Low", "High", "" },
        { "perf_physics_lod", "How far avatars' physics keeps moving.", "Low", "High", "" },
        { "perf_terrain_lod", "How detailed the ground is.", "Low", "High", "" },
        { "perf_terrain_smoothing", "Draws the ground smooth between its height points.", "", "", "" },
        { "perf_terrain_hex_tiling", "Hides the repeat of the ground's textures.", "", "", "" },
        { "perf_tree_lod", "How detailed trees are.", "Low", "High", "" },
        { "perf_flex_time", "How much time flexible prims get to move.", "Less", "More", "" },
        { "perf_max_particles", "The most particles on screen.", "Fewer", "More", "" },
        { "aa_method_combo", "How edges are smoothed.", "", "", "" },
        { "aa_quality_combo", "The quality of the chosen method.", "", "", "" },
        { "preview_mode_combo", "Shows the picture as people with a color-vision difference see it, or as an exposure map.", "", "", "" },
        { "preview_cvd_combo", "Adjusts the colors for a color-vision difference.", "", "", "" },
        { "preview_cvd_amount", "How strongly the colors are adjusted.", "None", "Full", "" },
        // ---- Camera ----
        { "cam_view_angle", "How wide the camera sees: the zoom Ctrl 0 and Ctrl 8 change.", "Narrow", "Wide", "" },
        { "cam_zoom_time", "How long the camera takes to move between views.", "Quick", "Slow", "" },
        { "cam_lag", "How far the camera trails the avatar.", "Locked", "Trailing", "" },
        { "cam_offset_scale", "How far behind the avatar the camera sits.", "Close", "Far", "" },
        { "cam_smoothing", "How gently the camera starts and stops.", "Snappy", "Gentle", "" },
        { "cam_show_fov", "Shows the field of view at the top left of the screen.", "", "", "" },
        { "cam_show_position", "Shows the camera's and avatar's positions at the top left of the screen.", "", "", "" },
        { "cam_mouse_sensitivity", "How far the view turns for a mouse move in mouselook.", "Slow", "Fast", "" },
        { "cam_first_person_avatar", "Shows your body and attachments in mouselook.", "", "", "" },
        { "cam_mouse_smooth", "Smooths the mouse in mouselook, at the cost of a little lag.", "", "", "" },
        { "cam_click_avatar_keeps", "Clicking your avatar leaves the camera where it is.", "", "", "" },
        { "cam_reset_on_tp", "Brings the camera behind you after a teleport.", "", "", "" },
        { "cam_reset_on_move", "Brings the camera behind you as soon as you move.", "", "", "" },
        { "cam_ignore_sim_constraints", "Lets the camera go through walls and into buildings.", "", "", "" },
        { "cam_joystick_avatar", "The 3D mouse walks and turns the avatar too.", "", "", "" },
        { "cam_joystick_build", "The 3D mouse moves the selection while you build.", "", "", "" },
        { "cam_auto_leveling", "Keeps the horizon level, so the camera never rolls.", "", "", "" },
        { "cam_zoom_direct", "An axis of the 3D mouse sets the zoom directly. Needs Zoom axis.", "", "", "" },
        { "cam_zoom_axis", "Which axis of the 3D mouse zooms. -1 is none.", "", "", "" },
        { "cam_open_joystick", "Opens the Joystick settings: the device, its axes and dead zones.", "", "", "" },
        { "cam_axis_lr", "How fast the camera slides sideways.", "Slow", "Fast", "" },
        { "cam_axis_ud", "How fast the camera rises and sinks.", "Slow", "Fast", "" },
        { "cam_axis_io", "How fast the camera moves forward and back.", "Slow", "Fast", "" },
        { "cam_axis_pitch", "How fast the camera tilts.", "Slow", "Fast", "" },
        { "cam_axis_yaw", "How fast the camera turns.", "Slow", "Fast", "" },
        { "cam_axis_roll", "How fast the camera rolls. Auto-level stops it.", "Slow", "Fast", "" },
        { "cam_axis_zoom", "Where the zoom rests with Zoom control on.", "", "", "" },
        { "cam_feathering", "How directly the camera follows the 3D mouse.", "Drifting", "Rigid", "" },
        // ---- the groups' switches ----
        { "section_basic", kSwitchGrade, "", "", "" },
        { "section_curve", kSwitchGrade, "", "", "" },
        { "section_primaries", kSwitchGrade, "", "", "" },
        { "section_split", kSwitchGrade, "", "", "" },
        { "section_lut", kSwitchGrade, "", "", "" },
        { "dof_enable", "Turns depth of field on. Off, everything is sharp.", "", "", "" },
        { "glow_enable", "Turns the glow on. It is used while HDR rendering is off.", "", "", "" },
        { "pfog_on", "Turns particle fog on. Needs volumetric fog.", "", "", "" },
        { "reflect_ssr", "Turns on reflections of what is on screen.", "", "", "" },
        { "cam_joystick_enabled", "Lets a joystick or 3D mouse drive the camera.", "", "", "" },
    };
    count = int(sizeof(rows) / sizeof(rows[0]));
    return rows;
}
} // namespace tips

// The card of the row whose first control is `name`; null where there is none.
inline const RowTip* rowTip(const char* name)
{
    if (!name)
        return nullptr;
    int                 n    = 0;
    const RowTip* const rows = tips::table(n);
    for (int i = 0; i < n; ++i)
        if (std::strcmp(rows[i].name, name) == 0)
            return &rows[i];
    return nullptr;
}

// What a group does, for its heading's card; "" for a group not named here. Named as the open and pinned sets name it
// (groupName: its first section's, or "lighting").
inline const char* groupTip(const std::string& group)
{
    static const std::pair<const char*, const char*> t[] = {
        // Look
        { "sec_tone", "How bright the picture is, and how the scene's light is fitted to your screen." },
        { "sec_basic", "The picture's warmth and tint, its contrast, and how strong its colors are." },
        { "sec_curve", "A curve that remaps the tones from shadows to highlights, for all channels or one." },
        { "sec_primaries", "Shifts the reds, greens and blues on their own: their hue and how strong they are." },
        { "sec_split", "Tints the shadows one color and the highlights another." },
        { "sec_lut", "Grades the picture with a look-up table, as a film or camera look." },
        { "sec_grain", "Film grain over the picture, and sharpening of soft detail." },
        // Lens
        { "sec_dof", "Blurs what is nearer or farther than the focus, as a camera lens does." },
        { "sec_bokeh", "The shape and character of out-of-focus highlights." },
        { "sec_distortion", "Bends the picture as a wide or anamorphic lens does." },
        { "sec_ca", "Red and blue fringes toward the edges of the picture, as a simple lens shows." },
        { "sec_vignette", "Darkens or tints the picture toward its corners." },
        { "sec_bloom", "Bright light spills over into the area around it." },
        { "sec_glow", "Glowing and bright surfaces spread a soft light, while HDR rendering is off." },
        { "sec_crossfilter", "Bright points become stars, as a star filter on the lens makes them." },
        { "sec_flare", "Streaks, rings and spikes when the sun is in view." },
        { "sec_lensdirt", "Dust, smudges and scratches on the lens, lit up by bright light." },
        // Sky
        { "sec_daycycle", "Holds the sky at one time of day, or lets it move on." },
        { "lighting", "The sun, moon and sky light, as only you see them." },
        { "sec_haze", "The haze that thickens with distance and colors the horizon." },
        { "sec_fog", "Fog lit by the sky, the sun and lamps, and mist over water and the ground." },
        { "sec_pfog", "Smoke, steam and mist made of particles, drawn as lit fog." },
        { "sec_skyfx", "Northern lights, stars and shooting stars in the night sky, seen only by you." },
        // Scene
        { "sec_shadow", "Which lights cast shadows and how sharp they are, and the shade in corners and creases." },
        { "sec_reflect", "Reflections from probes, from what is on screen, and in mirrors." },
        { "sec_perf", "How far the world is drawn, and how much detail it keeps." },
        { "sec_aa", "Smooths jagged edges." },
        { "sec_preview", "Shows the picture as people with a color-vision difference see it, or adjusts it for them." },
        // Camera
        { "sec_cammove", "How wide the camera sees, and how it moves and follows you." },
        { "sec_cammouse", "The view from your own eyes: how it turns with the mouse." },
        { "sec_cambehave", "Where the camera goes after a click, a teleport or a move." },
        { "sec_camjoy", "Driving the camera with a joystick or 3D mouse." },
    };
    for (const auto& [g, tip] : t)
        if (group == g)
            return tip;
    return "";
}

// A group switch's card. The grading groups' switches only compare, so their card names the group and says so.
inline std::string switchTip(const RowTip* row, const std::string& groupTitle)
{
    if (!row)
        return "";
    if (std::strcmp(row->what, tips::kSwitchGrade) != 0)
        return row->what;
    std::string name = groupTitle; // (lowercased as a word in a sentence, but not an acronym: LUT)
    if (name.size() > 1 && std::isupper((unsigned char)name[0]) && std::islower((unsigned char)name[1]))
        name[0] = char(std::tolower((unsigned char)name[0]));
    return "Off shows the picture without " + name + ". Nothing is lost, and it comes back on when Photo Studio closes.";
}

// A tip's first sentence without its asides in parentheses: for a row the table does not name yet (a new catalog row).
inline std::string firstSentence(const char* tip)
{
    std::string s = tip ? tip : "";
    if (const size_t end = s.find(". "); end != std::string::npos)
        s.erase(end + 1);
    for (size_t open = s.find(" ("); open != std::string::npos; open = s.find(" (", open))
    {
        const size_t close = s.find(')', open);
        if (close == std::string::npos)
            break;
        s.erase(open, close - open + 1);
    }
    if (!s.empty() && s.back() != '.')
        s += '.';
    return s;
}

// Tabs (board 37e).
inline const char* tabTip(const char* page)
{
    static const std::pair<const char*, const char*> t[] = {
        { "look", "The picture's light and color." },
        { "lens", "What the lens does: focus, blur, and light on the glass." },
        { "sky", "The sky, its light and the air." },
        { "scene", "Render quality: shadows, reflections, detail." },
        { "cam", "How the camera moves." },
        { "effects", "Shader effects, in the order they run." },
        { "camera_presets", "Camera views and saved camera setups." },
    };
    for (const auto& [p, tip] : t)
        if (page && std::strcmp(p, page) == 0)
            return tip;
    return "";
}
} // namespace ssphoto
