// NEXTDOSVAULT: the whole core in simulation, from power-on: the control CPU runs
// its firmware (fw/build.py --sim: without the PS/2 probing), finds the SD
// card, loads the hardware test, starts it, and serves its files; the game
// CPU passes or fails it.  sim/corecheck.py makes the card and reads it
// afterwards.
`timescale 1ns/1ps
module tb_core;

reg clk = 1, clk_sys = 1;
always #5.208 clk = ~clk;
always @(posedge clk) clk_sys = ~clk_sys;

// ---- the SRAM (as tb_game.v)
wire [20:0] a;
wire [15:0] dout, den;
wire [15:0] dq;
wire ce_n, oe_n, we_n, ub_n, lb_n;
reg [15:0] mem [0:2097151];
genvar i;
generate for (i = 0; i < 16; i = i + 1) assign dq[i] = den[i] ? dout[i] : 1'bz; endgenerate
wire [20:0] #10 a_d = a;
wire        #5  oe_d = oe_n;
wire        #5  we_d = we_n;
reg  [15:0] q; integer wc = 0;
always @(a or a_d or wc) q = (a_d === a) ? mem[a] : 16'hxxxx;
assign dq = (!oe_d && we_d && we_n) ? q : 16'hzzzz;
time t_a = 0, t_we = 0;
integer bad_pins = 0;
always @(a) begin if (we_n === 0) begin bad_pins = bad_pins + 1; $display("%t address moved in a write", $time); end t_a = $time; end
always @(negedge we_n) begin t_we = $time; if ($time > 1000 && $time - t_a < 4) begin bad_pins = bad_pins + 1; $display("%t WE too soon after the address", $time); end end
always @(posedge we_n) if ($time > 100) begin
	if ($time - t_we < 8) begin bad_pins = bad_pins + 1; $display("%t short WE", $time); end
	if (!lb_n) mem[a][7:0]  = dq[7:0];
	if (!ub_n) mem[a][15:8] = dq[15:8];
	wc = wc + 1;
end
always @(posedge clk) if (den[0] && !oe_d) begin bad_pins = bad_pins + 1; $display("%t bus fight", $time); end

// ---- the SD card (an SDHC one, SPI mode)
wire cs_n, sclk, mosi; reg miso = 1;
reg [4095:0] sec [int];
integer fh, r, lba; reg [4095:0] line;
reg [7:0] sr = 0; integer bn = 0;
reg [7:0] txq [$];
reg [47:0] cmd; integer cn = 0;
reg acmd = 0, idle = 1, multi = 0;
integer mlba, wlba, wn = -1;             // wn: -1 none, -2 waits for the token, else bytes taken
reg [4095:0] wbuf;
integer reads = 0, writes = 0;
function [15:0] crc(input [15:0] c, input [7:0] b); integer k; begin crc = c ^ {b, 8'd0}; for (k = 0; k < 8; k = k + 1) crc = crc[15] ? (crc << 1) ^ 16'h1021 : crc << 1; end endfunction
task block(input integer l); integer k; reg [15:0] c; reg [4095:0] s; begin
	s = sec.exists(l) ? sec[l] : 4096'd0; c = 0; reads = reads + 1;
	txq.push_back(8'hFF); txq.push_back(8'hFE);
	for (k = 0; k < 512; k = k + 1) begin txq.push_back(s[4095 - k*8 -: 8]); c = crc(c, s[4095 - k*8 -: 8]); end
	txq.push_back(c[15:8]); txq.push_back(c[7:0]);
end endtask
task got(input [7:0] b); integer k; begin
	if (wn == -2) begin if (b == 8'hFE) wn = 0; end
	else if (wn >= 0) begin
		if (wn < 512) wbuf[4095 - wn*8 -: 8] = b;
		wn = wn + 1;
		if (wn == 514) begin sec[wlba] = wbuf; writes = writes + 1; wn = -1; txq.push_back(8'hE5); txq.push_back(8'h00); end
	end
	else if (cn != 0 || b[7:6] == 2'b01) begin
		cmd = {cmd[39:0], b}; cn = cn + 1;
		if (cn == 6) begin
			cn = 0;
			if (cmd[45:40] == 12) begin txq.delete(); multi = 0; end
			txq.push_back(8'hFF);
			case (cmd[45:40])
				0:  begin idle = 1; txq.push_back(1); end
				8:  begin txq.push_back(1); txq.push_back(0); txq.push_back(0); txq.push_back(1); txq.push_back(8'hAA); end
				55: txq.push_back(idle);
				41: begin idle = 0; txq.push_back(0); end
				58: begin txq.push_back(0); txq.push_back(8'hC0); txq.push_back(8'hFF); txq.push_back(8'h80); txq.push_back(0); end
				17: begin txq.push_back(0); block(cmd[39:8]); end
				18: begin txq.push_back(0); multi = 1; mlba = cmd[39:8]; end
				12: txq.push_back(0);
				24: begin txq.push_back(0); wlba = cmd[39:8]; wn = -2; end
				default: txq.push_back(4);
			endcase
		end
	end
	if (multi && txq.size() == 0) begin block(mlba); mlba = mlba + 1; end
end endtask
reg [7:0] tx = 8'hFF;
always @(posedge sclk) if (!cs_n) begin sr = {sr[6:0], mosi}; bn = bn + 1; end
always @(negedge sclk) if (!cs_n) begin
	if (bn == 8) begin bn = 0; got(sr); tx = txq.size() ? txq.pop_front() : 8'hFF; end
	else tx = {tx[6:0], 1'b1};
	#12 miso = tx[7];                    // (a real card's delay)
end
always @(posedge cs_n) begin bn = 0; tx = 8'hFF; miso = 1; cn = 0; txq.delete(); multi = 0; end

// ---- the core
reg rst = 1;
wire [13:0] fb_a; wire [3:0] fb_we; wire [31:0] fb_d; wire pal_we; wire [7:0] pal_a; wire [23:0] pal_d;
reg  [31:0] fb [0:16383]; reg [31:0] fb_q;
always @(posedge clk) begin : fbm integer k; for (k = 0; k < 4; k = k + 1) if (fb_we[k]) fb[fb_a][k*8 +: 8] <= fb_d[k*8 +: 8]; fb_q <= fb[fb_a]; end
reg vblank = 0; always begin #30000 vblank = 1; #5000 vblank = 0; end
doomnext_core dut (
	.clk_sys(clk_sys), .clk_mem(clk), .reset(rst),
	.sram_a(a), .sram_dout(dout), .sram_dout_en(den), .sram_din(dq), .sram_ce_n(ce_n), .sram_oe_n(oe_n), .sram_we_n(we_n), .sram_ub_n(ub_n), .sram_lb_n(lb_n),
	.sd_cs_n(cs_n), .sd_cs1_n(), .sd_sclk(sclk), .sd_mosi(mosi), .sd_miso(cs_n ? 1'b1 : miso),
	.ps2_clk_in(2'b11), .ps2_dat_in(2'b11), .ps2_clk_low(), .ps2_dat_low(),
	.keyb_row_n(), .keyb_col_n(7'h7F), .joy_pins(6'h3F), .pi_in(28'h0), .pi_out(), .pi_oe(), .joy_sel(), .buttons_n(3'b111), .uart_tx(),
	.fb_a(fb_a), .fb_we(fb_we), .fb_d(fb_d), .fb_q(fb_q), .pal_we(pal_we), .pal_a(pal_a), .pal_d(pal_d), .vblank(vblank),
	.io_osd(), .io_strobe(), .io_din(), .audio_l(), .audio_r(), .pcm_l(), .pcm_r(), .pcm_ce(), .misc(), .video_cfg());

always @(posedge dut.run) $display("%0t ns: the game starts; %0d sectors read", $time, reads);
always @(dut.rq_t) if (dut.run) $display("%0t ns: request %0d", $time, mem[dut.rq_addr[21:1]]);
always @(dut.soc.post_code) $display("%0t ns: post %h", $time, dut.soc.post_code);
initial begin
	$timeformat(-9, 0, "", 10);
	fh = $fopen("card.txt", "r");
	while ($fscanf(fh, "%d %h", lba, line) == 2) sec[lba] = line;
	$fclose(fh);
	$display("%0d sectors on the card", sec.num());
	repeat (20) @(posedge clk_sys); rst = 0;
	fork
		begin @(posedge dut.run); @(negedge dut.run); #8000000; $display("%0t ns: the game ended", $time); end
		begin #250000000; $display("timed out: host pc %h, run %b, reads %0d", dut.soc.cpu.reg_pc, dut.run, reads); end
	join_any
	$display("pin faults %0d, sectors read %0d, written %0d, post %h", bad_pins, reads, writes, dut.soc.post_code);
	fh = $fopen("card_after.txt", "w");
	foreach (sec[l]) $fwrite(fh, "%0d %h\n", l, sec[l]);
	$fclose(fh);
	$writememh("frame.hex", fb);
	$finish;
end
endmodule
