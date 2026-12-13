// NEXTDOSVAULT: a wavetable synth, for General MIDI music: 32 voices at 48 kHz,
// each a recording in the SRAM played at any pitch.  The game CPU finds the
// notes, the envelopes and the volumes (game/port/gm_synth.c) and writes them
// here; this plays them.
//
// Registers, written by the game CPU on clk_mem: wa = {voice [4:0], field [2:0]}
//   0  [21:0] the recording's byte address in the SRAM, [31:30] its form:
//      0: 16 bits signed (an even address); else packed (game/port/pack.h), in
//      words of 1: 4 samples of 6 bits, 2: 5 of 5, 3: 6 of 4
//   1  [18:0] the step: recording samples an output sample, 3.16 bits
//   2  [19:0] the last sample played: its number, or {word [16:0], its place in
//      the word [2:0]} in a packed one
//   3  [19:0] where its loop begins, so too (at a word's start); [31] it has one
//   4  [31:16] volume left, [15:0] right (65535: as recorded); the volume
//      moves there smoothly, in about 1.5 ms, but a note begins at it
//   5  [0] the voice is on, [1] begin the note
//   6  [15:0] the low-pass filter: how much of the way it goes at each output
//      sample, in 1/65536 (two such steps, 12 dB an octave); 0: no filter
//      [17:16] how much goes to the reverb, [19:18] to the chorus (fx.v):
//      none, 1/8, 1/4, 1/2
//   7  a packed recording's two samples before its loop, as they were decoded:
//      [15:0] the last, [31:16] the one before
// busy: a voice is on and hasn't come to its recording's end.
//
// For each output sample the voices are worked out in turn.  A voice keeps its
// last four samples, and the SRAM word the next ones come from, so it reads
// the SRAM once every two to six samples.  The four go through a
// 4-tap filter (next/wavetable.hex, tools/wavetable_rom.py).
//
// GPL-3.0

module wavetable
(
	input             clk,           // 48 MHz
	input             clk_mem,       // 96 MHz, in phase
	input             reset,         // no game runs: every voice off
	input             pause,
	input             go,            // work out the next sample (48 kHz)

	input             wr,            // clk_mem
	input       [7:0] wa,
	input      [31:0] wd,
	output reg [31:0] busy = 0,

	output reg        rd_t = 0,      // an SRAM word: toggles, and its acknowledge follows
	input             rd_ack_t,
	output reg [19:0] rd_addr = 0,
	input      [31:0] rd_q,

	output reg signed [17:0] out_l = 0,
	output reg signed [17:0] out_r = 0,
	output reg signed [17:0] out_rev = 0,   // for the reverb and the chorus
	output reg signed [17:0] out_cho = 0,
	output reg        late = 0       // (for tests: the sample before wasn't finished)
);

// ------------------------------------------------------------------ the registers
(* ram_style = "distributed" *) reg [23:0] r_base [0:31];
(* ram_style = "distributed" *) reg [18:0] r_step [0:31];
(* ram_style = "distributed" *) reg [19:0] r_end  [0:31];
(* ram_style = "distributed" *) reg [20:0] r_loop [0:31];
(* ram_style = "distributed" *) reg [31:0] r_vol  [0:31];
(* ram_style = "distributed" *) reg [19:0] r_filt [0:31];
(* ram_style = "distributed" *) reg [31:0] r_hist [0:31];
reg [31:0] on = 0, gen = 0;
reg        rst_m = 1;
always @(posedge clk_mem) begin
	rst_m <= reset;
	if (wr) case (wa[2:0])
		3'd0: r_base[wa[7:3]] <= {wd[31:30], wd[21:0]};
		3'd1: r_step[wa[7:3]] <= wd[18:0];
		3'd2: r_end [wa[7:3]] <= wd[19:0];
		3'd3: r_loop[wa[7:3]] <= {wd[31], wd[19:0]};
		3'd4: r_vol [wa[7:3]] <= wd;
		3'd5: begin on[wa[7:3]] <= wd[0]; if (wd[1]) gen[wa[7:3]] <= ~gen[wa[7:3]]; end
		3'd6: r_filt[wa[7:3]] <= wd[19:0];
		default: r_hist[wa[7:3]] <= wd;
	endcase
	if (rst_m) on <= 0;
end

// ------------------------------------------------------------------ each voice's state
localparam SW = 2 + 44 + 64 + 16 + 20 + 32 + 20 + 1 + 1 + 22 + 22;
(* ram_style = "distributed" *) reg [SW-1:0] st [0:31];
integer i;
initial for (i = 0; i < 32; i = i + 1) begin
	st[i] = 0; r_base[i] = 0; r_step[i] = 0; r_end[i] = 0; r_loop[i] = 0; r_vol[i] = 0; r_filt[i] = 0; r_hist[i] = 0;
end
reg [31:0] seen = 0, act = 0;
always @(posedge clk) busy <= on & (act | (gen ^ seen));

reg  [4:0] v = 0;
reg signed [15:0] h0 = 0, h1 = 0, h2 = 0, h3 = 0;   // h3 the newest
reg [15:0] fr = 0;
reg [19:0] idx = 0;                  // the next sample to take
reg [31:0] word = 0;                 // the SRAM word at tag
reg [19:0] tag = 0;
reg        tag_v = 0, ended = 0;
reg [21:0] cl = 0, cr = 0;           // the volumes now, 16.6
reg [23:0] base = 0;
reg [18:0] step = 0;
reg [19:0] last = 0;
reg [20:0] loop = 0;
reg [31:0] vol = 0;
reg [19:0] filt = 0;
reg [31:0] hist = 0;
reg  [1:0] lp = 0;                   // how many of the next samples follow the loop's beginning
reg signed [21:0] y1 = 0, y2 = 0;    // the filter's two steps, 16.6
reg  [3:0] k = 0;

// a sample out of the word
wire        pk  = (base[23:22] != 0);
wire [21:0] at  = base[21:0] + (pk ? {3'd0, idx[19:3], 2'd0} : {1'b0, idx, 1'b0});
wire        hit = tag_v && (tag == at[21:2]);
wire signed [15:0] s16 = at[1] ? word[31:16] : word[15:0];
wire signed [15:0] smp = ended ? 16'sd0 : s16;
// a packed one: the difference, moved up, and the guess from the two before
// (across the loop's end those before its beginning, not those just played)
wire  [2:0] pn  = idx[2:0];
reg signed [5:0] df;
always @* case (base[23:22])
	2'd1:    df = word[pn[1:0] * 6 +: 6];
	2'd2:    df = {word[pn * 5 + 4], word[pn * 5 +: 5]};
	default: df = {{2{word[pn * 4 + 3]}}, word[pn * 4 +: 4]};
endcase
wire        plast = (pn == (base[23:22] == 2'd1 ? 3'd3 : base[23:22] == 2'd2 ? 3'd4 : 3'd5));
reg signed [7:0] g1, g2;
always @* case (word[27:25])
	3'd0: begin g1 = 8'sd0;   g2 = 8'sd0;   end
	3'd1: begin g1 = 8'sd60;  g2 = 8'sd0;   end
	3'd2: begin g1 = 8'sd115; g2 = -8'sd52; end
	3'd3: begin g1 = 8'sd98;  g2 = -8'sd55; end
	3'd4: begin g1 = 8'sd122; g2 = -8'sd60; end
	3'd5: begin g1 = 8'sd127; g2 = -8'sd64; end
	3'd6: begin g1 = 8'sd80;  g2 = -8'sd24; end
	default: begin g1 = 8'sd106; g2 = -8'sd44; end
endcase
reg signed  [7:0] q1 = 0, q2 = 0;
reg signed [15:0] u1 = 0, u2 = 0;
reg signed [21:0] dd = 0;
(* use_dsp = "yes" *) reg signed [24:0] gs = 0;
wire signed [21:0] dv = dd + $signed(gs[24:6]);
wire signed [15:0] ds = (dv[21:15] == 7'h00 || dv[21:15] == 7'h7F) ? dv[15:0] : dv[21] ? 16'sh8000 : 16'sh7FFF;

// ------------------------------------------------------------------ the work
(* rom_style = "block" *) reg signed [17:0] rom [0:1023];
initial $readmemh("wavetable.hex", rom);
reg  signed [17:0] co = 0, x = 0;
reg  signed [35:0] p = 0;
reg  signed [35:0] acc = 0;
reg         [15:0] vk = 0;
reg                use_v = 0;
wire signed [35:0] rnd = acc + 36'sd65536;
wire signed [18:0] fs  = rnd[35:17];
wire signed [17:0] mk  = use_v ? $signed({2'b00, vk}) : co;
reg signed [21:0] sl = 0, sr = 0, se = 0, sc = 0;
function signed [21:0] part(input signed [19:0] a, input [1:0] n);
	case (n)
		2'd0:    part = 0;
		2'd1:    part = a >>> 3;
		2'd2:    part = a >>> 2;
		default: part = a >>> 1;
	endcase
endfunction
function signed [17:0] sat(input signed [21:0] a);
	sat = (a[21:17] == 5'h00 || a[21:17] == 5'h1F) ? a[17:0] : a[21] ? 18'sh20000 : 18'sh1FFFF;
endfunction
// the filter's multiplier
reg  signed [22:0] fd = 0;
reg  signed [39:0] fp = 0;
wire signed [21:0] fs16 = {(fs[18:15] == 4'h0 || fs[18:15] == 4'hF) ? fs[15:0] : fs[18] ? 16'h8000 : 16'h7FFF, 6'd0};
wire signed [23:0] fi  = fp[39:16];
wire signed [22:0] dl = $signed({1'b0, vol[31:16], 6'd0}) - $signed({1'b0, cl});
wire signed [22:0] dr = $signed({1'b0, vol[15:0],  6'd0}) - $signed({1'b0, cr});

localparam IDLE = 3'd0, LOAD = 3'd1, ADV = 3'd2, PUSH = 3'd3, WAIT = 3'd4, MAC = 3'd5, NEXT = 3'd6, FILT = 3'd7;
reg [2:0] s = IDLE;
reg [1:0] dec = 0;                   // a packed sample is worked out, in two clocks more
reg [3:0] m = 0;
reg       due = 0;                   // a sample to work out (a late one is made up for)
always @(posedge clk) begin
	late <= 0;
	co <= rom[{m[1:0], fr[15:8]}];
	p  <= x * mk;
	fp <= fd * $signed({1'b0, filt[15:0]});
	gs <= u1 * q1 + u2 * q2 + 25'sd32;
	case (s)
		IDLE: if (due) begin due <= 0; v <= 0; sl <= 0; sr <= 0; se <= 0; sc <= 0; s <= LOAD; end
		LOAD: begin
			{lp, y1, y2, h0, h1, h2, h3, fr, idx, word, tag, tag_v, ended, cl, cr} <= st[v];
			filt <= r_filt[v]; hist <= r_hist[v];
			base <= r_base[v]; step <= r_step[v]; last <= r_end[v]; loop <= r_loop[v]; vol <= r_vol[v];
			if (gen[v] != seen[v]) begin
				seen[v] <= gen[v];
				act[v]  <= 1;
				{h0, h1, h2, h3} <= 64'd0;
				y1 <= 0; y2 <= 0; lp <= 0;
				fr <= 0; idx <= 0; tag_v <= 0; ended <= 0;
				cl <= {r_vol[v][31:16], 6'd0}; cr <= {r_vol[v][15:0], 6'd0};
			end
			s <= (on[v] && (act[v] || gen[v] != seen[v])) ? ADV : NEXT;
		end
		ADV: begin {k, fr} <= {4'd0, fr} + {1'b0, step}; s <= PUSH; end
		PUSH: begin
			m <= 0;
			if (dec != 0) begin
				dec <= dec - 1'd1;
				if (dec == 2'd1) {h0, h1, h2, h3} <= {h1, h2, h3, ds};
			end
			else if (k == 0) s <= MAC;
			else if (ended || hit) begin
				k <= k - 1'd1;
				if (pk && !ended) begin
					dec <= 2'd2;
					dd  <= $signed({{16{df[5]}}, df}) <<< word[31:28];
					q1  <= g1; q2 <= g2;
					u1  <= lp == 2'd2 ? hist[15:0] : h3;
					u2  <= lp == 2'd2 ? hist[31:16] : lp == 2'd1 ? hist[15:0] : h2;
				end
				else {h0, h1, h2, h3} <= {h1, h2, h3, smp};
				if (lp != 0) lp <= lp - 1'd1;
				if (!ended) begin
					if (idx >= last) begin idx <= loop[19:0]; ended <= ~loop[20]; lp <= 2'd2; end
					else if (pk && plast) idx <= {idx[19:3] + 1'd1, 3'd0};
					else idx <= idx + 1'd1;
				end
			end
			else begin rd_addr <= at[21:2]; rd_t <= ~rd_t; s <= WAIT; end
		end
		WAIT: if (rd_ack_t == rd_t) begin word <= rd_q; tag <= rd_addr; tag_v <= 1; s <= PUSH; end
		MAC: begin
			// m: 0-3 the taps go in (the filter's value a clock before its
			// product), 6 the sample, 7 and 8 times the volumes
			m <= m + 1'd1;
			case (m)
				4'd0: begin x <= {{2{h0[15]}}, h0}; use_v <= 0; end
				4'd1: x <= {{2{h1[15]}}, h1};
				4'd2: begin x <= {{2{h2[15]}}, h2}; acc <= p; end
				4'd3: begin x <= {{2{h3[15]}}, h3}; acc <= acc + p; end
				4'd4: acc <= acc + p;
				4'd5: acc <= acc + p;
				4'd6: begin
					x <= (fs[18:15] == 4'h0 || fs[18:15] == 4'hF) ? fs[17:0] : fs[18] ? -18'sd32768 : 18'sd32767;
					vk <= cl[21:6]; use_v <= 1;
					fd <= fs16 - y1;
					if (filt[15:0] != 0) s <= FILT;
				end
				4'd7: vk <= cr[21:6];
				4'd8: begin
					sl <= sl + $signed(p[35:16]);
					se <= se + part(p[35:16], filt[17:16]); sc <= sc + part(p[35:16], filt[19:18]);
				end
				default: begin
					sr <= sr + $signed(p[35:16]);
					se <= se + part(p[35:16], filt[17:16]); sc <= sc + part(p[35:16], filt[19:18]);
					cl <= cl + {{5{dl[22]}}, dl[22:6]};
					cr <= cr + {{5{dr[22]}}, dr[22:6]};
					if (ended && {h0, h1, h2, h3} == 64'd0) act[v] <= 0;
					s  <= NEXT;
				end
			endcase
		end
		// (m: 7 the product, 8 the first step, 9 to the second, 10 its product, 11, 12 the sample)
		FILT: begin
			m <= m + 1'd1;
			case (m)
				4'd8:  y1 <= y1 + fi[21:0];
				4'd9:  fd <= y1 - y2;
				4'd11: y2 <= y2 + fi[21:0];
				4'd12: begin x <= {{2{y2[21]}}, y2[21:6]}; m <= 4'd7; s <= MAC; end
				default: ;
			endcase
		end
		default: begin
			st[v] <= {lp, y1, y2, h0, h1, h2, h3, fr, idx, word, tag, tag_v, ended, cl, cr};
			v <= v + 1'd1;
			if (v == 5'd31) begin out_l <= sat(sl); out_r <= sat(sr); out_rev <= sat(se); out_cho <= sat(sc); s <= IDLE; end
			else s <= LOAD;
		end
	endcase
	if (go && !pause) begin due <= 1; late <= (s != IDLE); end
	if (reset) begin act <= 0; seen <= gen; end
end

endmodule


// The control CPU's way to the SRAM, shared with the synth (both on clk_sys):
// sram_arb.v sees one port.  The synth goes first: it asks seldom.
module sram_share
(
	input             clk,
	input             a_req_t,       // the control CPU
	output reg        a_ack_t = 0,
	input             a_we,
	input      [19:0] a_addr,
	input       [3:0] a_be,
	input      [31:0] a_d,
	output reg [31:0] a_q = 0,
	input             b_req_t,       // the synth
	output reg        b_ack_t = 0,
	input      [19:0] b_addr,
	output reg [31:0] b_q = 0,
	output reg        m_req_t = 0,
	input             m_ack_t,
	output reg        m_we = 0,
	output reg [19:0] m_addr = 0,
	output reg  [3:0] m_be = 0,
	output reg [31:0] m_d = 0,
	input      [31:0] m_q
);
reg busy = 0, who = 0;
always @(posedge clk) begin
	if (!busy) begin
		if (b_req_t != b_ack_t) begin
			busy <= 1; who <= 1; m_req_t <= ~m_req_t;
			m_we <= 0; m_addr <= b_addr; m_be <= 4'hF;
		end
		else if (a_req_t != a_ack_t) begin
			busy <= 1; who <= 0; m_req_t <= ~m_req_t;
			m_we <= a_we; m_addr <= a_addr; m_be <= a_be; m_d <= a_d;
		end
	end
	else if (m_ack_t == m_req_t) begin
		busy <= 0;
		if (who) begin b_q <= m_q; b_ack_t <= b_req_t; end
		else     begin a_q <= m_q; a_ack_t <= a_req_t; end
	end
end
endmodule
