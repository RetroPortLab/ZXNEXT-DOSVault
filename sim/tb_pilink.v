// next/pi_link.v against a model of pi/pilink.c: the three kinds of run,
// the report, the console UART, and nobody driving AD at the same time.
//   iverilog -g2012 -o tb sim/tb_pilink.v next/pi_link.v && vvp tb
`timescale 1ns/1ps
module tb_pilink;
reg clk = 0; always #10.417 clk = ~clk;          // 48 MHz
reg reset = 1;
reg wr = 0, rd = 0; reg [2:0] a = 0; reg [31:0] d = 0;
wire [31:0] q;
wire [27:0] pi_out, pi_oe;
reg  [27:0] pi_drv = 0, pi_en = 0;              // the Pi's side
wire [27:0] pins;
genvar g;
generate for (g = 0; g < 28; g = g + 1) begin : p
	assign pins[g] = pi_oe[g] ? pi_out[g] : pi_en[g] ? pi_drv[g] : (g == 14 ? 1'b1 : 1'b0);
end endgenerate

pi_link dut(.clk(clk), .reset(reset), .wr(wr), .rd(rd), .a(a), .d(d), .q(q), .pi_in(pins), .pi_out(pi_out), .pi_oe(pi_oe));

integer clash = 0;
always @(posedge clk) if (|(pi_oe & pi_en)) clash = clash + 1;

task w(input [2:0] r, input [31:0] v); begin @(negedge clk); a = r; d = v; wr = 1; @(negedge clk); wr = 0; end endtask
task rr(input [2:0] r, output [31:0] v); begin @(negedge clk); a = r; #1 v = q; end endtask

// ---------------------------------------------------------------- the Pi
localparam AD = 32'h0C003FFF;
function [27:0] adp(input [15:0] v); adp = {v[15:14], 12'd0, v[13:0]}; endfunction
function [15:0] adv(input [27:0] l); adv = {l[27:26], l[13:0]}; endfunction
reg ackv = 0;
integer pi_bad = 0, gap_ns = 0;
reg pi_slow = 0;                                // a Linux pause in the middle of a run
task ack_t; begin #40; ackv = ~ackv; pi_drv[24] = ackv; end endtask
task wait_step; begin while (pins[23] == ackv) #20; #75; end endtask   // a poll is ~75 ns
initial begin : pi
	integer i, n, m, gp, bad; reg [15:0] wv;
	pi_en[24] = 1; pi_en[25] = 1; pi_drv[24] = 0; pi_drv[25] = 0;
	#30000;
	repeat (8) begin pi_drv[25] = 1; #500; pi_drv[25] = 0; #500; end
	pi_drv[25] = 1;
	forever begin
		wait_step; n = adv(pins); ack_t;
		wait_step; n = n | (adv(pins) & 16'hFF) << 16; m = pins[17:16]; gp = pins[20:18]; ack_t;
		bad = 0; wv = 16'h1234;
		if (m == 0) begin
			for (i = 0; i < n; i = i + 1) begin
				wait_step; pi_en = pi_en | AD; pi_drv = (pi_drv & ~AD) | adp(wv); wv = wv + 16'h9E37; ack_t;
			end
		end
		else if (m == 1) begin
			wait_step; pi_en = pi_en | AD;
			for (i = 0; i < n; i = i + 1) begin
				pi_drv = (pi_drv & ~AD) | adp(wv); wv = wv + 16'h9E37;
				#(30 + gp * 25); ackv = ~ackv; pi_drv[24] = ackv; #(30 + gp * 25);
				if (pi_slow && i == n / 2) #20000;
			end
			pi_en = pi_en & ~AD;
		end
		else begin
			for (i = 0; i < n; i = i + 1) begin
				wait_step; if (adv(pins) != wv) bad = bad + 1; wv = wv + 16'h9E37; ack_t;
			end
		end
		// the report
		while (!(pins[17:16] == 3 && pins[23] != ackv)) #20; #75;
		pi_en = pi_en | AD; pi_drv = (pi_drv & ~AD) | adp(bad); ack_t;
		wait_step; pi_en = pi_en & ~AD; ack_t;
	end
end

// ---------------------------------------------------------------- the test
integer fails = 0;
task run(input [1:0] mode, input [2:0] gp, input integer n, input [3:0] push_n);
	reg [31:0] v, clocks, done, longest, errs;
	begin
		w(2, {16'd0, push_n, 4'd9, 4'd9, 4'd3});
		w(3, {n[23:0], 3'd0, gp, mode});
		v = 4; while (v & 4) begin #1000; rr(2, v); end
		rr(4, clocks); rr(5, done); rr(6, longest); rr(7, errs);
		$display("mode %0d gap %0d push_n %0d: %0d words, %0d clocks = %0d ns/word, %0.2f MB/s, longest %0d ns, wrong %0d (FPGA) %0d (Pi), timeout %0d",
			mode, gp, push_n, done, clocks, clocks * 20.833 / (done ? done : 1), done * 2.0 / (clocks * 20.833e-3 + 1e-9),
			longest * 20.833, errs[15:0], errs[31:16], v[3]);
		if (done != n || errs != 0 || v[3]) begin fails = fails + 1; $display("  FAIL"); end
	end
endtask

reg [31:0] v;
initial begin
	#200 reset = 0;
	w(2, 32'h0000_2993);                         // console, link on
	v = 0; while (!(v & 2)) begin #1000; rr(2, v); end
	$display("armed at %0t", $time);
	run(0, 0, 300, 2);
	run(2, 0, 300, 2);
	run(1, 0, 300, 1);
	run(1, 3, 300, 2);
	pi_slow = 1; run(1, 1, 400, 1); pi_slow = 0;
	run(0, 0, 70000, 2);                         // past 16 bits of count
	// console: a byte out, then the Pi sends 'K'
	fork
		begin #100 w(0, 32'h41); end
		begin : tx_check integer k; reg [9:0] s; @(negedge pins[15]); #13020; for (k = 0; k < 8; k = k + 1) begin s[k] = pins[15]; #8680; end
			if (s[7:0] != 8'h41) begin fails = fails + 1; $display("console out wrong: %h", s[7:0]); end end
		begin : rx_send integer k; reg [9:0] s; s = {1'b1, 8'h4B, 1'b0}; pi_en[14] = 1;
			for (k = 0; k < 10; k = k + 1) begin pi_drv[14] = s[k]; #8680; end pi_en[14] = 0; end
	join
	#20000 rr(1, v);
	if (v != 32'h14B) begin fails = fails + 1; $display("console in wrong: %h", v); end
	if (clash) begin fails = fails + 1; $display("both sides drove a pin: %0d clocks", clash); end
	if (fails) $display("FAILED"); else $display("PASS");
	$finish;
end
endmodule
