// NEXTDOSVAULT: next/span_engine.v's depth test (0.47) against a model; (0.54) texels 0
// left out (COUNT bit 18) without the depth test too.
// A memory stands in for sram_arb's engine port (a request taken after a
// random wait, a read's halfword back 3 clocks later, in order).
//   iverilog -g2012 -o tb_spanz sim/tb_spanz.v next/span_engine.v && vvp tb_spanz
// GPL-3.0
`timescale 1ns/1ps
module tb_spanz;

reg clk = 0, rst = 1;
always #5 clk = ~clk;

reg         wr = 0;
reg   [5:0] ra = 0;
reg  [31:0] wd = 0;
wire [31:0] status;
wire        full, busy;
wire        e_stb, e_we;
wire [21:0] e_addr;
wire  [3:0] e_be;
wire [31:0] e_d;
reg         e_take = 0, e_rv = 0;
reg  [15:0] e_q = 0;

span_engine dut(.clk(clk), .rst(rst), .c_wr(wr), .c_ra(ra), .c_wd(wd), .status(status), .c_full(full), .busy(busy),
	.e_stb(e_stb), .e_we(e_we), .e_addr(e_addr), .e_be(e_be), .e_d(e_d), .e_take(e_take), .e_rv(e_rv), .e_q(e_q));

// ---- the memory (64 KB) and the model's copy
localparam MEM = 65536;
reg [7:0] m [0:MEM-1];
reg [7:0] ref_m [0:MEM-1];
reg [15:0] rq [0:15];
reg  [3:0] rq_w = 0, rq_r = 0;
reg  [2:0] rq_age [0:15];
integer seed = 1;
initial if ($value$plusargs("seed=%d", seed)) ;
reg [2:0] wait_n = 0;

always @(posedge clk) begin
	e_take <= 0;
	e_rv   <= 0;
	if (e_stb && !e_take) begin
		if (wait_n != 0) wait_n <= wait_n - 1'd1;
		else begin
			e_take <= 1;
			wait_n <= $random(seed) & 3;
			if (e_we) begin
				if (e_be[0]) m[{e_addr[15:2], 2'd0}] <= e_d[7:0];
				if (e_be[1]) m[{e_addr[15:2], 2'd1}] <= e_d[15:8];
				if (e_be[2]) m[{e_addr[15:2], 2'd2}] <= e_d[23:16];
				if (e_be[3]) m[{e_addr[15:2], 2'd3}] <= e_d[31:24];
			end
			else begin
				rq[rq_w] <= {m[{e_addr[15:1], 1'b1}], m[{e_addr[15:1], 1'b0}]};
				rq_w <= rq_w + 1'd1;
			end
		end
	end
	if (rq_r != rq_w && ($random(seed) & 1)) begin
		e_rv  <= 1;
		e_q   <= rq[rq_r];
		rq_r  <= rq_r + 1'd1;
	end
end

// (as game_sys does: a write waits while the engine says so)
task reg_w(input [5:0] a, input [31:0] v);
	begin
		@(negedge clk); ra = a; wd = v;
		#1 while (full) @(negedge clk);
		wr = 1;
		@(negedge clk); wr = 0;
	end
endtask

// the model of one run
localparam FB = 16'h4000, ZB = 16'h8000, TX = 16'h1000, CM = 16'h2000;
task run(input [15:0] dest, input [31:0] s, input [31:0] ss, input [31:0] t, input [31:0] ts,
         input [31:0] z, input [31:0] zs, input [8:0] n, input cmap, input k0, input ztest,
         input lt, input [23:0] sh, input [23:0] shs);
	integer i, zd, tex, za;
	reg [31:0] cs, ct, cz;
	reg [23:0] cl;
	reg [15:0] zb;
	reg [7:0] p;
	begin
		zd = ZB + 2 * (dest - FB);
		reg_w(0, dest); reg_w(1, TX); reg_w(2, 16); reg_w(3, s); reg_w(4, t); reg_w(5, ss); reg_w(6, ts);
		reg_w(8, cmap || lt ? CM : 0); if (lt) begin reg_w(36, sh); reg_w(37, shs); end reg_w(9, 32'h000F_000F); reg_w(10, 0);
		reg_w(11, zd); reg_w(12, z); reg_w(13, zs);
		while (full) @(negedge clk);
		reg_w(7, {12'd0, lt, k0, ztest, 8'd0, n});
		cs = s; ct = t; cz = z; cl = sh;
		for (i = 0; i < n; i = i + 1) begin
			tex = ref_m[TX + (cs[19:16]) + (ct[19:16]) * 16];
			p = lt ? ref_m[CM + cl[23:16] * 256 + tex] : cmap ? ref_m[CM + tex] : tex;
			za = zd + 2 * i;
			zb = {ref_m[za + 1], ref_m[za]};
			if (!ztest) begin
				if (!k0 || tex != 0) ref_m[dest + i] = p;     // ((0.54) texels 0 left out without the test too)
			end
			else if (cz[31:16] > zb && (!k0 || tex != 0)) begin
				ref_m[dest + i] = p;
				ref_m[za] = cz[23:16];
				ref_m[za + 1] = cz[31:24];
			end
			cs = cs + ss; ct = ct + ts; cz = cz + zs; cl = cl + shs;
		end
	end
endtask

integer i, k, errors = 0, runs = 0;
reg [8:0] n;                 // ((0.73) every third run has a light a pixel, 0 to 15)
reg [15:0] dest;
initial begin
	for (i = 0; i < MEM; i = i + 1) begin
		m[i] = $random(seed);
		if (i >= TX && i < TX + 256 && ($random(seed) & 3) == 0) m[i] = 0;      // some texels seen through
		ref_m[i] = m[i];
	end
	repeat (4) @(negedge clk);
	rst = 0;
	for (k = 0; k < 600; k = k + 1) begin
		n = ($random(seed) & 63) + 1;
		if ((k & 7) == 0) n = ($random(seed) & 255) + 1;
		dest = FB + ($random(seed) & 16'h0FFF);
		run(dest, $random(seed), $random(seed) & 32'h0003FFFF, $random(seed), $random(seed) & 32'h0003FFFF,
		    $random(seed), ($random(seed) & 32'h01FFFFFF) - 32'h00FFFFFF, n, $random(seed) & 1, $random(seed) & 1, (k % 5) != 0,
		    (k % 3) == 1, 24'h040000 + ($random(seed) & 24'h07FFFF), (($random(seed) & 32'sh0007FFFF) - 32'sh0003FFFF) / $signed({1'b0, n}));
		runs = runs + 1;
		if ((k & 15) == 15) while (busy) @(negedge clk);       // (sometimes drained, sometimes queued)
	end
	while (busy) @(negedge clk);
	repeat (8) @(negedge clk);
	for (i = 0; i < MEM; i = i + 1)
		if (m[i] !== ref_m[i]) begin
			if (errors < 10) $display("WRONG at %h: %h, the model %h", i, m[i], ref_m[i]);
			errors = errors + 1;
		end
	if (errors == 0) $display("PASS: %0d runs, the depth test as the model", runs);
	else $display("FAIL: %0d bytes wrong", errors);
	$finish;
end

endmodule
