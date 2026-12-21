// next/pi_pager.v against a model of the SRAM port and of pi/pilink.c's page
// store: pages written, pushed out of a small pool, written back and read
// again; a page that comes with a bad word is fetched again; the SRAM
// outside the paged space is left alone.
//   iverilog -g2012 -o tb sim/tb_pager.v next/pi_pager.v && vvp tb
// (0.61) with -DSTREAM the Pi model takes streamed page outs (pins read at
// random times, 60-110 ns apart, AD and the rest a little apart; one pull has
// a 3 us pause, so a page goes again with a longer hold)
// (0.56) its SRAM port works as sram_arb's data side, and unpaged CPU accesses
// go on while register 7's steps use the SRAM (the 0.55 core fails that)
`timescale 1ns/1ps
module tb_pager;
reg clk = 0; always #5.2083 clk = ~clk;          // 96 MHz
reg rst = 1;
reg armed = 0;
reg r_wr = 0; reg [2:0] r_a = 0; reg [31:0] r_d = 0; wire [31:0] r_q;
reg c_stb = 0, c_we = 0; reg [29:0] c_adr = 0; reg [3:0] c_be = 4'hF; reg [31:0] c_d = 0;
wire c_ack; wire [31:0] c_q;
wire a_stb, a_burst, a_we, a_ack; wire [19:0] a_addr; wire [3:0] a_be; wire [31:0] a_d, a_q;
wire [27:0] pi_out, pi_oe; reg [27:0] pi_drv = 0, pi_en = 0; wire own;
wire [27:0] pins;
genvar g;
generate for (g = 0; g < 28; g = g + 1) begin : p
	assign pins[g] = pi_oe[g] ? pi_out[g] : pi_en[g] ? pi_drv[g] : 1'b0;
end endgenerate

pi_pager dut(.clk(clk), .rst(rst), .armed(armed), .r_wr(r_wr), .r_a(r_a), .r_d(r_d), .r_q(r_q),
	.c_stb(c_stb), .c_burst(1'b0), .c_we(c_we), .c_adr(c_adr), .c_be(c_be), .c_d(c_d), .c_ack(c_ack), .c_q(c_q),
	.a_stb(a_stb), .a_burst(a_burst), .a_we(a_we), .a_addr(a_addr), .a_be(a_be), .a_d(a_d), .a_ack(a_ack), .a_q(a_q), .a_busy(a_busy),
	.pi_in(pins), .pi_out(pi_out), .pi_oe(pi_oe), .own(own));

integer clash = 0;
always @(posedge clk) if (|(pi_oe & pi_en)) clash = clash + 1;

// ---- the SRAM port, as sram_arb's data side: a request is taken (its address
// and data kept) when nothing is under way; a write is acknowledged the next
// clock (posted), a read 4 clocks later; busy from taken to acknowledged
reg [31:0] sram [0:1048575];
reg [2:0] sc = 0; reg ack_r = 0; reg [31:0] q_r = 0; reg busy_r = 0;
reg t_we = 0; reg [19:0] t_a = 0;
wire a_busy = busy_r;
assign a_ack = ack_r; assign a_q = q_r;
always @(posedge clk) begin
	ack_r <= 0;
	if (ack_r) busy_r <= 0;
	if (!busy_r) begin
		if (a_stb) begin
			busy_r <= 1; t_we <= a_we; t_a <= a_addr; sc <= 0;
			if (a_we) begin
				ack_r <= 1;
				if (a_be[0]) sram[a_addr][7:0] <= a_d[7:0];   if (a_be[1]) sram[a_addr][15:8] <= a_d[15:8];
				if (a_be[2]) sram[a_addr][23:16] <= a_d[23:16]; if (a_be[3]) sram[a_addr][31:24] <= a_d[31:24];
			end
		end
	end
	else if (!t_we && !ack_r) begin
		if (sc == 3) begin ack_r <= 1; q_r <= sram[t_a]; end
		sc <= sc + 1'd1;
	end
end

// ---- the Pi
localparam AD = 32'h0C003FFF;
function [27:0] adp(input [15:0] v); adp = {v[15:14], 12'd0, v[13:0]}; endfunction
function [15:0] adv(input [27:0] l); adv = {l[27:26], l[13:0]}; endfunction
reg [15:0] store [0:256*2048-1];
reg ackv = 0;
integer bad_once = 7;                           // this page comes with a bad word the first time
integer pushes = 0, pulls = 0, bells = 0, spulls = 0, skips = 0;
`ifdef STREAM
localparam STREAM_PI = 1;
`else
localparam STREAM_PI = 0;
`endif
task ack_t; begin #30; ackv = ~ackv; pi_drv[24] = ackv; end endtask
task wait_step; begin while (pins[23] == ackv) #20; #75; end endtask
initial begin : pi
	integer i, n, m, gp, bad, pg, sum, sf, last, cnt, dl, skip; reg [15:0] v; reg [27:0] ls; reg [15:0] sbuf [0:2048];
	for (i = 0; i < 256 * 2048; i = i + 1) store[i] = 0;
	pi_en[24] = 1; pi_en[25] = 1;
	wait (own === 1'b1);
	forever begin
		wait_step; n = adv(pins); ack_t;
		wait_step; n = n | (adv(pins) & 16'hFF) << 16; sf = pins[27]; m = pins[17:16]; gp = pins[20:18]; ack_t;
		if (gp != 7 && !(gp == 6 && m == 0)) begin $display("not a page step"); $finish; end
		pg = n & 255; sum = 16'h5AA5 + n; bad = 0;
		if (gp == 6) begin bells = bells + 1; bad = (n ^ 24'h5A5A) & 16'hFFFF ^ (n >> 16); end   // (0.53) a ring: its answer
		else if (m == 0) bad = STREAM_PI ? 16'h8000 | 1024 : 1024;
		else if (m == 2 && sf) begin
			// (0.61) streamed: VALID (20) low first, then each new number with VALID high
			spulls = spulls + 1; last = 7; cnt = 0; skip = 0;
			ls = pins; while (ls[20] && ls[17:16] == 2) begin #($urandom_range(60, 110)); ls = pins; end
			ls[17:16] = 2;
			while (ls[17:16] == 2) begin
				#($urandom_range(60, 110));
				if (spulls == 9 && cnt == 700) begin #3000; spulls = spulls + 1; end   // a pause
				v = adv(pins); #($urandom_range(0, 6)); ls = pins;      // (AD read a little before the rest)
				if (ls[17:16] == 2 && ls[20]) begin
					dl = (({ls[19:18], ls[23]} - last) & 7);
					if (dl != 0) begin
						if (dl != 1) skip = 1;
						cnt = cnt + dl; last = {ls[19:18], ls[23]};
						if (cnt <= 2049) sbuf[cnt - 1] = v;
					end
				end
			end
			if (ls[17:16] != 3) begin $display("stream ended without MODE 3"); $finish; end
			for (i = 0; i < 2048; i = i + 1) sum = sum + sbuf[i];
			bad = skip || cnt != 2049 || sum[15:0] != sbuf[2048];
			if (bad) skips = skips + 1;
			else begin pulls = pulls + 1; for (i = 0; i < 2048; i = i + 1) store[pg * 2048 + i] = sbuf[i]; end
		end
		else if (m == 1) begin
			pushes = pushes + 1;
			wait_step; pi_en = pi_en | AD;
			for (i = 0; i < 2049; i = i + 1) begin
				v = i < 2048 ? store[pg * 2048 + i] : sum[15:0];
				sum = sum + v;
				if (i == 5 && n == bad_once) begin v = v ^ 16'h0100; bad_once = -1; end
				pi_drv = (pi_drv & ~AD) | adp(v);
				#40; ackv = ~ackv; pi_drv[24] = ackv; #50;
			end
		end
		else begin
			pulls = pulls + 1;
			for (i = 0; i < 2049; i = i + 1) begin
				wait_step; v = adv(pins);
				if (i < 2048) begin store[pg * 2048 + i] = v; sum = sum + v; end
				else bad = (sum[15:0] != v);
				ack_t;
			end
		end
		while (!(pins[17:16] == 3 && pins[23] != ackv)) #20; #75;
		pi_en = pi_en | AD; pi_drv = (pi_drv & ~AD) | adp(bad); ack_t;
		wait_step; pi_en = pi_en & ~AD; ack_t;
	end
end

// ---- the CPU
task cw(input [31:0] a, input [31:0] v); begin
	@(negedge clk); c_adr = a[31:2]; c_we = 1; c_d = v; c_stb = 1;
	@(posedge clk); while (!c_ack) @(posedge clk);
	@(negedge clk); c_stb = 0;
end endtask
task cr(input [31:0] a, output [31:0] v); begin
	@(negedge clk); c_adr = a[31:2]; c_we = 0; c_stb = 1;
	@(posedge clk); while (!c_ack) @(posedge clk);
	v = c_q; @(negedge clk); c_stb = 0;
end endtask
task rw(input [2:0] a, input [31:0] v); begin @(negedge clk); r_a = a; r_d = v; r_wr = 1; @(negedge clk); r_wr = 0; end endtask
task rr(input [2:0] a, output [31:0] v); begin @(negedge clk); r_a = a; #1 v = r_q; end endtask

integer fails = 0, i, k;
reg [31:0] v, t0;
function [31:0] pat(input integer pg, input integer w); pat = pg * 32'h10001 ^ w * 32'h9E3779B1; endfunction
initial begin
	#100 rst = 0;
	for (i = 0; i < 1048576; i = i + 1) sram[i] = 32'hDEAD0000 | i[15:0];
	#1000 armed = 1;
	rw(0, 32'h0020_0000);                    // the pool at 2 MB
	rw(1, 32'h8000_0004);                    // 4 sets: 16 pages, 64 KB
	v = 4; while (v & 4) begin #1000; rr(0, v); end
	rr(2, v); if (v[10:0] != 1024 || v[21] != STREAM_PI) begin fails = fails + 1; $display("store size %0d", v); end
	$display("on, cleared at %0t", $time);
	// 40 pages written: three words each
	for (i = 0; i < 40; i = i + 1) for (k = 0; k < 1024; k = k + 511) cw(32'h0100_0000 + i * 4096 + k * 4, pat(i, k));
	cw(32'h0010_0000, 32'h12345678);         // a physical word, between
	// read back, in another order
	for (i = 39; i >= 0; i = i - 3) for (k = 0; k < 1024; k = k + 511) begin
		cr(32'h0100_0000 + i * 4096 + k * 4, v);
		if (v != pat(i, k)) begin fails = fails + 1; $display("page %0d word %0d: %h, not %h", i, k, v, pat(i, k)); end
	end
	for (i = 0; i < 40; i = i + 1) begin
		cr(32'h8100_0000 + i * 4096 + 4, v);    // the uncached copy: never written: 0
		if (v != 0) begin fails = fails + 1; $display("page %0d word 1: %h, not 0", i, v); end
	end
	cr(32'h0010_0000, v); if (v != 32'h12345678) begin fails = fails + 1; $display("physical word %h", v); end
	if (sram[20'h3FFFF] != 32'hDEAD_FFFF) begin fails = fails + 1; $display("SRAM outside the pool written"); end
	// (0.56) unpaged CPU accesses going on while register 7's steps use the SRAM
	for (k = 0; k < 6; k = k + 1) begin
		for (i = 0; i < 40; i = i + 1) cw(32'h0100_0000 + i * 4096 + 12, pat(i, 77 + k));   // (all written)
		rw(7, (k & 1 ? 32'h8000_0000 : 32'h4000_0000) | (k * 7 % 40)); v = 4; t0 = 0;
		while (v & 4) begin
			cw(32'h0010_0400 + (t0 % 256) * 4, pat(k, t0));
			cr(32'h0010_0400 + (t0 % 256) * 4, v);
			if (v != pat(k, t0)) begin fails = fails + 1; if (fails < 10) $display("unpaged word %0d during step %0d: %h, not %h", t0, k, v, pat(k, t0)); end
			t0 = t0 + 1; rr(0, v);
		end
		for (i = 0; i < 40; i = i + 1) begin
			cr(32'h0100_0000 + i * 4096 + 12, v);
			if (v != pat(i, 77 + k)) begin fails = fails + 1; if (fails < 10) $display("step %0d: page %0d: %h, not %h", k, i, v, pat(i, 77 + k)); end
		end
		$display("step %0d: %0d unpaged accesses beside it", k, t0 * 2);
	end
	// (0.53) register 7: a written page sent now, the store changed behind it, the page let go and read again; a ring
	cw(32'h0100_0000 + 5 * 4096 + 8, 32'hCAFEF00D);
	k = pulls;
	rw(7, 32'h4000_0000 | 5); v = 4; while (v & 4) begin #500; rr(0, v); end
	if (pulls != k + 1 || store[5 * 2048 + 4] != 16'hF00D) begin fails = fails + 1; $display("page 5 not sent: %0d pulls, %h", pulls - k, store[5 * 2048 + 4]); end
	k = pulls;
	rw(7, 32'h4000_0000 | 5); v = 4; while (v & 4) begin #500; rr(0, v); end
	if (pulls != k) begin fails = fails + 1; $display("a clean page sent again"); end
	store[5 * 2048 + 4] = 16'h1111; store[5 * 2048 + 5] = 16'h2222;
	cr(32'h0100_0000 + 5 * 4096 + 8, v);
	if (v != 32'hCAFEF00D) begin fails = fails + 1; $display("page 5 before letting go: %h", v); end
	rw(7, 32'h8000_0000 | 5); v = 4; while (v & 4) begin #500; rr(0, v); end
	cr(32'h0100_0000 + 5 * 4096 + 8, v);
	if (v != 32'h22221111) begin fails = fails + 1; $display("page 5 after letting go: %h", v); end
	rw(7, 32'h8000_0000 | 200); v = 4; while (v & 4) begin #500; rr(0, v); end      // (not in the pool: nothing)
	rw(7, 32'hC012_3456); v = 4; while (v & 4) begin #500; rr(0, v); end
	rr(7, v); if (v != (((24'h123456 ^ 24'h5A5A) & 16'hFFFF) ^ 16'h12) || bells != 1) begin fails = fails + 1; $display("ring: %h, %0d bells", v, bells); end
	rr(3, v); $display("pages in %0d", v); rr(4, v); $display("pages out %0d", v);
	rr(5, v); $display("bad checksums %0d", v); if (v != 1 + skips) begin fails = fails + 1; $display("  (one was made bad)"); end
	rr(6, v); $display("CPU held %0d us", v / 96);
	rr(0, v); if (v[3]) begin fails = fails + 1; $display("failed"); end
	if (clash) begin fails = fails + 1; $display("both sides drove a pin: %0d clocks", clash); end
	$display("Pi: %0d pushes, %0d pulls (%0d streamed, %0d streamed pages bad)", pushes, pulls, spulls, skips);
	rr(2, v); $display("hold now %0d clocks", v[20:16]);
	if (STREAM_PI && (skips == 0 || spulls < 20)) begin fails = fails + 1; $display("streams not tried"); end
	if (fails) $display("FAILED"); else $display("PASS");
	$finish;
end
initial begin #400_000_000; $display("TIMEOUT"); $finish; end
endmodule
