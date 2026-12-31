// Where the table program keeps things: from hints/PD.EXE.hints of pinball-dreams-native (MIT, see LICENSE).
namespace V {
constexpr u16 ballX = 0x9761;
constexpr u16 ballY = 0x9764;
constexpr u16 ballDX = 0x9769;
constexpr u16 ballDY = 0x976B;
constexpr u16 stepX = 0x977E;
constexpr u16 stepY = 0x977F;
constexpr u16 dirX = 0x9780;
constexpr u16 dirY = 0x9781;
constexpr u16 stepsLeft = 0x9782;
constexpr u16 walk = 0x9783;
constexpr u16 flippersOff = 0x8AC0;
constexpr u16 keyState = 0x96BC;
constexpr u16 keyLeft = 0x9A9A;
constexpr u16 keyRight = 0x9A9C;
constexpr u16 leftFlipper = 0x973A;
constexpr u16 rightFlipper = 0x9742;
constexpr u16 previousGameRecord = 0x3078;
constexpr u16 unusedScoreMessage = 0x661F;
constexpr u16 unusedScoreText = 0x78D4;
constexpr u16 layerColor = 0x975F;
constexpr u16 lampSprites = 0x8D88;
constexpr u16 flippersPath = 0x00A7;
constexpr u16 workStart = 0x8475;
constexpr u16 flippersSeg = 0x9A90;
constexpr u16 stateTable = 0x8188;
constexpr u16 keyboardVector = 0x82AA;
constexpr u16 scorePath = 0x80BC;
constexpr u16 scoreDefaults = 0x82FD;
constexpr u16 optionsPath = 0x845E;
constexpr u16 tablePaths = 0x8095;
constexpr u16 tableExtensions = 0x80D3;
constexpr u16 tableBuffer = 0x9A94;
constexpr u16 writeSize = 0x96E3;
constexpr u16 fadeDirection = 0x844E;
constexpr u16 fadeDelay = 0x844F;
constexpr u16 soundVolume = 0x8450;
constexpr u16 musicEnabled = 0x9A97;
constexpr u16 spriteTickFlag = 0x7CE6;
constexpr u16 soundTick = 0x83AE;
constexpr u16 paletteMode = 0x9A98;
constexpr u16 leftDrawn = 0x973F;
constexpr u16 rightDrawn = 0x9747;
constexpr u16 gravityX = 0x974A;
constexpr u16 gravityY = 0x974C;
constexpr u16 spin = 0x9734;
constexpr u16 effectRequest = 0x8454;
constexpr u16 flipperPressed = 0x8ABE;
constexpr u16 divCount = 0x9784;
constexpr u16 cellKind = 0x9776;
constexpr u16 surfaceAngle = 0x9777;
constexpr u16 lastHitKind = 0x9736;
constexpr u16 surfaceParams = 0x81BA;
constexpr u16 bounceParam = 0x971D;
constexpr u16 leftPivot = 0x8200;
constexpr u16 rightPivot = 0x8204;
constexpr u16 kickerA = 0x8208;
constexpr u16 kickerB = 0x8213;
constexpr u16 tilted = 0x89BE;
constexpr u16 kickerHit = 0x972F;
constexpr u16 hitRecord = 0x9732;
constexpr u16 hitAward = 0x9730;
constexpr u16 hitX = 0x9785;
constexpr u16 hitY = 0x9787;
constexpr u16 pushX = 0x9727;
constexpr u16 pushY = 0x9729;
constexpr u16 biasY = 0x972B;
constexpr u16 kickBoost = 0x972D;
constexpr u16 rotCos = 0x9772;
constexpr u16 rotSin = 0x9778;
constexpr u16 along = 0x977C;
constexpr u16 sineTable = 0x822A;
constexpr u16 probeY = 0x9774;
constexpr u16 flipperShapes = 0x96F5;
constexpr u16 cellArm = 0x974E;
constexpr u16 mirrorWidth = 0x975D;
constexpr u16 ballHeld = 0x8A98;
constexpr u16 leftFrame = 0x973E;
constexpr u16 rightFrame = 0x9746;
constexpr u16 hitHandlers = 0x81AA;
constexpr u16 gameState = 0x8A8A;
constexpr u16 ballSprite = 0x8D3C;
constexpr u16 screenX = 0x7D02;
constexpr u16 screenY = 0x7D04;
constexpr u16 spriteFlags = 0x7D00;
constexpr u16 ballLost = 0x8ABF;
constexpr u16 playerBit = 0x6520;
constexpr u16 musicRequest = 0x8455;
constexpr u16 holdInterval = 0x8A90;
constexpr u16 holdCountdown = 0x8A92;
constexpr u16 holdRecord = 0x8A94;
constexpr u16 holdSteps = 0x8A96;
constexpr u16 playerRecord = 0x651E;
constexpr u16 panelTimer = 0x658A;
constexpr u16 holeReleasing = 0x8A8F;
constexpr u16 holeBusy = 0x8A8C;
constexpr u16 currentMessage = 0x8CED;
constexpr u16 queueStart = 0x8C53;
constexpr u16 queueEnd = 0x65A1;
constexpr u16 eventList = 0x9754;
constexpr u16 lockHoles = 0x84BA;
constexpr u16 locksArmed = 0x8A8E;
constexpr u16 lockChanged = 0x8A8D;
constexpr u16 multiballInterval = 0x8A9F;
constexpr u16 timedModes = 0x84BE;
constexpr u16 laneGroups = 0x84AE;
constexpr u16 tickCounter = 0x96F3;
constexpr u16 bankDelay = 0x8AB7;
constexpr u16 bankNext = 0x8AB5;
constexpr u16 groupFlashTimer = 0x8A81;
constexpr u16 groupFlash = 0x8A83;
constexpr u16 lightGroups = 0x84AC;
constexpr u16 attractLights = 0x89B8;
constexpr u16 drainStack = 0x65A7;
constexpr u16 drainChains = 0x84B2;
constexpr u16 ladderGroups = 0x84B4;
constexpr u16 tableNumber = 0x971A;
constexpr u16 playerNumber = 0x651C;
constexpr u16 activeMode = 0x8AB9;
constexpr u16 modeScript = 0x8ACC;
constexpr u16 triggerQueue = 0x8AD3;
constexpr u16 messagePrio = 0x8ABB;
constexpr u16 holdMode = 0x84CA;
constexpr u16 holdPool = 0x656D;
constexpr u16 holdStep = 0x6575;
constexpr u16 holdMessage = 0x84CC;
constexpr u16 idleMessages = 0x8494;
constexpr u16 idlePtr = 0x8AC1;
constexpr u16 playerText = 0x666D;
constexpr u16 ballText = 0x8496;
constexpr u16 ballsLeft = 0x971B;
constexpr u16 shownScore = 0x655D;
constexpr u16 bonusText = 0x849A;
constexpr u16 bonusMultiplier = 0x8A9C;
constexpr u16 counterText = 0x6DBF;
constexpr u16 holdStart = 0x6565;
constexpr u16 triggerUnused = 0x8CC6;
constexpr u16 triggerValue = 0x8CCE;
constexpr u16 triggerPlayer = 0x8CDA;
constexpr u16 loopMode = 0x84C2;
constexpr u16 loopAwardMode = 0x84C4;
constexpr u16 countModeB = 0x84C6;
constexpr u16 loopsForAward = 0x844C;
constexpr u16 extraBallLight = 0x84B0;
constexpr u16 extraBalls = 0x8A99;
constexpr u16 jackpot = 0x654D;
constexpr u16 jackpotStart = 0x6555;
constexpr u16 doubleScratch = 0x8C95;
constexpr u16 bonusHeld = 0x8A9A;
constexpr u16 progressMessages = 0x84C8;
constexpr u16 jackpotStep = 0x6545;
constexpr u16 rouletteRunning = 0x6627;
constexpr u16 roulettePos = 0x6628;
constexpr u16 rouletteDelay = 0x662A;
constexpr u16 rouletteSpeed = 0x662C;
constexpr u16 rouletteText = 0x6B95;
constexpr u16 rouletteList = 0x84DE;
constexpr u16 rouletteRandom = 0x84E0;
constexpr u16 modeDone = 0x89B7;
constexpr u16 modeBusy = 0x6581;
constexpr u16 hole2 = 0x9789;
constexpr u16 hole3 = 0x978B;
constexpr u16 lampOnPalette = 0x89C5;
constexpr u16 lampOffPalette = 0x89C3;
constexpr u16 lampPalette = 0x89C7;
constexpr u16 textColumn = 0x8CEC;
constexpr u16 msgIdle = 0x8AC7;
constexpr u16 msgBlinkReload = 0x8AC8;
constexpr u16 msgBlinkCount = 0x8AC9;
constexpr u16 msgBlinkPhase = 0x8ACA;
constexpr u16 msgBlinkTimes = 0x8ACB;
constexpr u16 msgScroll = 0x8ACD;
constexpr u16 msgTime = 0x8ACF;
constexpr u16 msgFade = 0x8CB5;
constexpr u16 msgFadeSrc = 0x8CB6;
constexpr u16 msgFadeMore = 0x8CD2;
constexpr u16 msgChars = 0x8CD6;
constexpr u16 blankText = 0x669F;
constexpr u16 fadeText = 0x658C;
constexpr u16 tallyScore = 0x8AAD;
constexpr u16 tallyMessage = 0x84DA;
constexpr u16 tallyTimer = 0x8AA1;
constexpr u16 tallyDigit = 0x8AA3;
constexpr u16 tallyUnit = 0x8AA5;
constexpr u16 tallyUnitStart = 0x6582;
constexpr u16 tallyUnitPtr = 0x8CBE;
constexpr u16 tallyScorePtr = 0x8CC2;
constexpr u16 tallyNibble = 0x8CD2;
constexpr u16 modesPerBall = 0x84BC;
constexpr u16 triggersPerBall = 0x84C0;
constexpr u16 tiltWindow = 0x9737;
constexpr u16 nudgeCount = 0x9738;
constexpr u16 nudgePhase = 0x9771;
constexpr u16 keyNudge = 0x9A9E;
constexpr u16 keyPlunger = 0x9AA0;
constexpr u16 plungerSprite = 0x8D62;
constexpr u16 plungerPull = 0x9767;
constexpr u16 nudgeKeyHeld = 0x9739;
constexpr u16 startXHi = 0x8CE3;
constexpr u16 startYHi = 0x8CE7;
constexpr u16 plungerDraw = 0x7D60;
constexpr u16 scrollPos = 0x96EB;
constexpr u16 scrollPosHi = 0x96ED;
constexpr u16 scrollSpeed = 0x96EF;
constexpr u16 scrollSpeedHi = 0x96F1;
constexpr u16 screenMode = 0x9AA2;
constexpr u16 screenStart = 0x96E5;
constexpr u16 startX = 0x8CE1;
constexpr u16 startY = 0x8CE5;
constexpr u16 difficulty = 0x9A99;
constexpr u16 ballFlag9E = 0x8A9E;
constexpr u16 ballFlag9B = 0x8A9B;
constexpr u16 table1Start = 0x0E20;
constexpr u16 table3Start = 0x29D0;
constexpr u16 table3Mode = 0x2DCC;
constexpr u16 paletteColors = 0x89C1;
constexpr u16 ballsPerGame = 0x653B;
constexpr u16 ballsPlayed = 0x971C;
constexpr u16 musicAll = 0x8453;
constexpr u16 tablePaletteOffset = 0x8CEA;
constexpr u16 videoCallback = 0x845A;
constexpr u16 tableStartWord = 0x845C;
constexpr u16 tiltText = 0x66B4;
constexpr u16 lastPlayer = 0x651D;
constexpr u16 countLeft = 0x6537;
constexpr u16 countStep = 0x6539;
constexpr u16 countPoints = 0x653D;
constexpr u16 finalText = 0x668B;
constexpr u16 multiplierText = 0x6694;
constexpr u16 heldText = 0x6B80;
constexpr u16 savedScore = 0x89AD;
constexpr u16 lostMessage = 0x84D6;
constexpr u16 countMessage = 0x84DC;
constexpr u16 countWidth = 0x89B5;
constexpr u16 gameRunning = 0x8459;
constexpr u16 playerRecords = 0x6521;
constexpr u16 ballTextServe = 0x6658;
constexpr u16 playerUpText = 0x6676;
constexpr u16 serveMessage = 0x84D4;
constexpr u16 serveBlink = 0x8CDE;
constexpr u16 serveBlinkTimer = 0x8CDF;
constexpr u16 plungerExitX = 0x89BF;
constexpr u16 attractMessages = 0x849C;
constexpr u16 attractTour = 0x849E;
constexpr u16 options = 0x9A96;
constexpr u16 quitRequest = 0x8CE0;
constexpr u16 attractTourOn = 0x89B9;
constexpr u16 tourPause = 0x89BA;
constexpr u16 tourScrollY = 0x89BB;
constexpr u16 attractScrollDown = 0x89BD;
constexpr u16 attractMessagePtr = 0x8AC3;
constexpr u16 attractTourPtr = 0x8AC5;
constexpr u16 attractLightList = 0x657D;
constexpr u16 playerRecordsData = 0x84E2;
constexpr u16 randomSeedA = 0x9718;
constexpr u16 randomSeedB = 0x9719;
constexpr u16 table3GameRecord = 0x30A6;
constexpr u16 newHighScore = 0x89AC;
constexpr u16 gameOverLast = 0x8A89;
constexpr u16 gameOverRounds = 0x8A85;
constexpr u16 gameOverPlayer = 0x8A87;
constexpr u16 gameOverMessage = 0x84D8;
constexpr u16 hiscoreDigit = 0x66D6;
constexpr u16 hiscoreTable = 0x83B0;
constexpr u16 hiscoreText = 0x6735;
constexpr u16 spriteFrames = 0x7D80;
constexpr u16 spriteFrameCopyA = 0x7D22;
constexpr u16 spriteFrameCopyB = 0x7D42;
constexpr u16 soundDriverActive = 0x83AD;
constexpr u16 entryScore = 0x89A2;
constexpr u16 entryInitials = 0x89A8;
constexpr u16 entryLetter = 0x89AB;
constexpr u16 letterSet = 0x8285;
constexpr u16 entryText = 0x66C9;
constexpr u16 pauseText = 0x662E;
constexpr u16 quitText = 0x6643;
constexpr u16 randomLights = 0x84B6;
constexpr u16 randomAward = 0x84B8;
constexpr u16 randomFlash = 0x8A9D;
constexpr u16 pendingEvent = 0x974F;
constexpr u16 detailLayer = 0x7D01;
constexpr u16 flipperDescriptor = 0x821E;
constexpr u16 layerLo = 0x8222;
constexpr u16 layerHi = 0x8226;
constexpr u16 scoreTexts[] = {0x8498, 0x84CE, 0x84D0, 0x84D2};
constexpr u16 rects[] = {0x6533, 0x6535, 0x6531};
constexpr u16 rectsLo[] = {0x84A4, 0x84A8, 0x84A0};
constexpr u16 rectsHi[] = {0x84A6, 0x84AA, 0x84A2};
constexpr u16 fileHandle = 0x96E1;
}
enum : u16 {
	N_start = 0x0000,
	N_main_loop = 0x0089,
	N_state_load_table = 0x009F,
	N_state_attract = 0x00EB,
	N_attract_keys = 0x021C,
	N_confirm_quit = 0x02A6,
	N_attract_step = 0x02D7,
	N_tour_scroll = 0x039A,
	N_attract_scroll = 0x03D8,
	N_state_ball_held = 0x041F,
	N_state_serve_ball = 0x04E6,
	N_serve_panel_text = 0x05BE,
	N_state_play = 0x0653,
	N_load_table_files = 0x0691,
	N_table_setup = 0x0710,
	N_table_setup_0 = 0x0788,
	N_table_setup_1 = 0x08EC,
	N_table_setup_2 = 0x0A50,
	N_table_setup_3 = 0x0BBA,
	N_init_layer_sprites = 0x0D0C,
	N_new_game = 0x0D35,
	N_clear_record_scores = 0x0DF0,
	N_init_table_lamps = 0x0E2C,
	N_hiscore_texts = 0x0E69,
	N_fatal_error_exit = 0x0FA3,
	N_print_string_at = 0x0FBF,
	N_set_text_cursor = 0x0FD0,
	N_get_text_cursor = 0x0FE1,
	N_prepare_ball = 0x0FF2,
	N_init_playfield = 0x108F,
	N_ball_frame = 0x1164,
	N_check_tilt = 0x1233,
	N_state_tilt = 0x12CD,
	N_state_pause = 0x1338,
	N_plunger_update = 0x1387,
	N_scroll_follow_ball = 0x141B,
	N_scroll_update = 0x1467,
	N_show_scroll = 0x14BB,
	N_rules_update = 0x14F9,
	N_split_table2m_planes = 0x159E,
	N_set_screen_start = 0x15DD,
	N_state_ball_lost = 0x15F4,
	N_serve_next_ball = 0x17C0,
	N_next_player_or_game_over = 0x17CA,
	N_state_game_over = 0x1883,
	N_check_high_scores = 0x19CA,
	N_flipper_sprites = 0x19F9,
	N_state_reload = 0x1A2D,
	N_exit_program = 0x1A34,
	N_index_flipper_shapes = 0x1A45,
	N_build_collision_index = 0x1A68,
	N_scan_collision_run = 0x1A8D,
	N_flipper_sweep = 0x1AA4,
	N_flipper_frame_hit = 0x1AC3,
	N_collision_lookup = 0x1B8F,
	N_ball_probe = 0x1BF4,
	N_special_cell = 0x1DB3,
	N_table_layer_event = 0x1E02,
	N_cos_lookup = 0x1E72,
	N_sin_lookup = 0x1E74,
	N_hit_dispatch = 0x1E92,
	N_ball_step_deltas = 0x1EB8,
	N_ball_substep = 0x1F02,
	N_ball_bounce = 0x20C9,
	N_mul_by_fixed24 = 0x22A6,
	N_umul16 = 0x22E3,
	N_smul16 = 0x22F4,
	N_add24 = 0x2314,
	N_sub24 = 0x2335,
	N_clamp_speed = 0x2341,
	N_udiv16 = 0x2364,
	N_sdiv16 = 0x239F,
	N_bounce_params = 0x23AF,
	N_left_flipper_push = 0x2422,
	N_right_flipper_push = 0x2448,
	N_flippers_and_gravity = 0x2471,
	N_flipper_update = 0x24CE,
	N_bounce_and_restep = 0x2532,
	N_enter_high_score = 0x2549,
	N_insert_high_score = 0x2576,
	N_compare_score = 0x2658,
	N_enter_initials = 0x267D,
	N_save_hiscores = 0x275E,
	N_load_hiscores = 0x277E,
	N_save_file = 0x27AC,
	N_clear_target_lights = 0x27E5,
	N_clear_target_lights_of = 0x27F4,
	N_reset_ball_state = 0x2830,
	N_reset_locks = 0x2901,
	N_light_groups_clear_forced = 0x2921,
	N_light_groups_clear_all = 0x294E,
	N_reset_modes_for_ball = 0x2972,
	N_reset_triggers_for_ball = 0x29A1,
	N_reset_modes_for_game = 0x29D2,
	N_reset_triggers_for_game = 0x29FD,
	N_reset_players = 0x2A28,
	N_reset_lamp_palette = 0x2A6D,
	N_install_keyboard_handler = 0x2AC0,
	N_restore_keyboard_handler = 0x2AE5,
	N_keyboard_interrupt_handler = 0x2AFB,
	N_clear_keyboard_state = 0x2B58,
	N_wait_for_key = 0x2B73,
	N_clear_hit_state = 0x2B8E,
	N_clear_shown_lights = 0x2BB3,
	N_light_update = 0x2BC3,
	N_attract_lights_step = 0x2BD2,
	N_mode_timers = 0x2BD9,
	N_clear_mode_timers = 0x2C11,
	N_hold_award = 0x2C27,
	N_panel_messages = 0x2C84,
	N_play_idle_message = 0x2D0B,
	N_play_message = 0x2D13,
	N_show_text = 0x2E75,
	N_show_total_score = 0x2EC4,
	N_show_tally_score = 0x2ED5,
	N_show_player_score = 0x2EE3,
	N_end_of_ball_bonus = 0x2F3C,
	N_find_target_hit = 0x3030,
	N_find_slingshot_hit = 0x30EB,
	N_find_bumper_hit = 0x30F3,
	N_find_zone_hit = 0x30F9,
	N_light_linked = 0x313F,
	N_light_target = 0x315A,
	N_award_hit_score = 0x3192,
	N_run_cell_event = 0x31E4,
	N_light_random = 0x3308,
	N_random_light_flash = 0x3334,
	N_mode_queue_update = 0x3385,
	N_count_mode_progress = 0x34C7,
	N_light_animate = 0x352C,
	N_light_refresh = 0x358E,
	N_light_refresh_attract = 0x3625,
	N_light_drain = 0x3678,
	N_blink_next_light = 0x3722,
	N_check_target_banks = 0x3766,
	N_check_light_groups = 0x37A9,
	N_target_bank_reset = 0x3805,
	N_light_group_flash = 0x3831,
	N_rotate_lane_lights = 0x3880,
	N_target_timers = 0x38BB,
	N_hole_release = 0x38EB,
	N_update_score_panel = 0x3938,
	N_fire_award_trigger = 0x3A0E,
	N_fire_trigger = 0x3A25,
	N_mode_step_and_light = 0x3BD3,
	N_award_extra_ball = 0x3C40,
	N_mode_routine_none = 0x3C4D,
	N_mode_routine_none_2 = 0x3C4E,
	N_mode_routine_none_3 = 0x3C4F,
	N_mode_routine_none_4 = 0x3C50,
	N_collect_lock_jackpot = 0x3C51,
	N_set_bonus_multiplier_2 = 0x3CD8,
	N_set_bonus_multiplier_3 = 0x3CDE,
	N_set_bonus_multiplier_4 = 0x3CE4,
	N_set_bonus_multiplier_5 = 0x3CEA,
	N_set_bonus_multiplier_6 = 0x3CF0,
	N_set_bonus_multiplier_7 = 0x3CF6,
	N_set_bonus_multiplier_8 = 0x3CFC,
	N_set_bonus_multiplier_9 = 0x3D02,
	N_set_bonus_multiplier_10 = 0x3D08,
	N_add_hold_pool = 0x3D0E,
	N_add_matching_score = 0x3D1C,
	N_mode_routine_none_6 = 0x3D78,
	N_mode_routine_none_5 = 0x3D79,
	N_switch_game_record = 0x3D7A,
	N_double_score = 0x3D93,
	N_double_bonus = 0x3DAE,
	N_hold_bonus = 0x3DCB,
	N_show_progress_message = 0x3DD1,
	N_collect_jackpot = 0x3DEC,
	N_raise_jackpot = 0x3E23,
	N_spin_roulette = 0x3E47,
	N_tally_bonus = 0x3F29,
	N_tally_step = 0x3F99,
	N_arm_lock_lights = 0x410C,
	N_check_hole_capture = 0x413F,
	N_check_hole_capture_2 = 0x4162,
	N_check_hole_capture_3 = 0x418B,
	N_lamp_on_color = 0x41B8,
	N_copy_palette_entry = 0x41E9,
	N_flush_palette = 0x421A,
	N_add_record_score = 0x423C,
	N_bcd_add = 0x4258,
	N_bcd_sub = 0x429F,
	N_add_count_points = 0x42E3,
	N_table_ball_start = 0x4328,
	N_table_game_start = 0x4365,
	N_sprite_rects = 0x4390,
	N_set_sprite_frame = 0x47CF,
	N_build_flipper_sprites = 0x4816,
	N_blit_masked_sprite = 0x4863,
	N_set_video_mode_13h = 0x4968,
	N_fill_palette = 0x49B1,
	N_set_crtc_line_compare = 0x49C7,
	N_clear_video_memory = 0x4A10,
	N_set_vga_plane = 0x4A30,
	N_wait_frames = 0x4A47,
	N_wait_vsync = 0x4A55,
	N_set_vga_write_mode_0 = 0x4A82,
	N_set_vga_write_mode_1 = 0x4A8E,
	N_draw_char = 0x4AA0,
	N_video_display_off = 0x4B21,
	N_video_display_on = 0x4B2D,
	N_set_palette = 0x4B39,
	N_prepare_lamp_palette = 0x4BE3,
	N_idle_video_callback = 0x4BE4,
	N_check_environment = 0x4BE5,
	N_compute_environment_checksum = 0x4C26,
	N_state_unused_0C = 0x4C91,
	N_parse_command_line_digit = 0x4CEE,
	N_dos_alloc_memory = 0x4D1B,
	N_dos_free_memory = 0x4D28,
	N_dos_resize_memory = 0x4D33,
	N_load_options = 0x4D9F,
	N_load_lamp_palette = 0x4DEF,
	N_load_file = 0x4E23,
	N_set_video_mode_320x200 = 0x4E57,
	N_set_video_mode_320x240 = 0x4E7D,
	N_set_video_mode_320x400 = 0x4EC1,
	N_state_quit = 0x4F39,
	N_sound_driver_install = 0x4F50,
	N_sound_driver_exec = 0x509B,
	N_sound_driver_init = 0x510C,
	N_sound_driver_unload = 0x51A7,
	N_sound_driver_callback = 0x51C7,
	N_sound_timer_callback = 0x5201,
	N_sound_driver_set_volume = 0x52F8,
	N_sound_driver_play_module = 0x5315,
	N_sound_driver_fade_volume = 0x533E,
	N_sound_driver_play_track = 0x53BE,
	N_sound_driver_play_music = 0x5410,
	N_sound_driver_play_sample = 0x54AD,
};
// the steps of the tables' setups: table (4: all), 0 word / 1 SI / 2 call, place, value
constexpr u16 setup[][4] = {
	{0, 0, 0x844C, 0x0009}, {0, 0, 0x8CEA, 0x1EA8}, {0, 0, 0x89C3, 0x1F68}, {0, 0, 0x89C5, 0x201F}, {0, 2, N_prepare_lamp_palette, 0},
	{0, 0, 0x89C1, 0x003D}, {0, 2, N_load_lamp_palette, 0}, {0, 0, 0x8CED, 0x0000}, {0, 0, 0x89B5, 0x000B}, {0, 0, 0x9754, 0x46C4},
	{0, 0, 0x8494, 0x46DE}, {0, 0, 0x849C, 0x46F0}, {0, 0, 0x849E, 0x4700}, {0, 0, 0x84A0, 0x4738}, {0, 0, 0x84A2, 0x4760},
	{0, 0, 0x84A4, 0x476A}, {0, 0, 0x84A6, 0x477E}, {0, 0, 0x84A8, 0x4788}, {0, 0, 0x84AA, 0x479C}, {0, 0, 0x84AC, 0x47A6},
	{0, 0, 0x84AE, 0x47D0}, {0, 0, 0x84B0, 0x3B28}, {0, 0, 0x84B2, 0x47D4}, {0, 0, 0x84B4, 0x47D8}, {0, 0, 0x84B6, 0x47DE},
	{0, 0, 0x84B8, 0x47E8}, {0, 0, 0x84BA, 0x47EA}, {0, 0, 0x84BC, 0x47F6}, {0, 0, 0x84BE, 0x4844}, {0, 0, 0x84C0, 0x4846},
	{0, 0, 0x84CA, 0x1694}, {0, 0, 0x84CC, 0x7247}, {0, 0, 0x84CE, 0x6A99}, {0, 0, 0x84D0, 0x6A99}, {0, 0, 0x8496, 0x6D80},
	{0, 0, 0x8498, 0x6D95}, {0, 0, 0x849A, 0x6DAA}, {0, 0, 0x84C2, 0x022C}, {0, 0, 0x84C4, 0x0178}, {0, 0, 0x84C6, 0x03A6},
	{0, 0, 0x84C8, 0x0A18}, {0, 0, 0x84DE, 0x0E50}, {0, 0, 0x84E0, 0x0E7A}, {0, 0, 0x84D4, 0x6F53}, {0, 0, 0x84D6, 0x6F68},
	{0, 0, 0x84D8, 0x6F7D}, {0, 0, 0x84DA, 0x6F92}, {0, 0, 0x84DC, 0x6FA7}, {0, 0, 0x89BF, 0x00F5}, {0, 0, 0x8CE3, 0x0026},
	{0, 0, 0x8CE1, 0xC000}, {0, 0, 0x8CE7, 0x003B}, {0, 0, 0x8CE5, 0x0000}, {0, 1, 0x8CF0, 0}, {0, 0, 0x8CF4, 0x000A},
	{0, 1, 0x8D16, 0}, {0, 0, 0x8D1A, 0x0013}, {0, 0, 0x7D80, 0x7D82}, {0, 0, 0x975D, 0x0121}, {0, 0, 0x975F, 0x004C},
	{0, 1, 0x822E, 0}, {0, 2, N_init_layer_sprites, 0}, {1, 0, 0x844C, 0x0004}, {1, 0, 0x8CEA, 0x20D6}, {1, 0, 0x89C3, 0x2196},
	{1, 0, 0x89C5, 0x2220}, {1, 2, N_prepare_lamp_palette, 0}, {1, 0, 0x89C1, 0x002E}, {1, 2, N_load_lamp_palette, 0}, {1, 0, 0x8CED, 0x0000},
	{1, 0, 0x89B5, 0x0014}, {1, 0, 0x9754, 0x4852}, {1, 0, 0x8494, 0x4874}, {1, 0, 0x849C, 0x46F0}, {1, 0, 0x849E, 0x4700},
	{1, 0, 0x84A0, 0x48E0}, {1, 0, 0x84A2, 0x48F4}, {1, 0, 0x84A4, 0x489A}, {1, 0, 0x84A6, 0x48B8}, {1, 0, 0x84A8, 0x48C2},
	{1, 0, 0x84AA, 0x48D6}, {1, 0, 0x84AC, 0x48FE}, {1, 0, 0x84AE, 0x4918}, {1, 0, 0x84B0, 0x3E56}, {1, 0, 0x84B2, 0x491C},
	{1, 0, 0x84B4, 0x491E}, {1, 0, 0x84B6, 0x4926}, {1, 0, 0x84B8, 0x4924}, {1, 0, 0x84BA, 0x492E}, {1, 0, 0x84BC, 0x4940},
	{1, 0, 0x84BE, 0x49B2}, {1, 0, 0x84C0, 0x49B8}, {1, 0, 0x84CA, 0x1694}, {1, 0, 0x84CC, 0x7247}, {1, 0, 0x84CE, 0x7175},
	{1, 0, 0x84D0, 0x7175}, {1, 0, 0x8496, 0x725C}, {1, 0, 0x8498, 0x7271}, {1, 0, 0x849A, 0x7286}, {1, 0, 0x84D4, 0x7436},
	{1, 0, 0x84D6, 0x744B}, {1, 0, 0x84D8, 0x7460}, {1, 0, 0x84DA, 0x7475}, {1, 0, 0x84DC, 0x748A}, {1, 0, 0x84C2, 0x0EFA},
	{1, 0, 0x84C4, 0x0E26}, {1, 0, 0x84C6, 0x1062}, {1, 0, 0x84C8, 0x1840}, {1, 0, 0x84DE, 0x0E50}, {1, 0, 0x84E0, 0x0E7A},
	{1, 0, 0x89BF, 0x0113}, {1, 0, 0x8CE3, 0x0026}, {1, 0, 0x8CE1, 0xC000}, {1, 0, 0x8CE7, 0x003B}, {1, 0, 0x8CE5, 0x0000},
	{1, 1, 0x8CF0, 0}, {1, 0, 0x8CF4, 0x000A}, {1, 1, 0x8D16, 0}, {1, 0, 0x8D1A, 0x0014}, {1, 0, 0x7D80, 0x7DE6},
	{1, 0, 0x975D, 0x0129}, {1, 0, 0x975F, 0x004F}, {1, 1, 0x8250, 0}, {1, 2, N_init_layer_sprites, 0}, {2, 0, 0x844C, 0x0001},
	{2, 0, 0x8CEA, 0x22AA}, {2, 0, 0x89C3, 0x236A}, {2, 0, 0x89C5, 0x2403}, {2, 2, N_prepare_lamp_palette, 0}, {2, 0, 0x89C1, 0x0033},
	{2, 2, N_load_lamp_palette, 0}, {2, 0, 0x8CED, 0x0000}, {2, 0, 0x89B5, 0x000A}, {2, 0, 0x9754, 0x49CA}, {2, 0, 0x8494, 0x49EA},
	{2, 0, 0x849C, 0x49FA}, {2, 0, 0x849E, 0x4700}, {2, 0, 0x84A0, 0x4A50}, {2, 0, 0x84A2, 0x4A6E}, {2, 0, 0x84A4, 0x4A0A},
	{2, 0, 0x84A6, 0x4A28}, {2, 0, 0x84A8, 0x4A32}, {2, 0, 0x84AA, 0x4A46}, {2, 0, 0x84AC, 0x4A78}, {2, 0, 0x84AE, 0x4A9C},
	{2, 0, 0x84B0, 0x4186}, {2, 0, 0x84B2, 0x47D4}, {2, 0, 0x84B4, 0x4AA2}, {2, 0, 0x84B6, 0x47DE}, {2, 0, 0x84B8, 0x47E8},
	{2, 0, 0x84BA, 0x4AAE}, {2, 0, 0x84BC, 0x4ABA}, {2, 0, 0x84BE, 0x4B0A}, {2, 0, 0x84C0, 0x4B0E}, {2, 0, 0x84CA, 0x236A},
	{2, 0, 0x84CC, 0x76EB}, {2, 0, 0x84CE, 0x7643}, {2, 0, 0x84D0, 0x7643}, {2, 0, 0x84D2, 0x7658}, {2, 0, 0x8496, 0x7754},
	{2, 0, 0x8498, 0x7769}, {2, 0, 0x849A, 0x777E}, {2, 0, 0x84C2, 0x1CF2}, {2, 0, 0x84C4, 0x1C68}, {2, 0, 0x84C6, 0x1EEC},
	{2, 0, 0x84C8, 0x259A}, {2, 0, 0x84DE, 0x1C6C}, {2, 0, 0x84E0, 0x1C72}, {2, 0, 0x84D4, 0x78BF}, {2, 0, 0x84D6, 0x78E9},
	{2, 0, 0x84D8, 0x78D4}, {2, 0, 0x84DA, 0x78FE}, {2, 0, 0x84DC, 0x7913}, {2, 0, 0x89BF, 0x0118}, {2, 0, 0x8CE3, 0x0026},
	{2, 0, 0x8CE1, 0xC000}, {2, 0, 0x8CE7, 0x003B}, {2, 0, 0x8CE5, 0x0000}, {2, 1, 0x8CF0, 0}, {2, 0, 0x8CF4, 0x000A},
	{2, 1, 0x8D16, 0}, {2, 0, 0x8D1A, 0x0014}, {2, 0, 0x7D80, 0x7DE6}, {2, 0, 0x975D, 0x0128}, {2, 0, 0x975F, 0x004E},
	{2, 1, 0x8250, 0}, {2, 2, N_init_layer_sprites, 0}, {3, 0, 0x844C, 0x0001}, {3, 0, 0x8CEA, 0x249C}, {3, 0, 0x89C3, 0x255C},
	{3, 0, 0x89C5, 0x2616}, {3, 2, N_prepare_lamp_palette, 0}, {3, 0, 0x89C1, 0x003E}, {3, 2, N_load_lamp_palette, 0}, {3, 0, 0x8CED, 0x0000},
	{3, 0, 0x89B5, 0x000A}, {3, 0, 0x9754, 0x4B1C}, {3, 0, 0x8494, 0x4B3A}, {3, 0, 0x849C, 0x4B4A}, {3, 0, 0x849E, 0x4B5A},
	{3, 0, 0x84A0, 0x4BA6}, {3, 0, 0x84A2, 0x4BC4}, {3, 0, 0x84A4, 0x4B60}, {3, 0, 0x84A6, 0x4B7E}, {3, 0, 0x84A8, 0x4B88},
	{3, 0, 0x84AA, 0x4B9C}, {3, 0, 0x84AC, 0x4BCE}, {3, 0, 0x84AE, 0x4BFE}, {3, 0, 0x84B0, 0x45F0}, {3, 0, 0x84B2, 0x4C02},
	{3, 0, 0x84B4, 0x4C04}, {3, 0, 0x84B6, 0x47DE}, {3, 0, 0x84B8, 0x47E8}, {3, 0, 0x84BA, 0x4C0E}, {3, 0, 0x84BC, 0x4C20},
	{3, 0, 0x84BE, 0x4C84}, {3, 0, 0x84C0, 0x4C94}, {3, 0, 0x84CA, 0x3272}, {3, 0, 0x84CC, 0x7B35}, {3, 0, 0x84CE, 0x7A8D},
	{3, 0, 0x84D0, 0x7A8D}, {3, 0, 0x84D2, 0x7AA2}, {3, 0, 0x8496, 0x7B74}, {3, 0, 0x8498, 0x7B89}, {3, 0, 0x849A, 0x7B9E},
	{3, 0, 0x84D4, 0x7C7D}, {3, 0, 0x84D6, 0x7CA7}, {3, 0, 0x84D8, 0x7C92}, {3, 0, 0x84DA, 0x7CBC}, {3, 0, 0x84DC, 0x7CD1},
	{3, 0, 0x84DE, 0x2A08}, {3, 0, 0x84E0, 0x2A3E}, {3, 0, 0x89BF, 0x0109}, {3, 0, 0x8CE3, 0x0026}, {3, 0, 0x8CE1, 0xC000},
	{3, 0, 0x8CE7, 0x003B}, {3, 0, 0x8CE5, 0x0000}, {3, 1, 0x8CF0, 0}, {3, 0, 0x8CF4, 0x000A}, {3, 1, 0x8D16, 0},
	{3, 0, 0x8D1A, 0x0014}, {3, 0, 0x7D80, 0x7DE6}, {3, 0, 0x975D, 0x0129}, {3, 0, 0x975F, 0x004F}, {3, 1, 0x8250, 0},
	{3, 2, N_init_layer_sprites, 0}, {4, 1, 0x8CF0, 0}, {4, 0, 0x8CF0, 0x0081}, {4, 1, 0x8D16, 0}, {4, 0, 0x8D16, 0x0081},
	{4, 1, 0x8D3C, 0}, {4, 0, 0x8D3C, 0x0001}, {4, 1, 0x8D62, 0}, {4, 0, 0x8D62, 0x0001}, {4, 0, 0x8D64, 0x0000},
	{4, 0, 0x8D66, 0x0026}, {4, 0, 0x8D68, 0x2000}, {4, 0, 0x8D6A, 0x003D},
};
