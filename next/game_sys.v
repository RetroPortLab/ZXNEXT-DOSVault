// NEXTDOSVAULT: the game's machine.  A VexRiscv (RV32IMF from 0.24: with a single-precision FPU; 8 KB + 8 KB two-way caches from 0.25) on
// clk_mem (96 MHz), the SRAM, and the registers a game sees.  This is the
// contract between the core and every game program (game/lib/ngame.h is its C
// side); CONTRACT goes up when it changes in a way old programs can't live
// with.
//
// The game CPU's memory map (bit 31 set: not cached)
//   0x0000_0000  the SRAM, 4 MB, cached (writes go through to the SRAM)
//   0x8000_0000  the same SRAM, not cached
//   0xA000_0000  the picture: 320 x 200 bytes, colour numbers, in block RAM
//   0xB000_0000  the palette: 256 words, 0x00RRGGBB (write only)
//   0xC000_0000  registers (32 bits each):
//     0x00 R  [31:16] "NG", [15:0] CONTRACT
//     0x04 R  milliseconds since the game started (stops while paused)
//     0x08 R  microseconds (stops while paused)
//     0x0C W  the timer's period in microseconds (0: off)
//          R  [0] the timer's interrupt is waiting;  0x10 W: taken
//     0x14 R  [31:1] pictures shown (60 a second), [0] in the vertical blank
//     0x18 R  the next input event (0: none); reading takes it
//     0x1C R  the settings word from the menu
//     0x20 W  ask the control CPU for something: the request's address
//          R  [0] the last request is still being served
//     0x24 W  an OPL register: [16:8] its number ([16]: an OPL3's second
//             bank), [7:0] the byte
//          R  [7:0] the chip's status, [8] no room for another write,
//             [9] writes still waiting
//     0x28 W  a sound sample pair, {left, right}, signed 16 bits each
//          R  [10:0] samples waiting (it holds 1023)
//     0x2C W  the sample rate: rate * 2^24 / 48000000
//     0x30 W  [10:0] the sound interrupt: when fewer samples wait than this
//     0x38 R  the synth's voices that still sound, a bit each
//     0x34 W  a picture is finished (for the frame counter in the menu)
//     0x3C    the WiFi module's serial line (next/esp_uart.v)
//   0x0100_0000  (0.23) 64 MB more, kept on the Pi (pi_pager.v), once the game
//                turns the pager on; 0x8100_0000 the same, not cached
//   0xE000_0000  (0.23) the pager's registers (pi_pager.v)
//   0xF000_0000  (0.26) the span engine's registers (span_engine.v)
//   0xD000_0000  the wavetable synth's registers: voice * 32 + field * 4 (write
//                only; next/wavetable.v lists them)
// Interrupts: the timer is the RISC-V timer interrupt; external interrupt 0
// is the sound's, 1 an input event waiting, 2 the vertical blank's start
// (taken by writing 0x14).
//
// GPL-3.0

module game_sys #(
	parameter [15:0] CONTRACT = 16'd1
)(
	input             clk,           // clk_mem, 96 MHz
	input             clk_sys,       // 48 MHz, in phase
	input             run,           // clk_sys: 0 holds the game CPU in reset
	input             pause,         // clk_sys: its time stands still

	// control CPU side (clk_sys)
	input      [31:0] settings,
	input             ev_wr,
	input      [31:0] ev_d,
	output            ev_full,
	output reg        rq_t = 0,      // a request: toggles, with its address
	output reg [21:0] rq_addr = 0,
	input             rq_done_t,
	output reg [15:0] shown = 0,     // pictures the game finished

	// the SRAM's host port (clk_sys)
	input             h_req_t,
	output            h_ack_t,
	input             h_we,
	input      [19:0] h_addr,
	input       [3:0] h_be,
	input      [31:0] h_d,
	output     [31:0] h_q,

	// the picture (video_doom.v's port, clk)
	output     [13:0] fb_a,
	output      [3:0] fb_we,
	output     [31:0] fb_d,
	input      [31:0] fb_q,
	output reg        pal_we = 0,
	output reg  [7:0] pal_a = 0,
	output reg [23:0] pal_d = 0,
	input             vblank,        // any clock

	// sound (sound_doom.v, clk_sys)
	output            opl_wr_v,      // a write waits
	output     [16:0] opl_wr_d,
	input             opl_wr_take,
	input       [7:0] opl_status,
	output     [31:0] pcm_q,
	output            pcm_v,         // a sample waits
	input             pcm_take,
	output reg [23:0] pcm_step = 24'd3854,    // 11025 Hz

	// the synth (wavetable.v)
	output reg        wt_wr = 0,
	output reg  [7:0] wt_a = 0,
	output reg [31:0] wt_d = 0,
	input      [31:0] wt_busy,

	// the WiFi module (esp_uart.v)
	output            esp_tx,
	input             esp_rx,
	output            esp_cts_n,
	output            esp_reset,

	// the Pi's header (pi_pager.v; pi_link.v has it when the pager does not)
	input             pi_armed,
	input      [27:0] pi_in,
	output     [27:0] pg_out,
	output     [27:0] pg_oe,
	output            pg_own,

	// SRAM pins
	output     [20:0] sram_a,
	output     [15:0] sram_dout,
	output     [15:0] sram_dout_en,
	input      [15:0] sram_din,
	output            sram_ce_n,
	output            sram_oe_n,
	output            sram_we_n,
	output            sram_ub_n,
	output            sram_lb_n
);

// ------------------------------------------------------------------ reset
reg [5:0] rst_c = 6'h3F;
reg       rst = 1;
always @(posedge clk) begin
	rst_c <= !run ? 6'h3F : (rst_c != 0) ? rst_c - 1'd1 : 6'd0;
	rst   <= (rst_c != 0);
end

// ------------------------------------------------------------------ the CPU
wire        i_stb, d_stb, d_we;
wire [29:0] i_adr, d_adr;
wire [31:0] d_dat;
wire  [3:0] d_sel;
wire  [2:0] d_cti;
wire        i_ack, m_ack;
wire [31:0] i_q, m_q;
reg         x_ack = 0;
reg  [31:0] x_q = 0;
reg         tm_irq = 0;
reg   [2:0] irq = 0;

wire        d_io = d_adr[29] & (d_adr[28:26] != 3'd0);    // 0x9000_0000 and up: not the SRAM
VexRiscv cpu
(
	.externalResetVector   (32'h0000_0000),
	.timerInterrupt        (tm_irq),
	.softwareInterrupt     (1'b0),
	.externalInterruptArray({29'd0, irq}),
	.iBusWishbone_CYC      (),
	.iBusWishbone_STB      (i_stb),
	.iBusWishbone_ACK      (i_ack),
	.iBusWishbone_WE       (),
	.iBusWishbone_ADR      (i_adr),
	.iBusWishbone_DAT_MISO (i_q),
	.iBusWishbone_DAT_MOSI (),
	.iBusWishbone_SEL      (),
	.iBusWishbone_ERR      (1'b0),
	.iBusWishbone_CTI      (),
	.iBusWishbone_BTE      (),
	.dBusWishbone_CYC      (),
	.dBusWishbone_STB      (d_stb),
	.dBusWishbone_ACK      (m_ack | x_ack),
	.dBusWishbone_WE       (d_we),
	.dBusWishbone_ADR      (d_adr),
	.dBusWishbone_DAT_MISO (x_ack ? x_q : m_q),
	.dBusWishbone_DAT_MOSI (d_dat),
	.dBusWishbone_SEL      (d_sel),
	.dBusWishbone_ERR      (1'b0),
	.dBusWishbone_CTI      (d_cti),
	.dBusWishbone_BTE      (),
	.clk                   (clk),
	.reset                 (rst)
);

// the data side goes through the pager (below) to the SRAM
wire        e_stb, e_we, e_take, e_rv;
wire [21:0] e_addr;
wire  [3:0] e_be;
wire [31:0] e_d;
wire [15:0] e_q;
wire        a_stb, a_burst, a_we, a_ack, a_busy;
wire [19:0] a_addr;
wire  [3:0] a_be;
wire [31:0] a_d, a_q, pg_q;

sram_arb arb
(
	.clk         (clk),
	.reset       (rst),
	.i_stb       (i_stb),
	.i_addr      (i_adr[19:0]),
	.i_ack       (i_ack),
	.i_q         (i_q),
	.d_stb       (a_stb),
	.d_burst     (a_burst),
	.d_we        (a_we),
	.d_addr      (a_addr),
	.d_be        (a_be),
	.d_d         (a_d),
	.d_ack       (a_ack),
	.d_q         (a_q),
	.d_busy_o    (a_busy),
	.h_req_t     (h_req_t),
	.h_ack_t     (h_ack_t),
	.h_we        (h_we),
	.h_addr      (h_addr),
	.h_be        (h_be),
	.h_d         (h_d),
	.h_q         (h_q),
	.e_stb       (e_stb),
	.e_we        (e_we),
	.e_addr      (e_addr),
	.e_be        (e_be),
	.e_d         (e_d),
	.e_take      (e_take),
	.e_rv        (e_rv),
	.e_q         (e_q),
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

// ------------------------------------------------------------------ picture, palette, registers
// An access takes three clocks: x_st 0 sees it (and writes), 1 lets a block
// RAM read, 2 acknowledges.
reg  [1:0] x_st = 0;
wire       sp_full;
wire       x_new   = d_stb & d_io & (x_st == 2'd0) & ~x_ack
                   & ~((d_adr[29:26] == 4'hF) & d_we & sp_full);   // (the span queue is full, or the triangle unit works: wait)
wire       sel_fb  = (d_adr[29:26] == 4'hA);
wire       sel_pal = (d_adr[29:26] == 4'hB);
wire       sel_reg = (d_adr[29:26] == 4'hC);
wire       sel_wt  = (d_adr[29:26] == 4'hD);
wire       sel_pg  = (d_adr[29:26] == 4'hE);
wire       sel_sp  = (d_adr[29:26] == 4'hF);
wire [3:0] ra      = d_adr[3:0];
wire       rwr     = x_new & sel_reg & d_we;
wire       rrd     = x_new & sel_reg & ~d_we;

assign fb_a  = d_adr[13:0];
assign fb_d  = d_dat;
assign fb_we = (x_new & sel_fb & d_we) ? d_sel : 4'd0;

// ---- the pager: between the data side and the SRAM
pi_pager pager
(
	.clk    (clk),
	.rst    (rst),
	.armed  (pi_armed),
	.r_wr   (x_new & (d_adr[29:26] == 4'hE) & d_we),
	.r_a    (d_adr[2:0]),
	.r_d    (d_dat),
	.r_q    (pg_q),
	.c_stb  (d_stb & ~d_io),
	.c_burst(d_cti != 3'd0),
	.c_we   (d_we),
	.c_adr  (d_adr),
	.c_be   (d_sel),
	.c_d    (d_dat),
	.c_ack  (m_ack),
	.c_q    (m_q),
	.a_stb  (a_stb),
	.a_burst(a_burst),
	.a_we   (a_we),
	.a_addr (a_addr),
	.a_be   (a_be),
	.a_d    (a_d),
	.a_ack  (a_ack),
	.a_q    (a_q),
	.a_busy (a_busy),
	.pi_in  (pi_in),
	.pi_out (pg_out),
	.pi_oe  (pg_oe),
	.own    (pg_own)
);

// ---- the span engine (0.26)
wire [31:0] sp_q;
wire        sp_busy;
span_engine span
(
	.clk    (clk),
	.rst    (rst),
	.c_wr   (x_new & sel_sp & d_we),
	.c_ra   (d_adr[5:0]),
	.c_wd   (d_dat),
	.status (sp_q),
	.c_full (sp_full),
	.busy   (sp_busy),
	.e_stb  (e_stb),
	.e_we   (e_we),
	.e_addr (e_addr),
	.e_be   (e_be),
	.e_d    (e_d),
	.e_take (e_take),
	.e_rv   (e_rv),
	.e_q    (e_q)
);

// ---- time
reg  [6:0] us_div = 0;
reg  [9:0] ms_div = 0;
reg [31:0] us = 0, ms = 0;
reg [31:0] tm_per = 0, tm_cnt = 0;
reg        us_ce = 0;
always @(posedge clk) begin
	us_ce <= 0;
	if (!pause) begin
		if (us_div == 7'd95) begin us_div <= 0; us_ce <= 1; end
		else us_div <= us_div + 1'd1;
	end
	if (us_ce) begin
		us <= us + 1'd1;
		if (ms_div == 10'd999) begin ms_div <= 0; ms <= ms + 1'd1; end
		else ms_div <= ms_div + 1'd1;
		if (tm_per != 0) begin
			if (tm_cnt == 0) begin tm_cnt <= tm_per - 1'd1; tm_irq <= 1; end
			else tm_cnt <= tm_cnt - 1'd1;
		end
	end
	if (rwr && ra == 4'h3) begin tm_per <= d_dat; tm_cnt <= d_dat - 1'd1; tm_irq <= 0; end
	if (rwr && ra == 4'h4) tm_irq <= 0;
	if (rst) begin us <= 0; ms <= 0; ms_div <= 0; tm_per <= 0; tm_irq <= 0; end
end

// ---- the vertical blank
(* ASYNC_REG = "TRUE" *) reg [1:0] vb_s = 0;
reg        vb_q = 0, vb_irq = 0;
reg [30:0] frames = 0;
always @(posedge clk) begin
	vb_s <= {vb_s[0], vblank};
	vb_q <= vb_s[1];
	if (vb_s[1] && !vb_q) begin frames <= frames + 1'd1; vb_irq <= 1; end
	if (rwr && ra == 4'h5) vb_irq <= 0;
	if (rst) begin frames <= 0; vb_irq <= 0; end
end

// ---- input events: 64 of them, written on clk_sys
(* ram_style = "distributed" *) reg [31:0] ev [0:63];
reg  [5:0] ev_wp = 0, ev_rp = 0;
always @(posedge clk_sys) begin
	if (!run) ev_wp <= 0;
	else if (ev_wr && !ev_full) begin ev[ev_wp] <= ev_d; ev_wp <= ev_wp + 1'd1; end
end
wire [5:0] ev_n = ev_wp - ev_rp;
assign ev_full = (ev_n == 6'd63);
wire       ev_v = (ev_n != 0);
reg [31:0] ev_q = 0;
always @(posedge clk) begin
	ev_q <= ev_v ? ev[ev_rp] : 32'd0;
	if (rrd && ra == 4'h6 && ev_v) ev_rp <= ev_rp + 1'd1;
	if (rst) ev_rp <= 0;
end

// ---- OPL writes: 128 of them, taken on clk_sys
(* ram_style = "distributed" *) reg [16:0] of [0:127];
reg  [6:0] of_wp = 0, of_rp = 0;
wire [6:0] of_n    = of_wp - of_rp;
wire       of_full = (of_n >= 7'd126);
always @(posedge clk) begin
	if (rwr && ra == 4'h9 && of_n != 7'd127) begin of[of_wp] <= d_dat[16:0]; of_wp <= of_wp + 1'd1; end
	if (rst) of_wp <= 0;
end
always @(posedge clk_sys) begin
	if (opl_wr_take && opl_wr_v) of_rp <= of_rp + 1'd1;
	if (!run) of_rp <= 0;
end
assign opl_wr_v = (of_n != 0);
assign opl_wr_d = of[of_rp];

// ---- sound samples: one block RAM, taken on clk_sys
(* ram_style = "block" *) reg [31:0] pf [0:1023];
reg  [9:0] pf_wp = 0, pf_rp = 0;
wire [9:0] pf_n = pf_wp - pf_rp;
reg  [9:0] pf_low = 0;
reg [31:0] pf_q = 0;
always @(posedge clk) begin
	if (rwr && ra == 4'hA && pf_n != 10'd1023) begin pf[pf_wp] <= d_dat; pf_wp <= pf_wp + 1'd1; end
	if (rwr && ra == 4'hB) pcm_step <= d_dat[23:0];
	if (rwr && ra == 4'hC) pf_low <= d_dat[9:0];
	if (rst) begin pf_wp <= 0; pf_low <= 0; pcm_step <= 24'd3854; end
end
always @(posedge clk_sys) begin
	pf_q <= pf[pf_rp];
	if (pcm_take && pcm_v) pf_rp <= pf_rp + 1'd1;
	if (!run) pf_rp <= 0;
end
assign pcm_v = (pf_n != 0);
assign pcm_q = pf_q;

// ---- requests to the control CPU
reg done_s = 0;
always @(posedge clk) begin
	done_s <= rq_done_t;
	if (rwr && ra == 4'h8) begin rq_addr <= d_dat[21:0]; rq_t <= ~rq_t; end
	if (rst) rq_t <= done_s;             // (an old game's request is forgotten)
	if (rwr && ra == 4'hD) shown <= shown + 1'd1;
end
wire rq_busy = (rq_t != done_s);

always @(posedge clk) irq <= {vb_irq, ev_v, pf_n < pf_low};

// ---- the WiFi module
wire [31:0] esp_q;
esp_uart esp
(
	.clk    (clk),
	.clk_sys(clk_sys),
	.rst    (rst),
	.run    (run),
	.wr     (rwr && ra == 4'hF),
	.rd     (rrd && ra == 4'hF),
	.d      (d_dat),
	.q      (esp_q),
	.tx     (esp_tx),
	.rx     (esp_rx),
	.cts_n  (esp_cts_n),
	.reset  (esp_reset)
);

// ---- reading
reg [31:0] rq = 0;
always @(posedge clk) case (ra)
	4'h0: rq <= {16'h4E47, CONTRACT};
	4'h1: rq <= ms;
	4'h2: rq <= us;
	4'h3: rq <= {31'd0, tm_irq};
	4'h5: rq <= {frames, vb_q};
	4'h6: rq <= ev_q;
	4'h7: rq <= settings;
	4'h8: rq <= {31'd0, rq_busy};
	4'h9: rq <= {22'd0, of_n != 0, of_full, opl_status};
	4'hA: rq <= {22'd0, pf_n};
	4'hE: rq <= wt_busy;
	4'hF: if (rrd) rq <= esp_q;          // (as it was when the read took the byte)
	default: rq <= 32'd0;
endcase

always @(posedge clk) begin
	x_ack  <= 0;
	wt_wr  <= x_new & sel_wt & d_we;
	wt_a   <= d_adr[7:0];
	wt_d   <= d_dat;
	pal_we <= x_new & sel_pal & d_we;
	pal_a  <= d_adr[7:0];
	pal_d  <= d_dat[23:0];
	case (x_st)
		2'd0: if (x_new) x_st <= 2'd1;
		2'd1: x_st <= 2'd2;
		2'd2: begin
			x_q   <= sel_fb ? fb_q : sel_pg ? pg_q : sel_sp ? sp_q : rq;
			x_ack <= 1;
			x_st  <= 2'd0;
		end
		default: x_st <= 2'd0;
	endcase
	if (rst) begin x_st <= 0; x_ack <= 0; end
end

endmodule
