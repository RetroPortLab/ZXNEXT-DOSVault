// NEXTDOSVAULT sound: the music chip (jotego's jtopl2, a YM3812 "OPL2": the AdLib
// and the Sound Blaster's), the games' own sound effects (samples from
// game_sys.v's queue), the two volumes of the menu, and the mix.
// All on clk_sys (48 MHz).
//
// A game writes OPL registers as fast as it likes: they wait in game_sys.v's
// queue and go to the chip one every 26 us, the time a real one needs.  Writes
// to an OPL3's second register bank ([16]) are dropped: jtopl has no OPL3.
//
// GPL-3.0

module sound_doom
(
	input             clk,
	input             reset,          // also while no game runs
	input             pause,          // the sound stands still, silent

	input             opl_wr_v,
	input      [16:0] opl_wr_d,
	output reg        opl_wr_take = 0,
	output      [7:0] opl_status,

	input      [31:0] pcm_q,
	input             pcm_v,
	output reg        pcm_take = 0,
	input      [23:0] pcm_step,

	output            go48,           // 48 kHz: the synth works out its next sample
	input signed [17:0] wt_l,         // the wavetable synth (wavetable.v), as loud as the music
	input signed [17:0] wt_r,

	input       [7:0] vol_music,      // 0 .. 255 (128 = as it comes)
	input       [7:0] vol_sfx,
	input             mono,
	input       [1:0] lp_mode,

	output     [15:0] pcm_l,
	output     [15:0] pcm_r,
	output reg        pcm_ce = 0,     // 48 kHz, for HDMI
	output            audio_l,
	output            audio_r
);

// ------------------------------------------------------------------ the OPL2
// 3.579545 MHz from 48 MHz: 4887 / 65536
// (its reset lasts 300 of its clocks: its 18 operators go round one at a time,
// and each must see it, also while the menu holds everything else still)
reg [11:0] opl_rst = 12'hFFF;
always @(posedge clk) if (reset) opl_rst <= 12'hFFF; else if (opl_rst != 0) opl_rst <= opl_rst - 1'd1;

reg [15:0] fr = 0;
reg        cen = 0;
always @(posedge clk) begin
	{cen, fr} <= {1'b0, fr} + 17'd4887;
	if (pause && opl_rst == 0) cen <= 0;
end

// (a value needs up to 88 of the chip's clocks, 1180 of ours, to reach its
// operator, and the next write, its number's too, stops it: until v0.4 1000
// clocks were left, and about one volume in eight was lost)
reg [10:0] w_t = 0;                  // 26 us = 1250 clocks
reg  [7:0] o_d = 0;
reg        o_a = 0, o_wr = 0;
always @(posedge clk) begin
	opl_wr_take <= 0;
	o_wr <= 0;
	if (w_t != 0) begin
		w_t <= w_t - 1'd1;
		if (w_t == 11'd1250) begin o_a <= 0; o_d <= opl_wr_d[15:8]; o_wr <= 1; end
		if (w_t == 11'd1240) begin o_a <= 1; o_d <= opl_wr_d[7:0];  o_wr <= 1; end
		if (w_t == 11'd900)  opl_wr_take <= 1;
	end
	else if (opl_wr_v && !pause && opl_rst == 0) begin
		if (opl_wr_d[16]) begin opl_wr_take <= 1; w_t <= 11'd4; end
		else w_t <= 11'd1250;
	end
	if (reset) begin w_t <= 0; opl_wr_take <= 0; end
end


wire signed [15:0] opl_snd;
wire               opl_smp;
jtopl2 opl
(
	.rst   (opl_rst != 0),
	.clk   (clk),
	.cen   (cen),
	.din   (o_d),
	.addr  (o_a),
	.cs_n  (1'b0),
	.wr_n  (~o_wr),
	.dout  (opl_status),
	.irq_n (),
	.snd   (opl_snd),
	.sample(opl_smp)
);
// (its sample changes as this ends)
reg  opl_smp_q = 0;
always @(posedge clk) opl_smp_q <= opl_smp;
wire opl_new = opl_smp_q & ~opl_smp;

// ------------------------------------------------------------------ the samples
reg [23:0] ph = 0;
reg signed [15:0] s_l = 0, s_r = 0;
reg        tick = 0;
reg  [7:0] ph_q = 0;                 // (in step with the sample's arrival in resample.v)
// nothing waits: down to silence without a click
wire signed [15:0] n_l = pcm_v ? $signed(pcm_q[31:16]) : s_l - (s_l >>> 4);
wire signed [15:0] n_r = pcm_v ? $signed(pcm_q[15:0])  : s_r - (s_r >>> 4);
always @(posedge clk) begin
	pcm_take <= 0;
	if (!pause) {tick, ph} <= {1'b0, ph} + {1'b0, pcm_step}; else tick <= 0;
	ph_q <= ph[23:16];
	if (tick) begin {s_l, s_r} <= {n_l, n_r}; pcm_take <= pcm_v; end
	if (reset) begin s_l <= 0; s_r <= 0; pcm_take <= 0; end
end

// ------------------------------------------------------------------ both at 48 kHz
reg  [9:0] div = 0;
assign go48 = (div == 10'd0);
wire signed [17:0] r_m, r_l, r_r;
resample rs
(
	.clk(clk), .go(div == 10'd0),
	.m_stb(opl_new), .m_in(opl_snd),
	.s_stb(tick), .s_l(n_l), .s_r(n_r), .s_ph(ph_q),
	.o_m(r_m), .o_l(r_l), .o_r(r_r)
);

// ------------------------------------------------------------------ the mix
wire signed [18:0] wt_m = (wt_l + wt_r) >>> 1;
reg signed [18:0] a_l = 0, a_r = 0;       // both musics
reg signed [27:0] m_l = 0, m_r = 0;
reg signed [26:0] e_l = 0, e_r = 0, mo = 0;
reg signed [28:0] x_l = 0, x_r = 0;
reg signed [15:0] y_l = 0, y_r = 0;
function signed [15:0] sat(input signed [28:0] v);     // v / 128, held within 16 bits
	sat = (v[28:22] == 7'h00 || v[28:22] == 7'h7F) ? v[22:7] : v[28] ? 16'sh8000 : 16'sh7FFF;
endfunction
always @(posedge clk) begin
	a_l <= r_m + (mono ? wt_m : wt_l);
	a_r <= r_m + (mono ? wt_m : wt_r);
	m_l <= a_l * $signed({1'b0, vol_music});
	m_r <= a_r * $signed({1'b0, vol_music});
	e_l <= r_l * $signed({1'b0, vol_sfx});
	e_r <= r_r * $signed({1'b0, vol_sfx});
	mo  <= ($signed(e_l) + $signed(e_r)) >>> 1;
	x_l <= m_l + (mono ? mo : e_l);
	x_r <= m_r + (mono ? mo : e_r);
	y_l <= pause ? 16'sd0 : sat(x_l);
	y_r <= pause ? 16'sd0 : sat(x_r);
end

// Silence is sent as exact zeros.  Between notes the music chip rests a step or
// so below zero (a real one does too), and the jack's converter makes a faint
// hiss and whine of that, though not of zero.  After 50 ms within 32 steps of
// zero (60 dB down) it is held there, until something louder comes.
wire       faint = (y_l[15:5] == 11'h000 || y_l[15:5] == 11'h7FF) && (y_r[15:5] == 11'h000 || y_r[15:5] == 11'h7FF);
reg [11:0] faint_n = 0;
wire       still = (faint_n == 12'd2400);
reg signed [15:0] z_l = 0, z_r = 0;
always @(posedge clk) begin
	if (!faint) faint_n <= 0;
	else if (pcm_ce && !still) faint_n <= faint_n + 1'd1;
	z_l <= still ? 16'sd0 : y_l;
	z_r <= still ? 16'sd0 : y_r;
end

lowpass1 lp_l (.clk(clk), .mode(lp_mode), .x(z_l), .y(pcm_l));
lowpass1 lp_r (.clk(clk), .mode(lp_mode), .x(z_r), .y(pcm_r));
sigma_delta2 dac_l (.clk(clk), .din(pcm_l), .dout(audio_l));
sigma_delta2 dac_r (.clk(clk), .din(pcm_r), .dout(audio_r));

// a sample for HDMI at 48 kHz
always @(posedge clk) begin
	pcm_ce <= (div == 10'd999);
	div    <= (div == 10'd999) ? 10'd0 : div + 1'd1;
end

endmodule
