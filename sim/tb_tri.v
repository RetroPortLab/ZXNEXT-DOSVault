// NEXTDOSVAULT: next/span_engine.v's triangle unit (0.51) against a model, with
// runs from the CPU in between.
// A memory stands in for sram_arb's engine port (a request taken after a
// random wait, a read's halfword back 3 clocks later, in order).
//   iverilog -g2012 -o tb_tri sim/tb_tri.v next/span_engine.v && vvp tb_tri
// GPL-3.0
`timescale 1ns/1ps
module tb_tri;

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
         input [31:0] z, input [31:0] zs, input [8:0] n, input cmap, input k0, input ztest);
	integer i, zd, tex, za;
	reg [31:0] cs, ct, cz;
	reg [15:0] zb;
	reg [7:0] p;
	begin
		zd = ZB + 2 * (dest - FB);
		reg_w(0, dest); reg_w(1, TX); reg_w(2, 16); reg_w(3, s); reg_w(4, t); reg_w(5, ss); reg_w(6, ts);
		reg_w(8, cmap ? CM : 0); reg_w(9, 32'h000F_000F); reg_w(10, 0);
		reg_w(11, zd); reg_w(12, z); reg_w(13, zs);
		while (full) @(negedge clk);
		reg_w(7, {13'd0, k0, ztest, 8'd0, n});
		cs = s; ct = t; cz = z;
		for (i = 0; i < n; i = i + 1) begin
			tex = ref_m[TX + (cs[19:16]) + (ct[19:16]) * 16];
			p = cmap ? ref_m[CM + tex] : tex;
			za = zd + 2 * i;
			zb = {ref_m[za + 1], ref_m[za]};
			if (!ztest) begin if (!k0 || tex != 0) ref_m[dest + i] = p; end      // ((0.54) texels 0 left out without the test too)
			else if (cz[31:16] > zb && (!k0 || tex != 0)) begin
				ref_m[dest + i] = p;
				ref_m[za] = cz[23:16];
				ref_m[za + 1] = cz[31:24];
			end
			cs = cs + ss; ct = ct + ts; cz = cz + zs;
		end
	end
endtask

// the model of a trapezoid from the triangle unit
task trap(input [8:0] y0, input [8:0] rows, input [31:0] xl, input [31:0] dxl, input [31:0] xr, input [31:0] dxr,
         input [31:0] zr, input [31:0] zy, input [31:0] zx, input [31:0] sr, input [31:0] sy, input [31:0] tr, input [31:0] ty,
         input [31:0] ss, input [31:0] ts, input [8:0] cx0, input [8:0] cx1, input cmap, input k0, input ztest);
	integer r, i, x0, x1, mm, dest, zd, tex, za, xi, c0, c1;
	reg [31:0] cl, cr, rz, rs, rt, cs, ct, cz, zs;
	reg [15:0] zb;
	reg [7:0] p;
	begin
		reg_w(1, TX); reg_w(2, 16); reg_w(5, ss); reg_w(6, ts);
		reg_w(8, cmap ? CM : 0); reg_w(9, 32'h000F_000F); reg_w(10, 0);
		reg_w(16, xl); reg_w(17, dxl); reg_w(18, xr); reg_w(19, dxr);
		reg_w(20, zr); reg_w(21, zy); reg_w(22, zx); reg_w(23, sr); reg_w(24, sy); reg_w(25, tr); reg_w(26, ty);
		reg_w(27, {7'd0, cx1, 7'd0, cx0}); reg_w(28, FB); reg_w(29, ZB);
		reg_w(30, {ztest, k0, 5'd0, rows, 7'd0, y0});
		cl = xl; cr = xr; rz = zr; rs = sr; rt = tr; c0 = cx0; c1 = cx1;
		for (r = 0; r < rows; r = r + 1) begin
			xi = $signed(cl + 32'h0000FFFF) >>> 16; x0 = xi < c0 ? c0 : xi > c1 ? c1 : xi;
			xi = $signed(cr + 32'h0000FFFF) >>> 16; x1 = xi < c0 ? c0 : xi > c1 ? c1 : xi;
			if (x1 > x0) begin
				mm = x0 - c0;
				cz = rz + mm * zx; cs = rs + mm * ss; ct = rt + mm * ts;
				cz = {cz[23:0], 8'd0}; zs = {zx[23:0], 8'd0};
				dest = FB + (y0 + r) * 320 + x0;
				zd = ZB + 2 * ((y0 + r) * 320 + x0);
				for (i = 0; i < x1 - x0; i = i + 1) begin
					tex = ref_m[TX + (cs[19:16]) + (ct[19:16]) * 16];
					p = cmap ? ref_m[CM + tex] : tex;
					za = zd + 2 * i;
					zb = {ref_m[za + 1], ref_m[za]};
					if (!ztest) begin if (!k0 || tex != 0) ref_m[dest + i] = p; end      // ((0.54) texels 0 left out without the test too)
					else if (cz[31:16] > zb && (!k0 || tex != 0)) begin
						ref_m[dest + i] = p;
						ref_m[za] = cz[23:16];
						ref_m[za + 1] = cz[31:24];
					end
					cs = cs + ss; ct = ct + ts; cz = cz + zs;
				end
			end
			cl = cl + dxl; cr = cr + dxr; rz = rz + zy; rs = rs + sy; rt = rt + ty;
		end
	end
endtask

// the model of a textured trapezoid
localparam FOGB = 16'h2000;
function [31:0] divuv(input [31:0] a, input [31:0] d, input [31:0] mx);
	reg [63:0] q;
	begin
		if (a[31]) divuv = 0;
		else if (d[31] || d[31:26] != 0 || (a >> 2) >= d) divuv = 32'h3FFFFFF < mx ? 32'h3FFFFFF : mx;
		else begin
			q = ({32'd0, a} << 24) / d;
			divuv = q > mx ? mx : q[31:0];
		end
	end
endfunction
function [31:0] divstep(input [31:0] a, input integer m);
	begin
		if (a[31]) divstep = -((-a) / m);
		else divstep = a / m;
	end
endfunction
task trapt(input [8:0] y0, input [8:0] rows, input [31:0] xl, input [31:0] dxl, input [31:0] xr, input [31:0] dxr,
           input [31:0] zr, input [31:0] zy, input [31:0] zx, input [31:0] sr, input [31:0] sy, input [31:0] tr, input [31:0] ty,
           input [31:0] fr, input [31:0] fy, input [31:0] fx,
           input [31:0] ss, input [31:0] ts, input [8:0] cx0, input [8:0] cx1, input [1:0] ln, input fog, input k0, input ztest);
	integer r, i, x0, x1, mm, xi, c0, c1, len, left, x, m, za, tex, zd, dest;
	reg [31:0] cl, cr, rz, rs, rt, rf, cz, cu, cv, cf, ez, eu, ev, ef, u0, v0, u1, v1, su, sv, zs, pz, ps, pt, cm;
	reg [15:0] zb;
	reg [7:0] p;
	begin
		reg_w(1, TX); reg_w(2, 16); reg_w(5, ss); reg_w(6, ts);
		reg_w(9, 32'h000F_000F); reg_w(10, 0);
		reg_w(16, xl); reg_w(17, dxl); reg_w(18, xr); reg_w(19, dxr);
		reg_w(20, zr); reg_w(21, zy); reg_w(22, zx); reg_w(23, sr); reg_w(24, sy); reg_w(25, tr); reg_w(26, ty);
		reg_w(27, {7'd0, cx1, 7'd0, cx0}); reg_w(28, FB); reg_w(29, ZB);
		reg_w(31, fr); reg_w(32, fy); reg_w(33, fx); reg_w(34, {16'd15, 16'd15}); reg_w(35, FOGB);
		reg_w(30, {ztest, k0, fog, 1'b1, 1'b0, ln, rows, 7'd0, y0});
		len = 16 << ln;
		cl = xl; cr = xr; rz = zr; rs = sr; rt = tr; rf = fr; c0 = cx0; c1 = cx1;
		for (r = 0; r < rows; r = r + 1) begin
			xi = $signed(cl + 32'h0000FFFF) >>> 16; x0 = xi < c0 ? c0 : xi > c1 ? c1 : xi;
			xi = $signed(cr + 32'h0000FFFF) >>> 16; x1 = xi < c0 ? c0 : xi > c1 ? c1 : xi;
			if (x1 > x0) begin
				mm = x0 - c0;
				cz = rz + mm * zx; cu = rs + mm * ss; cv = rt + mm * ts; cf = rf + mm * fx;
				u0 = divuv(cu, cz, 32'h000F0000); v0 = divuv(cv, cz, 32'h000F0000);
				x = x0; left = x1 - x0;
				while (left > 0) begin
					m = left >= len ? len : left;
					ez = cz + m * zx; eu = cu + m * ss; ev = cv + m * ts; ef = cf + m * fx;
					u1 = divuv(eu, ez, 32'h000F0000); v1 = divuv(ev, ez, 32'h000F0000);
					if (m == len) begin su = $signed(u1 - u0) >>> (4 + ln); sv = $signed(v1 - v0) >>> (4 + ln); end
					else begin su = divstep(u1 - u0, m); sv = divstep(v1 - v0, m); end
					cm = (!fog || cf[15:12] == 0) ? 0 : FOGB + cf[15:12] * 2048;
					pz = {cz[23:0], 8'd0}; zs = {zx[23:0], 8'd0}; ps = u0; pt = v0;
					dest = FB + (y0 + r) * 320 + x; zd = ZB + 2 * ((y0 + r) * 320 + x);
					for (i = 0; i < m; i = i + 1) begin
						tex = ref_m[TX + (ps[19:16]) + (pt[19:16]) * 16];
						p = cm ? ref_m[cm + tex] : tex;
						za = zd + 2 * i;
						zb = {ref_m[za + 1], ref_m[za]};
						if (!ztest) begin if (!k0 || tex != 0) ref_m[dest + i] = p; end      // ((0.54) texels 0 left out without the test too)
						else if (pz[31:16] > zb && (!k0 || tex != 0)) begin
							ref_m[dest + i] = p;
							ref_m[za] = pz[23:16];
							ref_m[za + 1] = pz[31:24];
						end
						ps = ps + su; pt = pt + sv; pz = pz + zs;
					end
					x = x + m; left = left - m;
					cz = ez; cu = eu; cv = ev; cf = ef; u0 = u1; v0 = v1;
				end
			end
			cl = cl + dxl; cr = cr + dxr; rz = rz + zy; rs = rs + sy; rt = rt + ty; rf = rf + fy;
		end
	end
endtask

integer i, k, errors = 0, runs = 0, tris = 0, ttris = 0;
reg [31:0] zz, zdx;
reg [8:0] n, y0, rows, cx0, cx1;
reg [15:0] dest;
reg [31:0] xl, xr;
initial begin
	for (i = 0; i < MEM; i = i + 1) begin
		m[i] = $random(seed);
		if (i >= TX && i < TX + 256 && ($random(seed) & 3) == 0) m[i] = 0;      // some texels seen through
		ref_m[i] = m[i];
	end
	repeat (4) @(negedge clk);
	rst = 0;
	for (k = 0; k < 300; k = k + 1) begin
		if ((k % 3) == 0) begin
			n = ($random(seed) & 63) + 1;
			dest = FB + ($random(seed) & 16'h0FFF);
			run(dest, $random(seed), $random(seed) & 32'h0003FFFF, $random(seed), $random(seed) & 32'h0003FFFF,
			    $random(seed), ($random(seed) & 32'h01FFFFFF) - 32'h00FFFFFF, n, $random(seed) & 1, $random(seed) & 1, (k % 5) != 0);
			runs = runs + 1;
		end
		else if ((k % 3) == 1) begin
			y0 = $random(seed) & 31; rows = ($random(seed) & 7) + 1;
			cx0 = $random(seed) & 31; cx1 = 280 + ($random(seed) & 31);
			xl = ($random(seed) % 360) << 16 | ($random(seed) & 16'hFFFF);
			xr = xl + (($random(seed) & 255) << 16) + ($random(seed) & 16'hFFFF);
			if ((k & 7) == 1) xl = xl - (400 << 16);       // (off the left)
			trap(y0, rows, xl - 32'h8000, ($random(seed) % 4) << 16 | ($random(seed) & 16'hFFFF), xr - 32'h8000, ($random(seed) % 4) << 16 | ($random(seed) & 16'hFFFF),
			    $random(seed) & 32'h00FFFFFF, ($random(seed) & 32'h0003FFFF) - 32'h0001FFFF, ($random(seed) & 32'h0001FFFF) - 32'h0000FFFF,
			    $random(seed), $random(seed) & 32'h000FFFFF, $random(seed), $random(seed) & 32'h000FFFFF,
			    $random(seed) & 32'h0003FFFF, $random(seed) & 32'h0003FFFF, cx0, cx1, $random(seed) & 1, $random(seed) & 1, (k % 7) != 0);
			tris = tris + 1;
		end
		if ((k % 3) == 2) begin
			// a textured one: u, v (texels) = S, T x 2^8 / Z, kept within 0-15
			y0 = $random(seed) & 31; rows = ($random(seed) & 7) + 1;
			cx0 = $random(seed) & 31; cx1 = 280 + ($random(seed) & 31);
			xl = ($random(seed) % 300) << 16 | ($random(seed) & 16'hFFFF);
			xr = xl + (($random(seed) & 255) << 16) + ($random(seed) & 16'hFFFF);
			zz = 32'h00100000 + ($random(seed) & 32'h003FFFFF);
			zdx = ($random(seed) & 32'h00000FFF) - 32'h7FF;
			trapt(y0, rows, xl - 32'h8000, ($random(seed) % 4) << 16 | ($random(seed) & 16'hFFFF), xr - 32'h8000, ($random(seed) % 4) << 16 | ($random(seed) & 16'hFFFF),
			      zz - zdx * cx0, ($random(seed) & 32'h0003FFFF) - 32'h0001FFFF, zdx,
			      ($random(seed) & 32'h000FFFFF) - zdx * cx0, $random(seed) & 32'h00003FFF, ($random(seed) & 32'h000FFFFF), $random(seed) & 32'h00003FFF,
			      $random(seed) & 32'h00003FFF, $random(seed) & 32'h000000FF, $random(seed) & 32'h0000003F,
			      ($random(seed) & 32'h00000FFF) - 32'h7FF, ($random(seed) & 32'h00000FFF) - 32'h7FF, cx0, cx1, {$random(seed)} % 3, $random(seed) & 1, $random(seed) & 1, (k % 7) != 0);
			ttris = ttris + 1;
		end
		if ((k & 15) == 15) while (busy) @(negedge clk);
	end
	while (busy) @(negedge clk);
	repeat (8) @(negedge clk);
	for (i = 0; i < MEM; i = i + 1)
		if (m[i] !== ref_m[i]) begin
			if (errors < 10) $display("WRONG at %h: %h, the model %h", i, m[i], ref_m[i]);
			errors = errors + 1;
		end
	if (errors == 0) $display("PASS: %0d trapezoids, %0d textured, and %0d runs, as the model", tris, ttris, runs);
	else $display("FAIL: %0d bytes wrong", errors);
	$finish;
end

endmodule
