// NEXTDOSVAULT sound: the music chip (jotego's jtopl2, a YM3812 "OPL2": the AdLib
// and the Sound Blaster's), the games' own sound effects (samples from
// game_sys.v's queue), and what fx.v makes of them and the synth.
//
// There are two music chips.  Both are given every write, and one runs a 1/400
// faster than the other (4 hundredths of a semitone): one on the left, one on the
// right, as two players never quite agree.  The menu can leave the first alone.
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
	input             clk_mem,        // twice clk, in phase: the jack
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
	input signed [17:0] wt_rev,       // ... what of it goes to the reverb and the chorus
	input signed [17:0] wt_cho,

	input       [7:0] vol_music,      // 0 .. 255 (128 = as it comes)
	input       [7:0] vol_sfx,
	input             mono,
	input       [1:0] lp_mode,
	input             wide,           // both music chips
	input       [1:0] reverb,
	input       [1:0] chorus,
	input       [3:0] bass,           // 0 .. 8, 4 in the middle
	input       [3:0] treble,

	output     [15:0] pcm_l,
	output     [15:0] pcm_r,
	output reg        pcm_ce = 0,     // 48 kHz, for HDMI
	output            audio_l,
	output            audio_r
);

// ------------------------------------------------------------------ the OPL2
// 3.579545 MHz from 48 MHz: 4887 / 65536; one a little under it, one a little over
// (its reset lasts 300 of its clocks: its 18 operators go round one at a time,
// and each must see it, also while the menu holds everything else still)
reg [11:0] opl_rst = 12'hFFF;
always @(posedge clk) if (reset) opl_rst <= 12'hFFF; else if (opl_rst != 0) opl_rst <= opl_rst - 1'd1;

reg [15:0] fr = 0, fr2 = 0;
reg        cen = 0, cen2 = 0;
always @(posedge clk) begin
	{cen,  fr}  <= {1'b0, fr}  + 17'd4881;
	{cen2, fr2} <= {1'b0, fr2} + 17'd4893;
	if (pause && opl_rst == 0) begin cen <= 0; cen2 <= 0; end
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
wire signed [15:0] opl_snd2;
wire               opl_smp2;
jtopl2 opl_r
(
	.rst   (opl_rst != 0),
	.clk   (clk),
	.cen   (cen2),
	.din   (o_d),
	.addr  (o_a),
	.cs_n  (1'b0),
	.wr_n  (~o_wr),
	.dout  (),
	.irq_n (),
	.snd   (opl_snd2),
	.sample(opl_smp2)
);
// (the sample changes as this ends)
reg  opl_smp_q = 0, opl_smp2_q = 0;
always @(posedge clk) begin opl_smp_q <= opl_smp; opl_smp2_q <= opl_smp2; end
wire opl_new = opl_smp_q & ~opl_smp, opl_new2 = opl_smp2_q & ~opl_smp2;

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
wire signed [17:0] r_m, r_n, r_l, r_r;
resample rs
(
	.clk(clk), .go(div == 10'd0),
	.m_stb(opl_new), .m_in(opl_snd),
	.n_stb(opl_new2), .n_in(opl_snd2),
	.s_stb(tick), .s_l(n_l), .s_r(n_r), .s_ph(ph_q),
	.o_m(r_m), .o_n(r_n), .o_l(r_l), .o_r(r_r)
);

// ------------------------------------------------------------------ the mix
wire signed [19:0] x_l, x_r;         // 16.4
// (the synth's sample is ready at no fixed moment)
reg signed [17:0] w_l = 0, w_r = 0, w_e = 0, w_c = 0;
always @(posedge clk) if (go48) begin w_l <= wt_l; w_r <= wt_r; w_e <= wt_rev; w_c <= wt_cho; end
fx mix
(
	.clk(clk), .reset(reset), .go(div == 10'd200 && !pause),
	.opl_l(r_m), .opl_r(wide ? r_n : r_m), .wt_l(w_l), .wt_r(w_r), .wt_rev(w_e), .wt_cho(w_c),
	.sfx_l(r_l), .sfx_r(r_r),
	.vol_music(vol_music), .vol_sfx(vol_sfx), .mono(mono), .lp_mode(lp_mode),
	.reverb(reverb), .chorus(chorus), .bass(bass), .treble(treble),
	.out_l(x_l), .out_r(x_r)
);

// Silence is sent as exact zeros.  Between notes the music chips rest a step or
// so below zero (a real one does too).  After 100 ms within 8 steps of zero (72
// dB down) it is held there, until something louder comes.
wire       faint = (x_l[19:7] == 13'h0000 || x_l[19:7] == 13'h1FFF) && (x_r[19:7] == 13'h0000 || x_r[19:7] == 13'h1FFF);
reg [12:0] faint_n = 0;
wire       still = (faint_n == 13'd4800);
reg signed [19:0] z_l = 0, z_r = 0;
function signed [15:0] near(input signed [19:0] v);     // to 16 bits
	near = (v[19:3] == 17'h0FFFF) ? 16'sh7FFF : (v + 20'sd8) >>> 4;
endfunction
reg signed [15:0] h_l = 0, h_r = 0;
always @(posedge clk) begin
	if (!faint) faint_n <= 0;
	else if (pcm_ce && !still) faint_n <= faint_n + 1'd1;
	z_l <= (still || pause) ? 20'sd0 : x_l;
	z_r <= (still || pause) ? 20'sd0 : x_r;
	h_l <= near(z_l);
	h_r <= near(z_r);
end
assign pcm_l = h_l, pcm_r = h_r;
jack_dac dac_l (.clk(clk_mem), .din(z_l), .still(still || pause), .dout(audio_l));
jack_dac dac_r (.clk(clk_mem), .din(z_r), .still(still || pause), .dout(audio_r));

// a sample for HDMI at 48 kHz
always @(posedge clk) begin
	pcm_ce <= (div == 10'd999);
	div    <= (div == 10'd999) ? 10'd0 : div + 1'd1;
end

endmodule
