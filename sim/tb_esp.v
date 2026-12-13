// NEXTDOSVAULT: next/esp_uart.v, its line joined to itself: bytes there and back at
// three speeds, a byte with no stop bit, and more than it has room for
//   xvlog esp_uart.v tb_esp.v; xelab tb_esp -s esp; xsim esp -R
// GPL-3.0
`timescale 1ns/1ps
module tb_esp;
reg clk = 0, clk_sys = 0, rst = 1, run = 0, wr = 0, rd = 0, force_rx = 1, loop = 1;
reg [31:0] d = 0;
wire [31:0] q;
wire tx, cts_n, reset;
always #5.208 clk = ~clk;
always @(posedge clk) clk_sys <= ~clk_sys;
esp_uart dut (.clk(clk), .clk_sys(clk_sys), .rst(rst), .run(run), .wr(wr), .rd(rd), .d(d), .q(q), .tx(tx), .rx(loop ? tx : force_rx), .cts_n(cts_n), .reset(reset));
integer bad = 0, i, k, got, t0;
task put(input [31:0] v); begin @(posedge clk); #1 d = v; wr = 1; @(posedge clk); #1 wr = 0; repeat (3) @(posedge clk); end endtask
task get(output [31:0] v); begin @(posedge clk); #1 rd = 1; #1 v = q; @(posedge clk); #1 rd = 0; repeat (3) @(posedge clk); end endtask
reg [31:0] v;
task run_at(input [15:0] dv, input integer n);
	begin
		put({16'h8000, dv});
		t0 = $time;
		for (i = 0; i < n; i = i + 1) put(i * 37 + 5 & 255);
		got = 0;
		while (got < n && $time - t0 < 400000000) begin
			get(v);
			if (v[8]) begin if (v[7:0] !== ((got * 37 + 5) & 255)) begin bad = bad + 1; if (bad < 9) $display("byte %0d: %h", got, v); end got = got + 1; end
			if (v[10]) begin bad = bad + 1; $display("lost"); end
		end
		if (got != n) bad = bad + 1;
		$display("divider %0d: %0d of %0d bytes, %0d ns a byte", dv, got, n, ($time - t0) / n);
		repeat (20 * (dv + 1)) @(posedge clk);
		get(v); if (v[11]) begin bad = bad + 1; $display("still busy"); end
	end
endtask
initial begin
	#1 if (reset !== 1) begin bad = bad + 1; $display("the module runs at power-on"); end
	repeat (10) @(posedge clk); rst = 0; run = 1; repeat (10) @(posedge clk);
	if (reset !== 1) begin bad = bad + 1; $display("the module runs before it is asked for"); end
	put(32'hC0000000); if (reset !== 0) begin bad = bad + 1; $display("the module stays in reset"); end
	get(v); if (v[31:8] !== 24'h80) begin bad = bad + 1; $display("at rest: %h", v); end
	if (tx !== 1 || cts_n !== 0) begin bad = bad + 1; $display("lines"); end
	run_at(416, 60);
	run_at(51, 700);
	run_at(23, 2000);
	// a spike, a break, then a good byte
	loop = 0; put({16'h8000, 16'd51});
	force_rx = 0; #200 force_rx = 1; #20000;
	force_rx = 0; #30000 force_rx = 1; #5000;
	get(v); if (v[8]) begin bad = bad + 1; $display("a byte out of noise: %h", v); end
	force_rx = 0; #1083; for (k = 0; k < 8; k = k + 1) begin force_rx = (8'hA6 >> k) & 1; #1083; end force_rx = 1; #3000;
	get(v); if (v[8:0] !== 9'h1A6) begin bad = bad + 1; $display("after noise: %h", v); end
	// too many
	loop = 1; put({16'h8000, 16'd3});
	for (i = 0; i < 2400; i = i + 1) begin put(i & 255); repeat (90) @(posedge clk); end
	if (cts_n !== 1) begin bad = bad + 1; $display("cts_n"); end
	get(v); if (!v[10] || v[7:0] !== 0) begin bad = bad + 1; $display("overflow: %h", v); end
	got = 1; get(v); while (v[8]) begin got = got + 1; get(v); end
	$display("kept %0d of 2400", got);
	if (got != 2047) bad = bad + 1;
	rst = 1; repeat (4) @(posedge clk); if (reset !== 1) begin bad = bad + 1; $display("the module runs on after the game"); end
	if (bad) $display("FAILED"); else $display("PASSED");
	$finish;
end
endmodule