// Made by tools/mc_tables.py: 26843 bytes in all
uint16_t g_ai_spell_cooldown_reload[24];
int32_t g_mana_ball_thresholds[7];
int32_t g_trig_table_data[2560];
uint16_t g_atan_table_data[258];
uint16_t g_isqrt_seed_data[32];
int8_t g_quad_steps_data[40];
int32_t g_uv_table_data[256];
uint8_t g_tex_prop_shadow[164];
uint8_t g_tex_prop_flat[164];
uint8_t g_tex_prop_water[164];
uint8_t g_sprite_desc_data[3990];
uint8_t g_move_desc_data[960];
uint16_t g_type15_dir_weights[4];
uint8_t g_slope_tex_tables[288];
uint8_t fli_cue_scroll[14];
uint8_t fli_cue_levelose[42];
uint8_t fli_cue_intel[28];
uint8_t fli_cue_intro[882];
uint8_t fli_cue_title01[112];
uint8_t fli_cue_levelwin[42];
uint8_t fli_cue_logo[28];
uint8_t fli_cue_outro[56];
uint16_t fe_menu_items[39];
int32_t fe_slot_rects[24];
int16_t fe_lobby_slot_pos[16];
int16_t fe_device_pages[28];
int16_t fe_language_flags[8];
uint8_t fe_scan_ascii[57];
uint8_t fe_scan_ascii_shift[57];
uint8_t fe_scan_filter[57];
uint8_t fe_scan_filter_shift[57];
uint32_t fe_level_name_ptrs[71];
uint8_t fe_level_name_text[870];
uint8_t fe_slot_name_defaults[126];
uint8_t fe_lobby_slots_init[24];
uint32_t fe_sound_card_ptrs[50];
uint8_t fe_sound_card_text[528];
uint8_t g_hud_player_colours[16];
uint8_t g_hud_book_order[24];
uint32_t g_hud_credit_ptrs[112];
uint8_t g_hud_credit_text[1872];
uint8_t g_input_scancode_ascii[128];
uint8_t g_input_book_order[24];
int16_t g_input_mouse_start[4];
int16_t g_input_dblclick_window[1];
uint8_t g_opl_slot_ops[18];
uint8_t g_opl_vel_level[64];
uint32_t g_opl_note_freq[140];
int32_t g_player_flight_consts[13];
uint32_t g_player_name_ptrs[8];
uint8_t g_player_name_pool[84];
uint8_t g_spell_slot_order[24];
int32_t g_eye_offset_default[1];
int32_t g_slope_smooth_default[2];
uint8_t g_sprite_mode_lit[6];
uint8_t g_sprite_mode_fogged[6];
uint8_t g_sprite_dir_remap_13[16];
uint8_t g_sprite_dir_remap_14[16];
int16_t g_sprite_model_table[681];
int8_t g_corner_class_tuples[592];
uint8_t g_draw_type_frames[37];

static const struct { void *to; uint32_t at, bytes; } kTables[] = {
	{ g_ai_spell_cooldown_reload, 0x938c4, 48 },
	{ g_mana_ball_thresholds, 0x93910, 28 },
	{ g_trig_table_data, 0x987ec, 10240 },
	{ g_atan_table_data, 0x9b3ec, 516 },
	{ g_isqrt_seed_data, 0x4cdb0, 64 },
	{ g_quad_steps_data, 0x93b20, 40 },
	{ g_uv_table_data, 0x93b48, 1024 },
	{ g_tex_prop_shadow, 0x93930, 164 },
	{ g_tex_prop_flat, 0x939d4, 164 },
	{ g_tex_prop_water, 0x93a78, 164 },
	{ g_sprite_desc_data, 0x97678, 3990 },
	{ g_move_desc_data, 0x96a10, 960 },
	{ g_type15_dir_weights, 0x1ea40, 8 },
	{ g_slope_tex_tables, 0x94218, 288 },
	{ fli_cue_scroll, 0x516cc, 14 },
	{ fli_cue_levelose, 0x51710, 42 },
	{ fli_cue_intel, 0x51734, 28 },
	{ fli_cue_intro, 0x5174c, 882 },
	{ fli_cue_title01, 0x51ab8, 112 },
	{ fli_cue_levelwin, 0x51b28, 42 },
	{ fli_cue_logo, 0x51b70, 28 },
	{ fli_cue_outro, 0x51b88, 56 },
	{ fe_menu_items, 0x5167c, 78 },
	{ fe_slot_rects, 0x51d3c, 96 },
	{ fe_lobby_slot_pos, 0x51d1c, 32 },
	{ fe_device_pages, 0x51e0e, 56 },
	{ fe_language_flags, 0x51e46, 16 },
	{ fe_scan_ascii, 0x51e55, 57 },
	{ fe_scan_ascii_shift, 0x51e8e, 57 },
	{ fe_scan_filter, 0x51d9b, 57 },
	{ fe_scan_filter_shift, 0x51dd4, 57 },
	{ fe_level_name_ptrs, 0x97490, 284 },
	{ fe_level_name_text, 0x90b08, 870 },
	{ fe_slot_name_defaults, 0x9e469, 126 },
	{ fe_lobby_slots_init, 0x9e520, 24 },
	{ fe_sound_card_ptrs, 0x51bbc, 200 },
	{ fe_sound_card_text, 0x92ed0, 528 },
	{ g_hud_player_colours, 0x97630, 16 },
	{ g_hud_book_order, 0x97660, 24 },
	{ g_hud_credit_ptrs, 0x9861c, 448 },
	{ g_hud_credit_text, 0x92228, 1872 },
	{ g_input_scancode_ascii, 0x9e5e8, 128 },
	{ g_input_book_order, 0x97660, 24 },
	{ g_input_mouse_start, 0x9e5d8, 8 },
	{ g_input_dblclick_window, 0x9e5e0, 2 },
	{ g_opl_slot_ops, 0xa402d, 18 },
	{ g_opl_vel_level, 0xa42dc, 64 },
	{ g_opl_note_freq, 0xa42f0, 560 },
	{ g_player_flight_consts, 0x94380, 52 },
	{ g_player_name_ptrs, 0x97640, 32 },
	{ g_player_name_pool, 0x90e70, 84 },
	{ g_spell_slot_order, 0x97660, 24 },
	{ g_eye_offset_default, 0x93b1c, 4 },
	{ g_slope_smooth_default, 0x93f7c, 8 },
	{ g_sprite_mode_lit, 0x93f48, 6 },
	{ g_sprite_mode_fogged, 0x93f4e, 6 },
	{ g_sprite_dir_remap_13, 0x93f54, 16 },
	{ g_sprite_dir_remap_14, 0x93f64, 16 },
	{ g_sprite_model_table, 0x9649e, 1362 },
	{ g_corner_class_tuples, 0x93fc8, 592 },
	{ g_draw_type_frames, 0x94344, 37 },
};
