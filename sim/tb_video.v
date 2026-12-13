// NEXTDOSVAULT: the video output in simulation: a picture goes in by the game
// CPU's port and one whole frame comes out as a PPM, in each mode.
// (xvlog -d SIM: without the HDMI serialisers)
`timescale 1ns/1ps
module tb_video;
reg clk_mem = 1, clk_sys = 1, clk_vid = 1;
real half = 18.518;
always #5.208 clk_mem = ~clk_mem;
always #10.416 clk_sys = ~clk_sys;
always #(half) clk_vid = ~clk_vid;
reg [13:0] fb_a = 0; reg [3:0] fb_we = 0; reg [31:0] fb_d = 0; wire [31:0] fb_q;
reg pal_we = 0; reg [7:0] pal_a = 0; reg [23:0] pal_d = 0;
reg a43 = 1, m720 = 0, r15 = 0; reg [1:0] sl = 0; reg rst = 1;
wire vblank; wire [7:0] r, g, b; wire hs, vs;
video_doom v (.clk_mem(clk_mem), .fb_a(fb_a), .fb_we(fb_we), .fb_d(fb_d), .fb_q(fb_q), .pal_we(pal_we), .pal_a(pal_a), .pal_d(pal_d), .vblank(vblank),
	.clk_sys(clk_sys), .pcm_l(16'd0), .pcm_r(16'd0), .pcm_ce(1'b0), .scanlines(sl), .aspect43(a43), .dvi_mode(1'b0), .mode720(m720), .rgb15k(r15),
	.io_osd(1'b0), .io_strobe(1'b0), .io_din(16'd0), .clk_vid(clk_vid), .clk_x5(1'b0), .rst(rst),
	.vga_r(r), .vga_g(g), .vga_b(b), .vga_hs(hs), .vga_vs(vs), .tmds_p(), .tmds_n());

// the picture: a border of 255, columns of 40 by x, rows by y
function [7:0] px(input integer x, input integer y);
	px = (x == 0 || y == 0 || x == 319 || y == 199) ? 8'd255 : (x[2:0] == 0 && y[2:0] == 0) ? 8'd254 : {1'b0, y[6:4], x[7:4]};
endfunction
integer x, y, f, n, w, lines;
reg de_q, sq, more;
task frame(input [8*12-1:0] name, input integer rgb);       // one frame of the main picture, or of the RGB one
begin
	f = $fopen(name, "wb");
	// wait for the vertical sync, then take every visible pixel until the next
	if (rgb) begin @(posedge v.vs15); end else begin @(posedge v.vs2_); end
	n = 0; lines = 0; de_q = 0; sq = 1; more = 1;
	while (more) begin
		@(posedge clk_vid); #1;
		if (rgb ? v.de15 : v.de2_) begin $fwrite(f, "%h\n", rgb ? v.rgb15 : v.rgb1); n = n + 1; end
		if (de_q && !(rgb ? v.de15 : v.de2_)) lines = lines + 1;
		de_q = rgb ? v.de15 : v.de2_;
		if (!sq && (rgb ? v.vs15 : v.vs2_)) more = 0;
		sq = rgb ? v.vs15 : v.vs2_;
	end
	$fclose(f);
	$display("%0s: %0d pixels, %0d lines of %0d", name, n, lines, n / lines);
end endtask
initial begin
	repeat (10) @(posedge clk_mem);
	for (x = 0; x < 256; x = x + 1) begin @(posedge clk_mem); pal_we <= 1; pal_a <= x; pal_d <= x == 255 ? 24'hFFFFFF : x == 254 ? 24'hFF0000 : 24'((x * 24'h12D6A5) ^ 24'h3C5A69); end
	@(posedge clk_mem) pal_we <= 0;
	for (y = 0; y < 200; y = y + 1) for (x = 0; x < 320; x = x + 4) begin
		@(posedge clk_mem); fb_a <= (y * 320 + x) / 4; fb_we <= 4'hF; fb_d <= {px(x + 3, y), px(x + 2, y), px(x + 1, y), px(x, y)};
	end
	@(posedge clk_mem) fb_we <= 0;
	rst = 0;
	a43 = 1; @(posedge v.vs2_); frame("v480_43.txt", 0);
	a43 = 0; @(posedge v.vs2_); frame("v480_sh.txt", 0);
	r15 = 1; a43 = 1; @(posedge v.vs15); frame("v15k.txt", 1); r15 = 1; @(posedge v.vs2_); frame("v480_15.txt", 0);
	r15 = 0; m720 = 1; half = 6.734; sl = 2; @(posedge v.vs2_); @(posedge v.vs2_); frame("v720_43.txt", 0);
	a43 = 0; sl = 0; @(posedge v.vs2_); frame("v720_sh.txt", 0);
	$finish;
end
endmodule
