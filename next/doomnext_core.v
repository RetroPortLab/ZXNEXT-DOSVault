// NEXTDOSVAULT core: the control CPU (host_soc.v: the menu, the SD card, the
// keyboards, pads and mouse), the game's machine (game_sys.v: VexRiscv, the
// SRAM, the registers a game sees) and the sound (sound_doom.v).
//
// Clocks: clk_sys 48 MHz, clk_mem 96 MHz, in phase.
//
// core_cfg (control CPU register 0x1C):
//   [0]     run (0 holds the game CPU in reset, and silences the sound)
//   [1]     pause: the game's clocks and its sound stand still (the menu is open)
//   [2]     mono
//   [17]    Mega Drive pads (else Atari sticks)
//   [20:19] low-pass: 0 off, 1 light, 2 strong
// core_cfg2 (register 0x1D): [7:0] music volume, [15:8] effects volume
//   (128: as it comes)
//
// GPL-3.0

module doomnext_core
(
	input         clk_sys,       // 48 MHz
	input         clk_mem,       // 96 MHz, in phase
	input         reset,

	// SRAM
	output [20:0] sram_a,
	output [15:0] sram_dout,
	output [15:0] sram_dout_en,
	input  [15:0] sram_din,
	output        sram_ce_n,
	output        sram_oe_n,
	output        sram_we_n,
	output        sram_ub_n,
	output        sram_lb_n,

	// SD card
	output        sd_cs_n,
	output        sd_cs1_n,
	output        sd_sclk,
	output        sd_mosi,
	input         sd_miso,

	// PS/2
	input   [1:0] ps2_clk_in,
	input   [1:0] ps2_dat_in,
	output  [1:0] ps2_clk_low,
	output  [1:0] ps2_dat_low,

	// Next keyboard, joysticks, buttons
	output  [7:0] keyb_row_n,
	input   [6:0] keyb_col_n,
	input   [5:0] joy_pins,
	output        joy_sel,
	input   [2:0] buttons_n,
	output        uart_tx,

	// the WiFi module
	output        esp_tx,
	input         esp_rx,
	output        esp_cts_n,
	output        esp_reset,

	// the Pi Zero (accelerator header; pi_link.v)
	input  [27:0] pi_in,
	output [27:0] pi_out,
	output [27:0] pi_oe,

	// video (video_doom.v; clk_mem)
	output [13:0] fb_a,
	output  [3:0] fb_we,
	output [31:0] fb_d,
	input  [31:0] fb_q,
	output        pal_we,
	output  [7:0] pal_a,
	output [23:0] pal_d,
	input         vblank,
	output        io_osd,
	output        io_strobe,
	output [15:0] io_din,

	// audio
	output        audio_l,
	output        audio_r,
	output [15:0] pcm_l,
	output [15:0] pcm_r,
	output        pcm_ce,

	output  [7:0] misc,
	output [15:0] video_cfg
);

// ------------------------------------------------------------------ control CPU
wire [55:0] keyb_matrix;
wire  [5:0] joy_l, joy_r, ext_l, ext_r;
wire [31:0] core_cfg, core_cfg2, settings;
wire        soc_uart_tx;
wire        h_req_t, h_ack_t, h_we;
wire [19:0] h_addr;
wire  [3:0] h_be;
wire [31:0] h_d, h_q;
wire        ev_wr, ev_full, rq_t, rq_done_t;
wire [31:0] ev_d;
wire [21:0] rq_addr;
wire [15:0] shown;

reg [2:0] btn_s1 = 0, btn_s2 = 0;
always @(posedge clk_sys) begin btn_s1 <= ~buttons_n; btn_s2 <= btn_s1; end

wire soc_sd_cs_n, soc_sd_card, soc_flash;
assign sd_cs_n  = soc_sd_cs_n |  soc_sd_card | soc_flash;
assign sd_cs1_n = soc_sd_cs_n | ~soc_sd_card | soc_flash;

localparam FW_WORDS = 15360;    // 60 KB, 15 block RAMs (fw_a.hex ... fw_o.hex; 0.22: one more, for the Pi link test)
host_soc #(
	.RAM_WORDS(FW_WORDS),
	.MS_DIV   (47999),          // 48 MHz: 48000 clocks a ms
	.UART_DIV (416),            // 417 clocks a bit: 115200 baud
	.STACK    (FW_WORDS * 4)
) soc (
	.clk          (clk_sys),
	.reset        (reset),
	.io_osd       (io_osd),
	.io_strobe    (io_strobe),
	.io_din       (io_din),
	.sd_cs_n      (soc_sd_cs_n),
	.sd_card      (soc_sd_card),
	.sd_flash     (soc_flash),
	.sd_sclk      (sd_sclk),
	.sd_mosi      (sd_mosi),
	.sd_miso      (sd_miso),
	.ps2_clk_in   (ps2_clk_in),
	.ps2_dat_in   (ps2_dat_in),
	.ps2_clk_low  (ps2_clk_low),
	.ps2_dat_low  (ps2_dat_low),
	.keyb_matrix  (keyb_matrix),
	.joy_l        (joy_l),
	.joy_r        (joy_r),
	.buttons      (btn_s2),
	.joy_raw      ({ext_r[5], ext_l[5], ext_r[4:0], joy_r, ext_l[4:0], joy_l}),
	.uart_tx      (soc_uart_tx),
	.post_code    (),
	.trap         (),
	.misc         (misc),
	.video_cfg    (video_cfg),
	.core_cfg     (core_cfg),
	.core_cfg2    (core_cfg2),
	.h_req_t      (h_req_t),
	.h_ack_t      (h_ack_t),
	.h_we         (h_we),
	.h_addr       (h_addr),
	.h_be         (h_be),
	.h_d          (h_d),
	.h_q          (h_q),
	.ev_wr        (ev_wr),
	.ev_d         (ev_d),
	.ev_full      (ev_full),
	.settings     (settings),
	.rq_t         (rq_t),
	.rq_addr      (rq_addr),
	.rq_done_t    (rq_done_t),
	.shown        (shown),
	.pi_wr        (pi_wr),
	.pi_rd        (pi_rd),
	.pi_a         (pi_a),
	.pi_d         (pi_d),
	.pi_q         (pi_q)
);

// ------------------------------------------------------------------ the Pi (0.22: the link test)
wire        pi_wr, pi_rd;
wire  [2:0] pi_a;
wire [31:0] pi_d, pi_q;
wire [27:0] lk_out, lk_oe, pg_out, pg_oe;
wire        pg_own, pi_armed;
pi_link #(.UART_DIV(416)) pi
(
	.clk   (clk_sys),
	.reset (reset),
	.wr    (pi_wr),
	.rd    (pi_rd),
	.a     (pi_a),
	.d     (pi_d),
	.q     (pi_q),
	.pi_in (pi_in),
	.pi_out(lk_out),
	.pi_oe (lk_oe),
	.armed_o(pi_armed)
);
// the pins: the pager's while it has them (0.23), else the link test's
assign pi_out = pg_own ? pg_out : lk_out;
assign pi_oe  = pg_own ? pg_oe  : lk_oe;

next_keyb keyb (.clk(clk_sys), .row_n(keyb_row_n), .col_n(keyb_col_n), .matrix(keyb_matrix));

wire md_en = core_cfg[17];
wire joy_p7;
next_joystick #(.SLOT(95999), .STEP(575), .MID(508)) joy   // 2 ms, 12 us at 48 MHz
(
	.clk  (clk_sys),
	.p1(joy_pins[0]), .p2(joy_pins[1]), .p3(joy_pins[2]), .p4(joy_pins[3]), .p6(joy_pins[4]), .p9(joy_pins[5]),
	.md_en(md_en),
	.sel  (joy_sel),
	.p7   (joy_p7),
	.joy_l(joy_l),
	.joy_r(joy_r),
	.ext_l(ext_l),
	.ext_r(ext_r)
);
// (pin 7 is the pads' select line with Mega Drive pads, else the debug UART)
assign uart_tx = md_en ? joy_p7 : soc_uart_tx;

// ------------------------------------------------------------------ the game's machine
reg run = 0, pause = 0;
always @(posedge clk_sys) begin run <= core_cfg[0] & ~reset; pause <= core_cfg[1]; end

// the control CPU and the synth share a port of the SRAM's
wire        g_req_t, g_ack_t, g_we, wt_rd_t, wt_rd_ack_t;
wire [19:0] g_addr, wt_rd_addr;
wire  [3:0] g_be;
wire [31:0] g_d, g_q, wt_rd_q;
sram_share share
(
	.clk    (clk_sys),
	.a_req_t(h_req_t), .a_ack_t(h_ack_t), .a_we(h_we), .a_addr(h_addr), .a_be(h_be), .a_d(h_d), .a_q(h_q),
	.b_req_t(wt_rd_t), .b_ack_t(wt_rd_ack_t), .b_addr(wt_rd_addr), .b_q(wt_rd_q),
	.m_req_t(g_req_t), .m_ack_t(g_ack_t), .m_we(g_we), .m_addr(g_addr), .m_be(g_be), .m_d(g_d), .m_q(g_q)
);

// the wavetable synth
wire        wt_wr, go48;
wire  [7:0] wt_a;
wire [31:0] wt_d, wt_busy;
wire signed [17:0] wt_l, wt_r, wt_rev, wt_cho;
wavetable synth
(
	.clk     (clk_sys),
	.clk_mem (clk_mem),
	.reset   (~run),
	.pause   (pause),
	.go      (go48),
	.wr      (wt_wr),
	.wa      (wt_a),
	.wd      (wt_d),
	.busy    (wt_busy),
	.rd_t    (wt_rd_t),
	.rd_ack_t(wt_rd_ack_t),
	.rd_addr (wt_rd_addr),
	.rd_q    (wt_rd_q),
	.out_l   (wt_l),
	.out_r   (wt_r),
	.out_rev (wt_rev),
	.out_cho (wt_cho),
	.late    ()
);

wire        opl_wr_v, opl_wr_take, pcm_v, pcm_take;
wire [16:0] opl_wr_d;
wire  [7:0] opl_status;
wire [31:0] pcm_q;
wire [23:0] pcm_step;

game_sys game
(
	.clk         (clk_mem),
	.clk_sys     (clk_sys),
	.run         (run),
	.pause       (pause),
	.settings    (settings),
	.ev_wr       (ev_wr),
	.ev_d        (ev_d),
	.ev_full     (ev_full),
	.rq_t        (rq_t),
	.rq_addr     (rq_addr),
	.rq_done_t   (rq_done_t),
	.shown       (shown),
	.h_req_t     (g_req_t),
	.h_ack_t     (g_ack_t),
	.h_we        (g_we),
	.h_addr      (g_addr),
	.h_be        (g_be),
	.h_d         (g_d),
	.h_q         (g_q),
	.wt_wr       (wt_wr),
	.wt_a        (wt_a),
	.wt_d        (wt_d),
	.wt_busy     (wt_busy),
	.esp_tx      (esp_tx),
	.esp_rx      (esp_rx),
	.esp_cts_n   (esp_cts_n),
	.esp_reset   (esp_reset),
	.pi_armed    (pi_armed),
	.pi_in       (pi_in),
	.pg_out      (pg_out),
	.pg_oe       (pg_oe),
	.pg_own      (pg_own),
	.fb_a        (fb_a),
	.fb_we       (fb_we),
	.fb_d        (fb_d),
	.fb_q        (fb_q),
	.pal_we      (pal_we),
	.pal_a       (pal_a),
	.pal_d       (pal_d),
	.vblank      (vblank),
	.opl_wr_v    (opl_wr_v),
	.opl_wr_d    (opl_wr_d),
	.opl_wr_take (opl_wr_take),
	.opl_status  (opl_status),
	.pcm_q       (pcm_q),
	.pcm_v       (pcm_v),
	.pcm_take    (pcm_take),
	.pcm_step    (pcm_step),
	.sram_a      (sram_a),
	.sram_dout   (sram_dout),
	.sram_dout_en(sram_dout_en),
	.sram_din    (sram_din),
	.sram_ce_n   (sram_ce_n),
	.sram_oe_n   (sram_oe_n),
	.sram_we_n   (sram_we_n),
	.sram_ub_n   (sram_ub_n),
	.sram_lb_n   (sram_lb_n)
);

sound_doom sound
(
	.clk         (clk_sys),
	.clk_mem     (clk_mem),
	.reset       (~run),
	.pause       (pause),
	.opl_wr_v    (opl_wr_v),
	.opl_wr_d    (opl_wr_d),
	.opl_wr_take (opl_wr_take),
	.opl_status  (opl_status),
	.pcm_q       (pcm_q),
	.pcm_v       (pcm_v),
	.pcm_take    (pcm_take),
	.pcm_step    (pcm_step),
	.go48        (go48),
	.wt_l        (wt_l),
	.wt_r        (wt_r),
	.wt_rev      (wt_rev),
	.wt_cho      (wt_cho),
	.vol_music   (core_cfg2[7:0]),
	.vol_sfx     (core_cfg2[15:8]),
	.mono        (core_cfg[2]),
	.lp_mode     (core_cfg[20:19]),
	.wide        (core_cfg2[16]),
	.reverb      (core_cfg2[18:17]),
	.chorus      (core_cfg2[20:19]),
	.bass        (core_cfg2[24:21]),
	.treble      (core_cfg2[28:25]),
	.pcm_l       (pcm_l),
	.pcm_r       (pcm_r),
	.pcm_ce      (pcm_ce),
	.audio_l     (audio_l),
	.audio_r     (audio_r)
);

endmodule
