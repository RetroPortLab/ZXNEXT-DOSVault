// NEXTDOSVAULT: the music chip's samples (49.7 kHz) and the games' (11 kHz and so
// on) brought to the 48 kHz of HDMI, through a 16-tap filter.
//
// Until v0.5 HDMI was given the last sample that had arrived: one in 29 of the
// music's was left out, and the games' went out as stairs.  Both add tones that
// are not in the sound (a scratchy edge to it).  Here each output sample is
// worked out for its own moment: the 16 samples round it, each times the
// filter's value at its distance (next/resample.hex, tools/resample_rom.py).
// One multiplier does the four streams in turn, 64 of every 1000 clocks.
//
// GPL-3.0

module resample
(
	input                    clk,
	input                    go,          // work out a sample for now
	// the music, two chips: a new sample
	input                    m_stb,
	input      signed [15:0] m_in,
	input                    n_stb,
	input      signed [15:0] n_in,
	// the games' samples, two sides; their phase is given
	input                    s_stb,
	input      signed [15:0] s_l,
	input      signed [15:0] s_r,
	input              [7:0] s_ph,        // since the newest sample, in 1/256 of a period
	output reg signed [17:0] o_m = 0,
	output reg signed [17:0] o_n = 0,
	output reg signed [17:0] o_l = 0,
	output reg signed [17:0] o_r = 0
);

// how much of a period goes by each clock: 2^24 / (72 x 65536 / the chip's, sound_doom.v)
localparam [23:0] M_STEP = 24'd17355, N_STEP = 24'd17397;

(* ram_style = "distributed" *) reg signed [15:0] hm [0:31];
(* ram_style = "distributed" *) reg signed [15:0] hn [0:31];
(* ram_style = "distributed" *) reg signed [15:0] hl [0:31];
(* ram_style = "distributed" *) reg signed [15:0] hr [0:31];
integer i;
initial for (i = 0; i < 32; i = i + 1) begin hm[i] = 0; hn[i] = 0; hl[i] = 0; hr[i] = 0; end

reg  [4:0] wm = 0, wn = 0, ws = 0;        // the newest sample's place
reg [24:0] ph = 0, pn = 0;
wire [4:0] wm1 = wm + 1'd1, wn1 = wn + 1'd1, ws1 = ws + 1'd1;
always @(posedge clk) begin
	if (m_stb) begin hm[wm1] <= m_in; wm <= wm1; ph <= 0; end
	else if (!ph[24]) ph <= ph + M_STEP;
	if (n_stb) begin hn[wn1] <= n_in; wn <= wn1; pn <= 0; end
	else if (!pn[24]) pn <= pn + N_STEP;
	if (s_stb) begin hl[ws1] <= s_l; hr[ws1] <= s_r; ws <= ws1; end
end
wire [7:0] m_ph = ph[24] ? 8'd255 : ph[23:16], n_ph = pn[24] ? 8'd255 : pn[23:16];

(* rom_style = "block" *) reg signed [17:0] rom [0:2047];
initial $readmemh("resample.hex", rom);

// c: [5:4] the stream, [3:0] the tap (0: the newest sample)
reg        run = 0;
reg  [5:0] c = 0;
reg  [4:0] am = 0, an = 0, as = 0;
reg  [7:0] fm = 0, fn = 0, fs = 0;
wire [7:0] f  = c[5] ? fs : c[4] ? fn : fm;
wire [4:0] rm = am - c[3:0], rn = an - c[3:0], rs = as - c[3:0];
reg signed [17:0] k1 = 0;
reg signed [15:0] x1 = 0;
reg signed [33:0] p2 = 0;
reg signed [37:0] acc = 0;
reg        v1 = 0, v2 = 0, z1 = 0, z2 = 0, e1 = 0, e2 = 0, e3 = 0;
reg  [1:0] n1 = 0, n2 = 0, n3 = 0;
wire signed [37:0] r = acc + 38'sd65536;
reg signed [17:0] t_m = 0, t_n = 0, t_l = 0;
always @(posedge clk) begin
	if (go) begin run <= 1; c <= 0; am <= wm; an <= wn; as <= ws; fm <= m_ph; fn <= n_ph; fs <= s_ph; end
	else if (run) begin
		c <= c + 1'd1;
		if (c == 6'd63) run <= 0;
	end
	k1 <= rom[c[3] ? {~c[2:0], ~f} : {c[2:0], f}];
	x1 <= c[5] ? (c[4] ? hr[rs] : hl[rs]) : c[4] ? hn[rn] : hm[rm];
	v1 <= run; z1 <= (c[3:0] == 0); e1 <= run && (c[3:0] == 4'd15); n1 <= c[5:4];
	p2 <= k1 * x1;
	v2 <= v1;  z2 <= z1; e2 <= e1; n2 <= n1;
	if (v2) acc <= z2 ? p2 : acc + p2;
	e3 <= e2;  n3 <= n2;
	if (e3) case (n3)
		2'd0: t_m <= r[34:17];
		2'd1: t_n <= r[34:17];
		2'd2: t_l <= r[34:17];
		default: begin o_m <= t_m; o_n <= t_n; o_l <= t_l; o_r <= r[34:17]; end
	endcase
end

endmodule
