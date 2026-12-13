// NEXTDOSVAULT video: a game's 320 x 200 picture of 256 colours to 1280x720p or
// 720x480p 60 Hz for HDMI and VGA, or 15 kHz RGB (240p, 60 Hz) for VGA, with
// the OSD.  (NEXTOric's video_oric.v, made over for a picture in colour
// numbers with a palette.)
//
// The picture is in block RAM (16 tiles), so showing it takes nothing from
// the SRAM.  The game CPU writes (and can read) one port; the other is read by
// the output, every clock: in 15 kHz mode the RGB and the HDMI pictures
// take turns on it, a clock each.
//
// 720p: 960 x 720 ("4:3": each line shown 3 or 4 times, the shape a PC's
//       monitor gave it) or 960 x 600 ("sharp": 3 x 3 pixels).
// 480p: 640 x 480, or 640 x 400 (2 x 2 pixels).  VGA works in this mode.
// 15 kHz RGB: 240 progressive lines at 15.7 kHz, 60 Hz (the 480p clock), each
//       pixel four clocks wide, 200 lines in the middle; HDMI then keeps the
//       480p picture, without the menu.
// Scanlines darken the last line of each group (720p).
//
// video_cfg (control CPU register 0x1B): [1:0] scanlines, [3] 4:3, [14] 720p
//
// GPL-3.0

module video_doom
(
	// the game CPU's side (clk_mem)
	input         clk_mem,
	input  [13:0] fb_a,         // 32-bit word: four pixels, the left one in [7:0]
	input   [3:0] fb_we,
	input  [31:0] fb_d,
	output [31:0] fb_q,         // a clock after its address
	input         pal_we,
	input   [7:0] pal_a,
	input  [23:0] pal_d,        // {R, G, B}
	output reg    vblank = 0,   // clk_vid: the shown picture is past its end

	// sound for HDMI (clk_sys)
	input         clk_sys,
	input  [15:0] pcm_l,
	input  [15:0] pcm_r,
	input         pcm_ce,

	// options (any clock, quasi-static)
	input   [1:0] scanlines,    // 0 off, 1 25 %, 2 50 %, 3 75 %
	input         aspect43,
	input         dvi_mode,
	input         mode720,      // HDMI as 1280x720p (clk_vid then 74.25 MHz) instead of 720x480p
	input         rgb15k,       // VGA as 15 kHz RGB (not with mode720: clk_vid is 27 MHz)

	// OSD (clk_sys port, from the control CPU)
	input         io_osd,
	input         io_strobe,
	input  [15:0] io_din,

	// clk_vid: the output pixel clock, 27 MHz or 74.25 MHz (720p); clk_x5
	// five times it
	input         clk_vid,
	input         clk_x5,
	input         rst,

	output reg [7:0] vga_r, vga_g, vga_b,
	output reg    vga_hs, vga_vs,

	output  [3:0] tmds_p,
	output  [3:0] tmds_n
);

// ------------------------------------------------------------------ the picture's memory
// four byte lanes of 16K each (4 tiles a lane)
reg  [15:0] ra = 0;                  // the output's pixel address
wire [31:0] rq;
genvar ln;
generate for (ln = 0; ln < 4; ln = ln + 1) begin : lane
	(* ram_style = "block" *) reg [7:0] fb [0:16383];
	reg [7:0] qa = 0, qb = 0;
	always @(posedge clk_mem)
		if (fb_we[ln]) fb[fb_a] <= fb_d[ln*8 +: 8];
		else qa <= fb[fb_a];
	always @(posedge clk_vid) qb <= fb[ra[15:2]];
	assign fb_q[ln*8 +: 8] = qa;
	assign rq[ln*8 +: 8]   = qb;
end endgenerate

(* ram_style = "block" *) reg [23:0] pal [0:255];
always @(posedge clk_mem) if (pal_we) pal[pal_a] <= pal_d;

// ------------------------------------------------------------------ output timing (clk_vid)
reg        m720 = 0, a43 = 0;
reg  [1:0] m720_s = 0, a43_s = 0;
wire [10:0] H_ACT = m720 ? 11'd1280 : 11'd720;
wire [10:0] H_SS  = m720 ? 11'd1390 : 11'd736;
wire [10:0] H_SE  = m720 ? 11'd1430 : 11'd798;
wire [10:0] H_TOT = m720 ? 11'd1650 : 11'd858;
wire  [9:0] V_ACT = m720 ? 10'd720  : 10'd480;
wire  [9:0] V_SS  = m720 ? 10'd725  : 10'd489;
wire  [9:0] V_SE  = m720 ? 10'd730  : 10'd495;
wire  [9:0] V_TOT = m720 ? 10'd750  : 10'd525;
wire [10:0] X0 = m720 ? 11'd160 : 11'd40;
wire [10:0] XW = m720 ? 11'd960 : 11'd640;
wire  [9:0] Y0 = a43 ? 10'd0 : m720 ? 10'd60 : 10'd40;
wire  [9:0] YH = a43 ? V_ACT : m720 ? 10'd600 : 10'd400;
wire  [1:0] HN = m720 ? 2'd3 : 2'd2;                                        // clocks a pixel
wire  [4:0] VD = m720 ? (a43 ? 5'd18 : 5'd15) : (a43 ? 5'd12 : 5'd10);      // fifths of a line a pixel's height

reg [10:0] h = 0;
reg  [9:0] v = 0;
always @(posedge clk_vid) begin
	m720_s <= {m720_s[0], mode720}; m720 <= m720_s[1];
	a43_s  <= {a43_s[0], aspect43}; a43  <= a43_s[1];
	if (h >= H_TOT - 1'd1) begin
		h <= 0;
		v <= (v >= V_TOT - 1'd1) ? 10'd0 : v + 1'd1;
	end
	else h <= h + 1'd1;
end

// the source pixel: sx steps every HN clocks; the row's first address steps
// by 320 when the lines shown reach the row's height (3.6 lines in 720p 4:3)
reg  [8:0] sx = 0;
reg  [1:0] hs_n = 0;
reg [15:0] row = 0;
reg  [4:0] vs_n = 0;
wire       v_last = (vs_n + 5'd5 >= VD);     // the row's last line
always @(posedge clk_vid) begin
	if (h == X0 - 1'd1) begin sx <= 0; hs_n <= 0; end
	else if (hs_n == HN - 1'd1) begin hs_n <= 0; sx <= sx + 1'd1; end
	else hs_n <= hs_n + 1'd1;
	if (h == H_TOT - 1'd1) begin
		if (v == ((Y0 == 0) ? V_TOT - 1'd1 : Y0 - 1'd1)) begin row <= 0; vs_n <= 0; end
		else if (v_last) begin vs_n <= vs_n + 5'd5 - VD; row <= row + 16'd320; end
		else vs_n <= vs_n + 5'd5;
	end
end

// ------------------------------------------------------------------ 15 kHz RGB timing
// (clk_vid, 27 MHz in this mode): 1716 clocks a line, 262 lines, not
// interlaced; the picture at lines 20..219, clocks 81..1360 (four a pixel)
reg        sel15 = 0;
reg  [1:0] sel15_s = 0;
reg [10:0] h15 = 0;
reg  [8:0] v15 = 0;
reg  [8:0] x15 = 0;
reg  [1:0] n15 = 0;
reg [15:0] row15 = 0;
always @(posedge clk_vid) begin
	sel15_s <= {sel15_s[0], rgb15k & ~mode720}; sel15 <= sel15_s[1];
	if (h15 >= 11'd1715) begin
		h15 <= 0;
		v15 <= (v15 >= 9'd261) ? 9'd0 : v15 + 1'd1;
		row15 <= (v15 == 9'd19) ? 16'd0 : row15 + 16'd320;
	end
	// (kept on the same even and odd clocks as h: one clock's wait puts it right)
	else if (h15 != 0 || h[0] == h15[0]) h15 <= h15 + 1'd1;
	if (h15 == 11'd79) begin x15 <= 0; n15 <= 0; end
	else begin n15 <= n15 + 1'd1; if (n15 == 2'd3) x15 <= x15 + 1'd1; end
end

// the end of the picture being shown
always @(posedge clk_vid) vblank <= sel15 ? (v15 >= 9'd220 || v15 < 9'd19) : (v >= Y0 + YH || v < Y0);

// ------------------------------------------------------------------ the shared read path
// stage 0: the address; 1: the memory; 2: the byte; 3: the palette; 4: the
// colour goes to whose turn it was.  In 15 kHz mode the even clocks are the
// HDMI picture's and the odd ones the RGB picture's (an HDMI pixel is two clocks, an RGB one four, so each
// is read in time).
wire       in_pic = (h >= X0) && (h < X0 + XW) && (v >= Y0) && (v < Y0 + YH);
reg  [1:0] lo1 = 0;
reg  [7:0] ix = 0;
reg [23:0] pq = 0;
reg  [3:0] t15 = 0;                  // each stage: it is the RGB picture's
reg [23:0] c = 0, c15 = 0;
wire       turn15 = sel15 & h[0];
always @(posedge clk_vid) begin
	ra  <= turn15 ? row15 + x15 : row + sx;
	t15 <= {t15[2:0], turn15};
	lo1 <= ra[1:0];
	ix  <= rq[lo1 * 8 +: 8];
	pq  <= pal[ix];
	if (t15[3]) c15 <= pq; else c <= pq;
end

// what goes with the colour, five clocks on
reg [4:0] pic_d = 0, de_d = 0, hs_d = 0, dk_d = 0;
reg       vs0 = 0;
reg [4:0] vs_d = 0;
always @(posedge clk_vid) begin
	pic_d <= {pic_d[3:0], in_pic};
	de_d  <= {de_d[3:0], (h < H_ACT) && (v < V_ACT)};
	hs_d  <= {hs_d[3:0], (h >= H_SS) && (h < H_SE)};
	dk_d  <= {dk_d[3:0], m720 && v_last};
	// (CEA-861: the vsync edges coincide with an hsync's leading edge)
	if (h == H_SS) vs0 <= (v >= V_SS) && (v < V_SE);
	vs_d  <= {vs_d[3:0], vs0};
end

reg [1:0] sl_s = 0;
always @(posedge clk_vid) sl_s <= scanlines;
function [7:0] dim(input [7:0] x, input [1:0] s);
	case (s)
		2'd1: dim = x - {2'b00, x[7:2]};
		2'd2: dim = {1'b0, x[7:1]};
		2'd3: dim = {2'b00, x[7:2]};
		default: dim = x;
	endcase
endfunction
reg  [23:0] rgb1 = 0;
reg         de2_ = 0, hs2_ = 0, vs2_ = 0;
always @(posedge clk_vid) begin
	rgb1 <= !pic_d[4] ? 24'd0 : dk_d[4] ? {dim(c[23:16], sl_s), dim(c[15:8], sl_s), dim(c[7:0], sl_s)} : c;
	de2_ <= de_d[4]; hs2_ <= hs_d[4]; vs2_ <= vs_d[3];
end

// the RGB picture
reg   [4:0] p15_d = 0, de15_d = 0, hs15_d = 0;
reg         vs15_0 = 0;
reg   [4:0] vs15_d = 0;
reg  [23:0] rgb15 = 0;
reg         de15 = 0, hs15 = 0, vs15 = 0;
always @(posedge clk_vid) begin
	// (its turns on the memory are the odd clocks: a pixel shows from the second of its four)
	p15_d  <= {p15_d[3:0],  (h15 >= 11'd81) && (h15 < 11'd1361) && (v15 >= 9'd20) && (v15 < 9'd220)};
	de15_d <= {de15_d[3:0], (h15 < 11'd1440) && (v15 < 9'd240)};
	hs15_d <= {hs15_d[3:0], (h15 >= 11'd1478) && (h15 < 11'd1602)};
	if (h15 == 11'd1478) vs15_0 <= (v15 >= 9'd244) && (v15 < 9'd247);
	vs15_d <= {vs15_d[3:0], vs15_0};
	// (black outside the picture: a TV takes its black level from the back porch)
	rgb15 <= !p15_d[4] ? 24'd0 : c15;
	de15 <= de15_d[4]; hs15 <= hs15_d[4]; vs15 <= vs15_d[3];
end

// the menu's input: the HDMI/VGA picture, or the 15 kHz one
reg  [23:0] rgb_o = 0;
reg         de_o = 0, hs_o = 0, vs_o = 0;
always @(posedge clk_vid) begin
	rgb_o <= sel15 ? rgb15 : rgb1;
	de_o  <= sel15 ? de15  : de2_;
	hs_o  <= sel15 ? hs15  : hs2_;
	vs_o  <= sel15 ? vs15  : vs2_;
end

// ------------------------------------------------------------------ OSD
wire [23:0] rgb2;
wire        de2, hs2, vs2;
osd osd
(
	.clk_sys   (clk_sys),
	.io_osd    (io_osd),
	.io_strobe (io_strobe),
	.io_din    (io_din),
	.clk_video (clk_vid),
	.din       (rgb_o),
	.de_in     (de_o),
	.vs_in     (vs_o),
	.hs_in     (hs_o),
	.dout      (rgb2),
	.de_out    (de2),
	.vs_out    (vs2),
	.hs_out    (hs2),
	.osd_status()
);

// VGA: the 480p signal, syncs negative; or 15 kHz RGB with composite sync
// on HSYNC (inverted in the vsync, so its serrations keep the line timing)
// and VSYNC high, as the Next does in RGB mode.  In 720p mode the VGA
// connector is off (the Next's VGA DAC path is made for clocks around 27 MHz).
always @(posedge clk_vid) begin
	{vga_r, vga_g, vga_b} <= (de2 && !m720) ? rgb2 : 24'd0;
	vga_hs <= m720 ? 1'b1 : sel15 ? ~(hs2 ^ vs2) : ~hs2;
	vga_vs <= (m720 | sel15) ? 1'b1 : ~vs2;
end

// ------------------------------------------------------------------ audio into clk_vid
reg        smp_t = 0;
reg [31:0] smp = 0;
always @(posedge clk_sys) if (pcm_ce) begin smp <= {pcm_l, pcm_r}; smp_t <= ~smp_t; end

reg  [2:0] smp_s = 0;
reg [31:0] smp_pix = 0;
always @(posedge clk_vid) begin
	smp_s <= {smp_s[1:0], smp_t};
	if (smp_s[2] ^ smp_s[1]) smp_pix <= smp;
end

// 48 kHz from 27.000 MHz: add 16, wrap at 9000; from 74.250 MHz (720p):
// wrap at 24750 (both exactly 48000 Hz)
reg [14:0] acc = 0;
reg        audio_ce = 0;
wire [14:0] acc_wrap = m720 ? 15'd24750 : 15'd9000;
always @(posedge clk_vid) begin
	audio_ce <= 0;
	if (acc >= acc_wrap - 15'd16) begin acc <= acc + 15'd16 - acc_wrap; audio_ce <= 1; end
	else acc <= acc + 15'd16;
end

// ------------------------------------------------------------------ TMDS
reg [3:0] rst_pix = 4'hF;
reg       m720_q = 0;
always @(posedge clk_vid or posedge rst)
	if (rst) begin rst_pix <= 4'hF; m720_q <= 0; end
	else begin
		m720_q <= m720;
		// a change of mode resets the transmitter and the serialisers too
		rst_pix <= (m720_q != m720) ? 4'hF : {rst_pix[2:0], 1'b0};
	end

reg [23:0] h_rgb = 0;
reg        h_de = 0, h_hs = 0, h_vs = 0;
always @(posedge clk_vid) begin
	// (15 kHz mode: HDMI keeps the 480p picture, without the menu)
	h_rgb <= sel15 ? (de2_ ? rgb1 : 24'd0) : de2 ? rgb2 : 24'd0;
	h_de  <= sel15 ? de2_ : de2;
	// (wire level: 480p syncs negative, 720p positive)
	h_hs  <= m720 ? hs2 : sel15 ? ~hs2_ : ~hs2;
	h_vs  <= m720 ? vs2 : sel15 ? ~vs2_ : ~vs2;
end

wire [9:0] tmds0, tmds1, tmds2;
// (VIDEO_RATE sizes the audio clock counter: the faster of the two)
hdmi_tx #(.VIDEO_RATE(74.25E6), .VIDEO_RATE_HZ(74250000), .AUDIO_RATE(48000), .VIC(2)) tx
(
	.clk     (clk_vid),
	.vic     (m720 ? 7'd4 : 7'd2),
	.reset   (rst_pix[3]),
	.rgb_in  (h_rgb),
	.de_in   (h_de),
	.hs_in   (h_hs),
	.vs_in   (h_vs),
	.audio_ce(audio_ce),
	.audio_l (smp_pix[31:16]),
	.audio_r (smp_pix[15:0]),
	.dvi_mode(dvi_mode),
	.tmds0   (tmds0),
	.tmds1   (tmds1),
	.tmds2   (tmds2)
);

// serialiser: NEXTMacPlus's (NEXTMegaCD's, SNESNext 0.29's), the Next
// core's own scheme: the 5x clock shifts two bits a clock into ODDRs.  A
// change between 480p and 720p takes the signal away (and the HDMI sound
// with it) for 2.3 s, so a monitor settled on one mode looks again (a KOORUI
// otherwise stays black); the word is taken into the shift register at a
// fixed place, three fast clocks after the pixel clock's edge.
reg  [1:0] mq_s = 0;
reg        mq_q = 0, mute = 0;
reg [26:0] mute_c = 0;
always @(posedge clk_sys) begin
	mq_s <= {mq_s[0], mode720};
	mq_q <= mq_s[1];
	if (mq_q != mq_s[1]) begin mute <= 1; mute_c <= 0; end
	else if (mute) begin mute_c <= mute_c + 1'd1; if (mute_c == 27'd110400000) mute <= 0; end   // 2.3 s at 48 MHz
end
reg ph_t = 0;
always @(posedge clk_vid) ph_t <= ~ph_t;
`ifndef SIM
(* ASYNC_REG = "TRUE" *) reg [1:0] mute_x = 0;
always @(posedge clk_x5) mute_x <= {mute_x[0], mute};
reg       ph_a = 0, ph_b = 0;
reg [2:0] mod5 = 0;
reg [9:0] sh_r = 0, sh_g = 0, sh_b = 0, sh_c = 0;
always @(posedge clk_x5) begin
	ph_a <= ph_t;
	ph_b <= ph_a;
	if (mod5[2]) begin
		mod5 <= 0;
		sh_r <= mute_x[1] ? 10'd0 : tmds2;
		sh_g <= mute_x[1] ? 10'd0 : tmds1;
		sh_b <= mute_x[1] ? 10'd0 : tmds0;
		sh_c <= mute_x[1] ? 10'd0 : 10'b0000011111;
	end
	else begin
		mod5 <= mod5 + 1'd1;
		sh_r <= {2'b00, sh_r[9:2]};
		sh_g <= {2'b00, sh_g[9:2]};
		sh_b <= {2'b00, sh_b[9:2]};
		sh_c <= {2'b00, sh_c[9:2]};
	end
	if (ph_a != ph_b) mod5 <= 3'd4;      // two clocks after the pixel clock's edge: the word is taken on the next
end

wire [1:0] bits [0:3];
assign bits[0] = sh_b[1:0];
assign bits[1] = sh_g[1:0];
assign bits[2] = sh_r[1:0];
assign bits[3] = sh_c[1:0];

genvar i;
generate for (i = 0; i < 4; i = i + 1) begin : ser
	wire qq;
	ODDR #(.DDR_CLK_EDGE("SAME_EDGE"), .INIT(1'b0), .SRTYPE("ASYNC")) oddr
		(.Q(qq), .C(clk_x5), .CE(1'b1), .D1(bits[i][0]), .D2(bits[i][1]), .R(1'b0), .S(1'b0));
	OBUFDS #(.IOSTANDARD("TMDS_33")) obuf (.I(qq), .O(tmds_p[i]), .OB(tmds_n[i]));
end endgenerate
`else
assign tmds_p = 4'd0;
assign tmds_n = 4'hF;
`endif

endmodule
