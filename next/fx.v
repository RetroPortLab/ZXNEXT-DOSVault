// NEXTDOSVAULT: the mix of the music chips, the wavetable synth and the games'
// samples, with a chorus, a reverb, tone controls and a limiter.
//
// A small signal processor: one multiplier and a sum, 64 registers of 25 bits
// (19.6), a delay memory (the reverb's 8192 samples at 24 kHz, the chorus's 1024
// at 48 kHz) and a program (next/fx.hex, made by tools/fx_rom.py, which says what
// an instruction is).  It runs once for each sample at 48 kHz, half of the
// program for the even ones and half for the odd: 227 of the 1000 clocks.
//
// GPL-3.0

module fx
(
	input                    clk,
	input                    reset,       // the memories are emptied
	input                    go,
	// 48 kHz, 16 bits (and room to add)
	input      signed [17:0] opl_l, opl_r, wt_l, wt_r, wt_rev, wt_cho, sfx_l, sfx_r,
	// the settings
	input              [7:0] vol_music,   // 128: as it comes
	input              [7:0] vol_sfx,
	input                    mono,
	input              [1:0] lp_mode,     // 0 off, 1 13.3 kHz, 2 6.7 kHz
	input              [1:0] reverb,      // 0 off, 3 the most
	input              [1:0] chorus,
	input              [3:0] bass,        // 0 .. 8: -8 .. +8 dB
	input              [3:0] treble,
	output reg signed [19:0] out_l = 0,   // 16.4
	output reg signed [19:0] out_r = 0
);

// ------------------------------------------------------------------ the settings as factors, 1.0 = 2^16
function signed [17:0] shelf(input [3:0] n);          // 10^(dB/20) - 1
	case (n)
		4'd0: shelf = -18'sd39446;
		4'd1: shelf = -18'sd32690;
		4'd2: shelf = -18'sd24185;
		4'd3: shelf = -18'sd13479;
		4'd5: shelf = 18'sd16970;
		4'd6: shelf = 18'sd38331;
		4'd7: shelf = 18'sd65226;
		4'd8: shelf = 18'sd99082;
		default: shelf = 0;
	endcase
endfunction
reg  [15:0] lfo = 0;                      // the chorus's slow wave: 0.73 Hz
wire [14:0] slope = lfo[15] ? ~lfo[14:0] : lfo[14:0];
wire  [6:0] w_a = slope[14:8], w_b = ~slope[14:8];
reg  [16:0] gain = 17'd65536;             // the limiter's
reg  [53:0] ir = 0;
reg signed [17:0] par;
always @* case (ir[3:0])
	4'd0:  par = {1'b0, vol_music, 9'd0};
	4'd1:  par = {1'b0, vol_sfx, 9'd0};
	4'd2:  par = mono ? 18'sd65536 : 18'sd131071;     // (twice as loud: 6 dB; the limiter holds the rest)
	4'd3:  par = mono ? 18'sd65536 : 18'sd0;
	4'd4:  par = reverb == 2'd3 ? 18'sd63600 : reverb == 2'd2 ? 18'sd58400 : 18'sd52400;
	4'd5:  par = reverb == 2'd3 ? 18'sd45900 : reverb == 2'd2 ? 18'sd29500 : reverb == 2'd1 ? 18'sd16400 : 18'sd0;
	4'd6:  par = chorus == 2'd3 ? 18'sd65536 : chorus == 2'd2 ? 18'sd45900 : chorus == 2'd1 ? 18'sd26200 : 18'sd0;
	4'd7:  par = shelf(bass);
	4'd8:  par = shelf(treble);
	4'd9:  par = lp_mode == 2'd0 ? 18'sd65536 : lp_mode[0] ? 18'sd54050 : 18'sd38270;
	4'd10: par = {1'b0, gain};
	4'd11: par = {2'd0, slope[7:0], 8'd0};              // between two places of the chorus
	4'd12: par = 18'sd65536 - {2'd0, slope[7:0], 8'd0};
	4'd13: par = {2'd0, ~slope[7:0], 8'd0};
	4'd14: par = 18'sd65536 - {2'd0, ~slope[7:0], 8'd0};
	default: par = 0;
endcase

// ------------------------------------------------------------------ the program
(* rom_style = "block" *) reg [53:0] rom [0:511];
initial $readmemh("fx.hex", rom);
reg  [7:0] pc = 0;
reg        odd = 0, run = 0, v0 = 0, v1 = 0, v2 = 0, v3 = 0;
reg [12:0] p_r = 0;                       // where the newest samples go: one place down each time
reg  [9:0] p_c = 0;
always @(posedge clk) begin
	ir <= rom[{odd, pc}];
	v0 <= run;
	if (go && !reset) begin
		run <= 1; pc <= 0; odd <= ~odd;
		p_c <= p_c - 1'd1;
		if (odd) p_r <= p_r - 1'd1;       // (the even half comes next)
		lfo <= lfo + 1'd1;
	end
	else if (run) begin
		pc <= pc + 1'd1;
		if (pc == 8'd255) run <= 0;
	end
	if (reset) begin run <= 0; pc <= pc + 1'd1; end
end

// ------------------------------------------------------------------ the memories
reg [13:0] wipe = 0;
always @(posedge clk) wipe <= wipe + 1'd1;
(* ram_style = "distributed" *) reg signed [24:0] r [0:63];
(* ram_style = "block" *) reg signed [17:0] d_r [0:8191];
(* ram_style = "block" *) reg signed [17:0] d_c [0:1023];
integer i;
initial begin
	for (i = 0; i < 64; i = i + 1) r[i] = 0;
	for (i = 0; i < 8192; i = i + 1) d_r[i] = 0;
	for (i = 0; i < 1024; i = i + 1) d_c[i] = 0;
end
wire  [6:0] wave = ir[50] ? w_a : ir[51] ? w_b : 7'd0;
reg  [13:0] ma = 0, wa2 = 0, wa3 = 0;
reg signed [17:0] m_r = 0, m_c = 0;
reg         sel = 0;
wire signed [24:0] m = {{3{(sel ? m_c[17] : m_r[17])}}, sel ? m_c : m_r, 4'd0};

reg signed [24:0] in;
always @* case (ir[21:19])
	3'd0: in = {opl_l[17], opl_l, 6'd0};
	3'd1: in = {opl_r[17], opl_r, 6'd0};
	3'd2: in = {wt_l[17], wt_l, 6'd0};
	3'd3: in = {wt_r[17], wt_r, 6'd0};
	3'd4: in = {wt_rev[17], wt_rev, 6'd0};
	3'd5: in = {wt_cho[17], wt_cho, 6'd0};
	3'd6: in = {sfx_l[17], sfx_l, 6'd0};
	default: in = {sfx_r[17], sfx_r, 6'd0};
endcase

// ------------------------------------------------------------------ the sums
reg signed [24:0] a = 0;
reg signed [17:0] c = 0;
reg signed [42:0] p = 0;
reg signed [45:0] acc = 0;
reg         [9:0] k1 = 0, k2 = 0, k3 = 0;             // {right, left, memory, register, its number}
reg               s1 = 0, s2 = 0;
wire signed [45:0] rnd = acc + 46'sd32768;
wire signed [29:0] q = rnd[45:16];
wire signed [24:0] y = (q[29:24] == 6'h00 || q[29:24] == 6'h3F) ? q[24:0] : q[29] ? 25'sh1000000 : 25'sh0FFFFFF;
// to the memory in 16.2, towards zero: so that a reverb ends in silence
wire signed [24:0] y0 = y + (y[24] ? 25'sd15 : 25'sd0);
wire signed [17:0] yd = (y0[24:21] == 4'h0 || y0[24:21] == 4'hF) ? y0[21:4] : y0[24] ? 18'sh20000 : 18'sh1FFFF;
wire signed [24:0] yo = y + 25'sd2;
wire signed [19:0] ys = (yo[24:21] == 4'h0 || yo[24:21] == 4'hF) ? yo[21:2] : yo[24] ? 20'sh80000 : 20'sh7FFFF;
wire               w3 = v3 & k3[6], m3 = v3 & k3[7];
always @(posedge clk) begin
	ma  <= ir[49] ? {4'h8, p_c + ir[45:36] + {3'd0, wave}} : {1'b0, p_r + ir[48:36]};
	m_r <= d_r[ma[12:0]];
	m_c <= d_c[ma[9:0]];
	sel <= ma[13];
	a   <= ir[26] ? in : ir[25] ? m : r[ir[24:19]];
	c   <= ir[18] ? par : ir[17:0];
	v1  <= v0; s1 <= ir[27]; k1 <= {ir[53], ir[52], ir[35], ir[28], ir[34:29]};
	p   <= a * c;
	v2  <= v1; s2 <= s1; k2 <= k1; wa2 <= ma;
	if (v2) acc <= s2 ? p : acc + p;
	v3  <= v2; k3 <= k2; wa3 <= wa2;
	if (reset) begin v1 <= 0; v2 <= 0; v3 <= 0; end
end
always @(posedge clk) if (reset || w3) r[reset ? wipe[5:0] : k3[5:0]] <= reset ? 25'sd0 : y;
always @(posedge clk) if (reset || (m3 && !wa3[13])) d_r[reset ? wipe[12:0] : wa3[12:0]] <= reset ? 18'sd0 : yd;
always @(posedge clk) if (reset || (m3 && wa3[13]))  d_c[reset ? wipe[9:0] : wa3[9:0]]  <= reset ? 18'sd0 : yd;

// ------------------------------------------------------------------ out, and the limiter: what would
// go over the top turns the whole down at once, and up again in half a second
wire signed [24:0] ya = y[24] ? -y : y;
wire        over = (ya[24:6] > 19'd31000);
reg  signed [19:0] o_l = 0;
always @(posedge clk) begin
	if (v3 && k3[8]) o_l <= ys;
	if (v3 && k3[9]) begin out_l <= o_l; out_r <= ys; end
	if (v3 && (k3[8] || k3[9]) && over) gain <= gain - gain[16:5];
	else if (go && gain != 17'd65536) gain <= gain + 1'd1;
	if (reset) begin gain <= 17'd65536; out_l <= 0; out_r <= 0; end
end

endmodule


// The jack.  Each output pin makes 768,000 pulses a second of 1 to 125 clocks (at
// 96 MHz), each in the middle of its time, and what is lost by rounding to those goes back in three times over,
// which moves it far above what can be heard.  Every pulse has one rise and one
// fall.  The one-bit converter there was until v0.15 had as many as the sound
// made, and as a pin rises and falls at different speeds, that was a hiss: in
// simulation, with 2% of a clock between the two, 54 to 62 dB under the loudest.
// This one: 100 dB, whatever the difference.
module jack_dac
(
	input                    clk,         // 96 MHz
	input      signed [19:0] din,         // 16.4; changes 48,000 times a second
	input                    still,       // silence: nothing is left to go back in
	output reg               dout = 0
);
// a straight line from each sample to the next: 16 pulses a sample
reg  [6:0] n = 0;
reg  [3:0] k = 0;
reg signed [19:0] d0 = 0, from = 0, to = 0;
reg signed [24:0] at = 0;                             // 16.9 (from x 16 ...)
wire signed [20:0] step = to - from;
// (the loudest moves each edge by 27 of the 31 clocks there are)
reg signed [22:0] e1 = 0, e2 = 0, e3 = 0;
reg signed  [7:0] w = 0;
reg         [5:0] half = 6'd31;
reg         [6:0] up = 7'd31, down = 7'd94;
wire signed [23:0] x1 = at >>> 4;
reg signed [23:0] x7 = 0;                             // 16.4 x 6.75 (a clock each side: 2^17)
reg signed [23:0] ed = 0, e33 = 0;
reg signed [23:0] vr = 0;
wire signed [23:0] vq = vr + 24'sd65536;
always @(posedge clk) begin
	n <= (n == 7'd124) ? 7'd0 : n + 1'd1;
	dout <= (n >= up) && (n < down);
	d0 <= din;
	if (n == 7'd10) begin
		k <= k + 1'd1;
		if (k == 4'd15) begin from <= to; to <= d0; at <= {to[19], to, 4'd0}; end
		else at <= at + step;
	end
	x7  <= (x1 * 27) >>> 2;
	ed  <= e1 - e2;
	e33 <= (ed <<< 1) + ed;
	if (n == 7'd59) vr <= x7 + e33;
	if (n == 7'd60) vr <= vr + e3;
	if (n == 7'd61) begin
		w  <= {vq[23], vq[23:17]};
		e1 <= still ? 23'sd0 : vr - $signed({vq[23:17], 17'd0}); e2 <= still ? 23'sd0 : e1; e3 <= still ? 23'sd0 : e2;
	end
	if (n == 7'd62) half <= (w > 8'sd31) ? 6'd62 : (w < -8'sd31) ? 6'd0 : 6'd31 + w[5:0];
	if (n == 7'd124) begin up <= 7'd62 - half; down <= 7'd63 + half; end
end
endmodule
