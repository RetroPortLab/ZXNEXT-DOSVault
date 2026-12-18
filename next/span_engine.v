// NEXTDOSVAULT: the span engine (v0.26).  It draws a run of texture-mapped
// pixels into the SRAM while the game CPU goes on: for each pixel
//
//     *dest++ = tex[(s >> 16) + (t >> 16) * width];   s += sstep;  t += tstep;
//
// which is the inner loop of Quake's span drawing (and of most span and
// column drawers, with the right steps).  The game writes the registers, and
// writing COUNT queues the run (16 can wait); DEST then moves on by COUNT, so
// the next run of a line needs no new DEST.  Everything is on clk_mem.
//
// Registers (0xF000_0000, 32 bits each, write):
//   0x00 DEST   byte address in the SRAM          0x10 T      16.16
//   0x04 TEX    byte address of the texture       0x14 SSTEP  16.16
//   0x08 WIDTH  the texture's line, bytes         0x18 TSTEP  16.16
//   0x0C S      16.16                             0x1C COUNT  pixels (1-511): queues the run
//
//   (0.36, for the Doom family's columns and floors)
//   0x20 CMAP   byte address of a 256-byte colour map: each texel goes through it (0: none)
//   0x24 MASK   [15:0] the mask of S's whole part, [27:16] T's (both all ones at the start)
//   0x28 STRIDE 0: the pixels go along (as before); else the bytes from one pixel to the
//               next, one byte written each (a column down the screen)
//   so a pixel is  p = tex[((s >> 16) & smask) + ((t >> 16) & tmask) * width];
//                  if (CMAP) p = cmap[p];  *dest = p;  dest += STRIDE ? STRIDE : 1
//
//   (0.47, for polygon renderers with a z-buffer: Fade to Black)
//   0x2C ZDEST  byte address of the first pixel's depth (16 bits each, at 2 x the
//               pixel's offset from an 8-byte aligned buffer: ZDEST[2:0] = DEST[1:0] x 2)
//   0x30 Z      16.16: the first pixel's depth (bigger is nearer)
//   0x34 ZSTEP  16.16
//   COUNT bit 17: the depth test: a pixel is drawn, and its depth written, only
//   where Z's whole part is above the buffer's; ZDEST then moves on by 2 x COUNT.
//   COUNT bit 18: texels 0 are not drawn (seen through), before CMAP.
//   Status bit 11: these are there.
//
// COUNT bit 16 (0.29) is the depth mode: 16-bit pixels, each S's whole part
// (*dest16++ = s >> 16; s += sstep), with no texture read: Quake's z-buffer.
// Read (any): [31:16] "SP", [10] CMAP, MASK and STRIDE are there (0.36), [9] the depth mode is there (0.29), [8] busy (a run waits or is being drawn), [4:0]
// room in the queue.  A COUNT write with no room waits until there is.
//
// The pixels go out a 32-bit word at a time (one to four bytes of it), the
// texels come in a byte at a time, through sram_arb's fourth port, which
// waits behind the CPU's own.  The CPU's data cache does not see these
// writes: a game flushes it (ng_cache_flush) once the engine is idle, before
// it reads what the engine drew.
//
// GPL-3.0

module span_engine
(
	input             clk,
	input             rst,

	input             wr,
	input       [5:0] ra,            // (0.51: 6 bits, the triangle unit's registers are 16-35)
	input      [31:0] wd,
	output     [31:0] status,
	output            full,
	output            busy,

	// sram_arb's engine port
	output reg        e_stb = 0,
	output reg        e_we = 0,
	output reg [21:0] e_addr = 0,
	output reg  [3:0] e_be = 0,
	output reg [31:0] e_d = 0,
	input             e_take,        // the request was taken (a write is then done for us)
	input             e_rv,          // a read's halfword is back (in order)
	input      [15:0] e_q
);

// ---- the registers, and the queue
reg [21:0] r_dest = 0, r_tex = 0;
reg [11:0] r_width = 0;
reg [31:0] r_s = 0, r_t = 0, r_ss = 0, r_ts = 0;
reg [21:0] r_cm = 0;
reg [15:0] r_sm = 16'hFFFF;
reg [11:0] r_tm = 12'hFFF, r_stride = 0;
reg [21:0] r_zd = 0;                  // (0.47)
reg [31:0] r_z = 0, r_zs = 0;

localparam QW = 22 + 32 + 32 + 2 + 22 + 16 + 12 + 12 + 1 + 22 + 22 + 12 + 32 * 4 + 9;
(* ram_style = "distributed" *) reg [QW-1:0] q [0:15];
reg  [4:0] q_wp = 0, q_rp = 0;
wire [4:0] q_n = q_wp - q_rp;
wire qfull = (q_n == 5'd16);
wire gen_busy;                        // (0.51) the triangle unit is making runs
wire gpush;
wire [QW-1:0] g_entry;
// a write waits: COUNT while the queue is full, any while the triangle unit works
assign full = gen_busy || (ra == 6'd7 && qfull);
wire push = wr && ra == 6'd7 && !qfull && wd[8:0] != 9'd0;
wire [21:0] run_len = wd[16] ? {12'd0, wd[8:0], 1'b0} : (r_stride != 0) ? wd[8:0] * r_stride : {13'd0, wd[8:0]};

always @(posedge clk) begin
	if (wr) case (ra)
		6'd0: r_dest  <= wd[21:0];
		6'd1: r_tex   <= wd[21:0];
		6'd2: r_width <= wd[11:0];
		6'd3: r_s     <= wd;
		6'd4: r_t     <= wd;
		6'd5: r_ss    <= wd;
		6'd6: r_ts    <= wd;
		6'd7: if (!qfull) r_dest <= r_dest + run_len;
		6'd8: r_cm    <= wd[21:0];
		6'd9: begin r_sm <= wd[15:0]; r_tm <= wd[27:16]; end
		6'd10: r_stride <= wd[11:0];
		6'd11: r_zd   <= wd[21:0];
		6'd12: r_z    <= wd;
		6'd13: r_zs   <= wd;
		default: ;
	endcase
	if (push && wd[17]) r_zd <= r_zd + {12'd0, wd[8:0], 1'b0};
	if (push) begin
		q[q_wp[3:0]] <= {r_zd, r_z, r_zs, wd[18:17], r_cm, r_sm, r_tm, r_stride, wd[16], r_dest, r_tex, r_width, r_s, r_t, r_ss, r_ts, wd[8:0]};
		q_wp <= q_wp + 1'd1;
	end
	else if (gpush) begin
		q[q_wp[3:0]] <= g_entry;
		q_wp <= q_wp + 1'd1;
	end
	if (rst) begin q_wp <= 0; r_cm <= 0; r_sm <= 16'hFFFF; r_tm <= 12'hFFF; r_stride <= 0; end
end
wire [QW-1:0] q_out = q[q_rp[3:0]];

// ---- drawing
localparam S_IDLE = 4'd0, S_GROUP = 4'd1, S_ADDR = 4'd2, S_ISSUE = 4'd3, S_WAIT = 4'd4, S_WRITE = 4'd5, S_ZFILL = 4'd6,
           S_CISSUE = 4'd7, S_BYTE = 4'd8, S_BWRITE = 4'd9;
localparam S_ZISSUE = 4'd10, S_ZWAIT = 4'd11, S_ZW0 = 4'd12, S_ZW1 = 4'd13, S_NEXT = 4'd14;
reg  [3:0] st = S_IDLE;
reg [21:0] c_zd = 0;                  // (0.47) the depth test
reg [31:0] c_zz = 0, c_zs = 0, z_acc = 0;
reg        c_zt = 0, c_k0 = 0;
reg [15:0] z_new [0:3];               // by lane: the depths this group would write
reg  [3:0] z_ok = 0;                  // by lane: nearer than the buffer
reg  [3:0] t_nz = 0;                  // by lane: the texel is not 0
reg        g_zph = 0;                 // the reads coming back are depths
reg [21:0] c_cm = 0;                  // (0.36)
reg [15:0] c_sm = 0;
reg [11:0] c_tm = 0, c_stride = 0;
reg        g_cmp = 0;                 // the texels went through the colour map
reg [21:0] b_addr = 0;                // a column's next byte
reg [21:0] c_dest = 0, c_tex = 0;
reg [11:0] c_width = 0;
reg [31:0] c_s = 0, c_t = 0, c_ss = 0, c_ts = 0;
reg  [8:0] c_n = 0;
reg        c_z = 0;                   // the depth mode

reg  [2:0] g_k = 0;                   // pixels in this word: 1 to 4
reg  [1:0] g_lane = 0;                // the first one's byte in the word
reg  [2:0] g_iss = 0, g_ret = 0;
reg  [3:0] g_hi = 0;                  // each read's byte: the halfword's high one
reg [31:0] g_d = 0;
reg  [3:0] g_be = 0;
reg [21:0] row = 0;                   // (t >> 16) * width

wire [2:0] room = 3'd4 - {1'b0, c_dest[1:0]};
wire [31:0] zs1 = c_s + c_ss;
wire [2:0] g_k_new = (c_n < {6'd0, room}) ? c_n[2:0] : room;
wire [2:0] g_k_col = (c_n < 9'd4) ? c_n[2:0] : 3'd4;     // a column: up to 4 pixels, each its own word
wire [7:0] lane_byte = (g_lane + g_iss[1:0]) == 2'd0 ? g_d[7:0] : (g_lane + g_iss[1:0]) == 2'd1 ? g_d[15:8]
                     : (g_lane + g_iss[1:0]) == 2'd2 ? g_d[23:16] : g_d[31:24];
wire [7:0] out_byte = g_iss[1:0] == 2'd0 ? g_d[7:0] : g_iss[1:0] == 2'd1 ? g_d[15:8] : g_iss[1:0] == 2'd2 ? g_d[23:16] : g_d[31:24];

assign busy   = (q_n != 0) || (st != S_IDLE) || gen_busy;
assign status = {16'h5350, 3'd0, 1'b1, 1'b1, 1'b1, 1'b1, busy, 3'd0, 5'd16 - q_n};    // [11]: the depth test (0.47)    // [9]: the depth mode is there (0.29), [10] CMAP/MASK/STRIDE (0.36)

// a step times the group's pixels (1 to 4), without a multiplier
function [31:0] times_k(input [31:0] v);
	case (g_k)
		3'd1: times_k = v;
		3'd2: times_k = {v[30:0], 1'b0};
		3'd3: times_k = v + {v[30:0], 1'b0};
		default: times_k = {v[29:0], 2'b00};
	endcase
endfunction

// the returning texels
wire [1:0] ret_lane = g_lane + g_ret[1:0];
wire [7:0] texel = g_hi[g_ret[1:0]] ? e_q[15:8] : e_q[7:0];

always @(posedge clk) begin
	if (e_rv && st != S_IDLE && g_zph) begin
		// (0.47) a depth: is the new one nearer?
		z_ok[ret_lane] <= z_new[ret_lane] > e_q;
		g_ret <= g_ret + 1'd1;
	end
	else if (e_rv && st != S_IDLE) begin
		if (!g_cmp) t_nz[ret_lane] <= texel != 8'd0;
		case (ret_lane)
			2'd0: g_d[7:0]   <= texel;
			2'd1: g_d[15:8]  <= texel;
			2'd2: g_d[23:16] <= texel;
			2'd3: g_d[31:24] <= texel;
		endcase
		g_ret <= g_ret + 1'd1;
	end

	case (st)
		S_IDLE: if (q_n != 0) begin
			{c_zd, c_zz, c_zs, c_k0, c_zt, c_cm, c_sm, c_tm, c_stride, c_z, c_dest, c_tex, c_width, c_s, c_t, c_ss, c_ts, c_n} <= q_out;
			q_rp <= q_rp + 1'd1;
			st   <= S_GROUP;
		end
		S_GROUP: if (c_n == 0) st <= S_IDLE;
		else if (c_z) begin
			g_k <= (!c_dest[1] && c_n != 9'd1) ? 3'd2 : 3'd1;
			st  <= S_ZFILL;
		end
		else begin
			g_k    <= (c_stride != 0) ? g_k_col : g_k_new;
			g_lane <= (c_stride != 0) ? 2'd0 : c_dest[1:0];
			g_iss  <= 0;
			g_ret  <= 0;
			g_be   <= 4'd0;
			g_cmp  <= 0;
			z_ok   <= 4'd0;
			t_nz   <= 4'd0;
			z_acc  <= c_zz;
			g_zph  <= c_zt;
			st     <= c_zt ? S_ZISSUE : S_ADDR;
		end
		S_ZISSUE: begin
			// (0.47) the group's depths from the buffer, one halfword each
			if (!e_stb) begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= c_zd + {18'd0, g_iss, 1'b0};
				z_new[g_lane + g_iss[1:0]] <= z_acc[31:16];
			end
			else if (e_take) begin
				e_stb <= 0;
				z_acc <= z_acc + c_zs;
				g_iss <= g_iss + 1'd1;
				if (g_iss + 1'd1 == g_k) st <= S_ZWAIT;
			end
		end
		S_ZWAIT: if (g_ret == g_k) begin
			g_zph <= 0;
			g_iss <= 0;
			g_ret <= 0;
			if (z_ok == 4'd0) begin
				// all behind: no texels, nothing written
				c_s <= c_s + times_k(c_ss);
				c_t <= c_t + times_k(c_ts);
				st  <= S_NEXT;
			end
			else st <= S_ADDR;
		end
		S_ZFILL: begin
			// one or two 16-bit pixels: this word's
			e_stb  <= 1;
			e_we   <= 1;
			e_addr <= c_dest;
			if (g_k == 3'd2) begin
				e_be  <= 4'b1111;
				e_d   <= {zs1[31:16], c_s[31:16]};
				c_s   <= zs1 + c_ss;
			end
			else begin
				e_be  <= c_dest[1] ? 4'b1100 : 4'b0011;
				e_d   <= {c_s[31:16], c_s[31:16]};
				c_s   <= zs1;
			end
			st <= S_WRITE;
		end
		S_ADDR: begin
			row <= (c_t[27:16] & c_tm) * c_width;
			st  <= S_ISSUE;
		end
		S_ISSUE: begin
			if (!e_stb) begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= c_tex + {6'd0, c_s[31:16] & c_sm} + row;
			end
			else if (e_take) begin
				e_stb <= 0;
				g_hi[g_iss[1:0]] <= e_addr[0];
				g_be[g_lane + g_iss[1:0]] <= 1'b1;
				c_s   <= c_s + c_ss;
				c_t   <= c_t + c_ts;
				g_iss <= g_iss + 1'd1;
				st    <= (g_iss + 1'd1 == g_k) ? S_WAIT : S_ADDR;
			end
		end
		S_WAIT: if (g_ret == g_k) begin
			if (c_cm != 0 && !g_cmp) begin
				// (0.36) each texel through the colour map
				g_cmp <= 1;
				g_iss <= 0;
				g_ret <= 0;
				st    <= S_CISSUE;
			end
			else if (c_stride != 0) begin
				g_iss  <= 0;
				b_addr <= c_dest;
				st     <= S_BYTE;
			end
			else if (c_zt && (g_be & z_ok & (c_k0 ? t_nz : 4'b1111)) == 4'd0) st <= S_NEXT;
			else begin
				e_stb  <= 1;
				e_we   <= 1;
				e_addr <= c_dest;
				e_be   <= c_zt ? (g_be & z_ok & (c_k0 ? t_nz : 4'b1111)) : g_be;
				e_d    <= g_d;
				st     <= S_WRITE;
			end
		end
		S_CISSUE: begin
			if (!e_stb) begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= c_cm + {14'd0, lane_byte};
			end
			else if (e_take) begin
				e_stb <= 0;
				g_hi[g_iss[1:0]] <= e_addr[0];
				g_iss <= g_iss + 1'd1;
				if (g_iss + 1'd1 == g_k) st <= S_WAIT;
			end
		end
		S_BYTE: begin
			// a column's pixels: one byte each, STRIDE apart
			e_stb  <= 1;
			e_we   <= 1;
			e_addr <= b_addr;
			e_be   <= 4'b0001 << b_addr[1:0];
			e_d    <= {4{out_byte}};
			st     <= S_BWRITE;
		end
		S_BWRITE: if (e_take) begin
			e_stb  <= 0;
			b_addr <= b_addr + {10'd0, c_stride};
			g_iss  <= g_iss + 1'd1;
			if (g_iss + 1'd1 == g_k) begin
				c_dest <= b_addr + {10'd0, c_stride};
				c_n    <= c_n - g_k;
				st     <= S_GROUP;
			end
			else st <= S_BYTE;
		end
		S_WRITE: if (e_take) begin
			e_stb  <= 0;
			if (c_zt) st <= S_NEXT;
			else begin
				c_dest <= c_dest + (c_z ? {g_k, 1'b0} : {1'b0, g_k});
				c_n    <= c_n - g_k;
				st     <= S_GROUP;
			end
		end
		S_NEXT: begin
			// (0.47) the depths of the pixels drawn: lanes 0 and 1, then 2 and 3
			z_ok <= g_be & z_ok & (c_k0 ? t_nz : 4'b1111);
			st   <= S_ZW0;
		end
		S_ZW0: begin
			if (!e_stb) begin
				if (z_ok[1:0] == 2'd0) st <= S_ZW1;
				else begin
					e_stb  <= 1;
					e_we   <= 1;
					e_addr <= {c_zd[21:3], 3'd0};
					e_be   <= {{2{z_ok[1]}}, {2{z_ok[0]}}};
					e_d    <= {z_new[1], z_new[0]};
				end
			end
			else if (e_take) begin
				e_stb <= 0;
				st    <= S_ZW1;
			end
		end
		S_ZW1: begin
			if (!e_stb && z_ok[3:2] != 2'd0) begin
				e_stb  <= 1;
				e_we   <= 1;
				e_addr <= {c_zd[21:3], 3'd4};
				e_be   <= {{2{z_ok[3]}}, {2{z_ok[2]}}};
				e_d    <= {z_new[3], z_new[2]};
			end
			else if (!e_stb || e_take) begin
				e_stb  <= 0;
				c_dest <= c_dest + {1'b0, g_k};
				c_zd   <= c_zd + {g_k, 1'b0};
				c_zz   <= z_acc;
				c_n    <= c_n - g_k;
				st     <= S_GROUP;
			end
		end
		default: st <= S_IDLE;
	endcase

	if (rst) begin st <= S_IDLE; q_rp <= 0; e_stb <= 0; end
end

// ---- (0.51) the triangle unit: a triangle's rows (a trapezoid: two straight
// edges), each made into runs with the depth test and put in the queue, as if
// the CPU had written them.
//
//   16 XL  the left edge's x on the first row, 16.16, less a half (the first
//          pixel is ceil(XL))        17 DXL  its step a row
//   18 XR  the right edge, the same (the run ends before ceil(XR))  19 DXR
//   20 ZR  depth (24.8, bigger is nearer) at the centre of pixel CX0 of the first row
//   21 ZY  its step a row            22 ZX  its step a pixel
//   23 SR  S at pixel CX0 of the first row, 24 SY its step a row (SSTEP a pixel)
//   25 TR, 26 TY: T the same (TSTEP a pixel)
//   27 CLIP [8:0] CX0, the first pixel drawn, [24:16] CX1, the end (one after the last)
//   28 FB   the picture's byte address (320 a row)   29 ZB the depths' (2 x 320 a row,
//           8-byte aligned, as is FB; ZDEST then follows from them)
//   30 GO   [8:0] the first row, [24:16] rows: starts.  [31] the depth test,
//           [30] texels 0 not drawn (as COUNT's bits 17 and 18), [28] textured,
//           [29] fogged, [26:25] the textured runs' length: 16 << n pixels
//   31 FR  fog (20.12) at pixel CX0 of the first row, 32 FY a row, 33 FX a pixel
//   34 UVMAX [15:0] the texture's last column, [31:16] its last row
//   35 FOGB  the colour table of fog step 0 (step f's is 2048 x f further; 0: none)
// Plain and shaded: the texel at S, T (16.16; a colour table), each linear.
// Textured: S and T are u/w and v/w (scaled as the depth: u = S x 2^24 / Z, in
// 16.16, kept in the texture), worked out at both ends of each run of 16 << n
// pixels, and stepped between them; the run's colour table is the fog step's
// at its start.
// TEX, WIDTH, CMAP (plain/shaded), MASK, SSTEP and TSTEP are used as they are.
// Any write waits while the unit works (status bit 12: the unit is there).
reg [31:0] t_xl = 0, t_dxl = 0, t_xr = 0, t_dxr = 0;
reg [31:0] t_zr = 0, t_zy = 0, t_zx = 0, t_sr = 0, t_sy = 0, t_tr = 0, t_ty = 0;
reg [31:0] t_fr = 0, t_fy = 0, t_fx = 0;
reg [15:0] t_umax = 0, t_vmax = 0;
reg [21:0] t_fogb = 0;
reg  [8:0] t_cx0 = 0, t_cx1 = 0;
reg [21:0] t_fb = 0, t_zb = 0;
reg  [8:0] t_rows = 0;
reg [16:0] t_row = 0;                 // the row's first pixel: y x 320
reg        t_zt = 0, t_k0 = 0, t_tx = 0, t_fg = 0;
reg  [1:0] t_ln = 0;                  // textured runs: 16 << t_ln pixels
localparam G_IDLE = 4'd0, G_ROW = 4'd1, G_MUL = 4'd2, G_PUSH = 4'd3, G_STEP = 4'd4,
           G_U0 = 4'd5, G_V0 = 4'd6, G_CH = 4'd7, G_CMUL = 4'd8, G_U1 = 4'd9, G_V1 = 4'd10,
           G_SU = 4'd11, G_SV = 4'd12, G_TPUSH = 4'd13, G_DIV = 4'd14;
reg  [3:0] gs = G_IDLE, gr_ret = G_IDLE;
reg  [8:0] g_x0 = 0, g_n = 0, g_m = 0;
reg [31:0] g_z = 0, g_s = 0, g_t = 0, g_f = 0, g_dz = 0, g_ds = 0, g_dt = 0, g_df = 0;
assign gen_busy = (gs != G_IDLE);

// a textured row's runs: where the run is (tc_x, tc_left to go), its ends' values
reg  [8:0] tc_x = 0, tc_left = 0;
reg  [6:0] tc_m = 0;                   // this run's pixels
reg  [6:0] tc_mm = 0;                  // (the run's pixels, a bit at a time)
reg [31:0] tc_z = 0, tc_u = 0, tc_v = 0, tc_f = 0;            // at the run's start (z, u/w, v/w, fog)
reg [31:0] te_z = 0, te_u = 0, te_v = 0, te_f = 0;            // at its end
reg [31:0] tk_z = 0, tk_u = 0, tk_v = 0, tk_f = 0;            // (the steps, doubled a bit at a time)
reg [31:0] u0 = 0, v0 = 0, u1 = 0, v1 = 0, su = 0, sv = 0; // u, v (16.16) at the ends; the steps

// the divider: u = A x 2^24 / D (kept to 0..MAX), or a step = A / D (signed), 26 bits a clock each
reg        dv_m = 0;                  // the step's kind
reg        dv_neg = 0;
reg [25:0] dv_rem = 0, dv_d = 0, dv_bits = 0, dv_q = 0;
reg  [4:0] dv_n = 0;
reg [31:0] dv_max = 0;
wire [26:0] dv_try = {dv_rem, dv_bits[25]} - {1'b0, dv_d};
wire [31:0] dv_res = dv_m ? (dv_neg ? -{6'd0, dv_q} : {6'd0, dv_q}) : ({6'd0, dv_q} > dv_max ? dv_max : {6'd0, dv_q});

// ceil of the edges, kept to CX0..CX1
wire [31:0] xl_c = t_xl + 32'h0000FFFF, xr_c = t_xr + 32'h0000FFFF;
wire signed [15:0] xl_i = xl_c[31:16], xr_i = xr_c[31:16];
wire signed [15:0] cx0_s = {7'd0, t_cx0}, cx1_s = {7'd0, t_cx1};
wire [8:0] x0c = (xl_i < cx0_s) ? t_cx0 : (xl_i > cx1_s) ? t_cx1 : xl_i[8:0];
wire [8:0] x1c = (xr_i < cx0_s) ? t_cx0 : (xr_i > cx1_s) ? t_cx1 : xr_i[8:0];
wire [6:0] t_len = 7'd16 << t_ln;
wire [3:0] t_sh = 4'd4 + {2'd0, t_ln};
wire       tc_full = ({2'd0, tc_left} >= {4'd0, t_len});
wire [31:0] du_full = $signed(u1 - u0) >>> t_sh, dv_full = $signed(v1 - v0) >>> t_sh;
wire [3:0]  tc_fr = tc_f[15:12];

// start the divider: A x 2^24 / D (a u or v), else A / D (a step)
task div_uv(input [31:0] a, input [31:0] d, input [31:0] mx, input [3:0] ret);
	begin
		dv_m   <= 0;
		dv_max <= mx;
		dv_q   <= 0;
		dv_n   <= 5'd26;
		gr_ret  <= ret;
		if (a[31]) begin                                    // (left of the texture)
			dv_n <= 0; dv_rem <= 0; dv_d <= 26'd1; dv_bits <= 0;
		end
		else if (d[31] || {2'd0, a[31:2]} >= {6'd0, d[25:0]} || d[31:26] != 6'd0) begin   // (past it, or a depth out of range)
			dv_n <= 0; dv_q <= 26'h3FFFFFF; dv_rem <= 0; dv_d <= 26'd1; dv_bits <= 0;
		end
		else begin
			dv_rem  <= a[27:2];
			dv_d    <= d[25:0];
			dv_bits <= {a[1:0], 24'd0};
		end
		gs <= G_DIV;
	end
endtask
task div_step(input [31:0] a, input [6:0] d, input [3:0] ret);
	begin
		dv_m    <= 1;
		dv_neg  <= a[31];
		dv_q    <= 0;
		dv_n    <= 5'd26;
		dv_rem  <= 0;
		dv_d    <= {19'd0, d};
		dv_bits <= a[31] ? (-a) : a;
		gr_ret   <= ret;
		gs      <= G_DIV;
	end
endtask

always @(posedge clk) begin
	if (wr) case (ra)
		6'd16: t_xl  <= wd;
		6'd17: t_dxl <= wd;
		6'd18: t_xr  <= wd;
		6'd19: t_dxr <= wd;
		6'd20: t_zr  <= wd;
		6'd21: t_zy  <= wd;
		6'd22: t_zx  <= wd;
		6'd23: t_sr  <= wd;
		6'd24: t_sy  <= wd;
		6'd25: t_tr  <= wd;
		6'd26: t_ty  <= wd;
		6'd27: begin t_cx0 <= wd[8:0]; t_cx1 <= wd[24:16]; end
		6'd28: t_fb  <= wd[21:0];
		6'd29: t_zb  <= wd[21:0];
		6'd30: if (wd[24:16] != 9'd0) begin
			t_rows <= wd[24:16];
			t_row  <= {wd[8:0], 8'd0} + {2'd0, wd[8:0], 6'd0};
			t_ln   <= wd[26] ? 2'd2 : wd[26:25];   // (3 is taken as 2: runs of 64 at most)
			t_tx   <= wd[28];
			t_fg   <= wd[29];
			t_k0   <= wd[30];
			t_zt   <= wd[31];
			gs     <= G_ROW;
		end
		6'd31: t_fr  <= wd;
		6'd32: t_fy  <= wd;
		6'd33: t_fx  <= wd;
		6'd34: begin t_umax <= wd[15:0]; t_vmax <= wd[31:16]; end
		6'd35: t_fogb <= wd[21:0];
		default: ;
	endcase
	case (gs)
		G_IDLE: ;
		G_ROW: begin
			// the run's ends, and its values at its first pixel: at CX0 + m, m = x0 - CX0
			// (m x the steps, a bit at a time)
			g_x0 <= x0c;
			g_n  <= x1c - x0c;
			g_m  <= x0c - t_cx0;
			g_z  <= t_zr;
			g_s  <= t_sr;
			g_t  <= t_tr;
			g_f  <= t_fr;
			g_dz <= t_zx;
			g_ds <= r_ss;
			g_dt <= r_ts;
			g_df <= t_fx;
			gs   <= (x1c > x0c) ? G_MUL : G_STEP;
		end
		G_MUL: begin
			if (g_m[0]) begin
				g_z <= g_z + g_dz;
				g_s <= g_s + g_ds;
				g_t <= g_t + g_dt;
				g_f <= g_f + g_df;
			end
			g_dz <= {g_dz[30:0], 1'b0};
			g_ds <= {g_ds[30:0], 1'b0};
			g_dt <= {g_dt[30:0], 1'b0};
			g_df <= {g_df[30:0], 1'b0};
			g_m  <= {1'b0, g_m[8:1]};
			if (g_m[8:1] == 8'd0) begin
				if (t_tx) begin
					gs     <= G_U0;
					tc_x    <= g_x0;
					tc_left <= g_n;
				end
				else gs <= G_PUSH;
			end
		end
		G_PUSH: if (!qfull) gs <= G_STEP;
		G_STEP: begin
			t_xl   <= t_xl + t_dxl;
			t_xr   <= t_xr + t_dxr;
			t_zr   <= t_zr + t_zy;
			t_sr   <= t_sr + t_sy;
			t_tr   <= t_tr + t_ty;
			t_fr   <= t_fr + t_fy;
			t_row  <= t_row + 17'd320;
			t_rows <= t_rows - 1'd1;
			gs     <= (t_rows == 9'd1) ? G_IDLE : G_ROW;
		end
		// ---- a textured row: runs of 16 << n pixels, u and v worked out at each end
		G_U0: begin
			tc_z <= g_z; tc_u <= g_s; tc_v <= g_t; tc_f <= g_f;
			div_uv(g_s, g_z, {t_umax, 16'd0}, G_V0);
		end
		G_V0: begin
			u0 <= dv_res;
			div_uv(tc_v, tc_z, {t_vmax, 16'd0}, G_CH);
		end
		G_CH: begin
			if (gr_ret == G_CH) v0 <= dv_res;
			gr_ret <= G_IDLE;
			// the run's end: + the steps x m, a bit at a time
			tc_m  <= tc_full ? t_len : tc_left[6:0];
			tc_mm <= tc_full ? t_len : tc_left[6:0];
			te_z <= tc_z; te_u <= tc_u; te_v <= tc_v; te_f <= tc_f;
			tk_z <= t_zx; tk_u <= r_ss; tk_v <= r_ts; tk_f <= t_fx;
			gs  <= G_CMUL;
		end
		G_CMUL: begin
			if (tc_mm[0]) begin
				te_z <= te_z + tk_z;
				te_u <= te_u + tk_u;
				te_v <= te_v + tk_v;
				te_f <= te_f + tk_f;
			end
			tk_z <= {tk_z[30:0], 1'b0};
			tk_u <= {tk_u[30:0], 1'b0};
			tk_v <= {tk_v[30:0], 1'b0};
			tk_f <= {tk_f[30:0], 1'b0};
			tc_mm <= {1'b0, tc_mm[6:1]};
			if (tc_mm[6:1] == 6'd0) gs <= G_U1;
		end
		G_U1: div_uv(te_u, te_z, {t_umax, 16'd0}, G_V1);
		G_V1: begin
			u1 <= dv_res;
			div_uv(te_v, te_z, {t_vmax, 16'd0}, G_SU);
		end
		G_SU: begin
			v1 <= dv_res;
			if (tc_m == t_len) begin
				su <= du_full;
				// (v1 is set this clock: the full run's v step follows in G_SV)
				gs <= G_SV;
			end
			else div_step(u1 - u0, tc_m, G_SV);
		end
		G_SV: begin
			if (tc_m == t_len) begin
				sv <= dv_full;
				gs <= G_TPUSH;
			end
			else if (gr_ret == G_SV) begin
				su <= dv_res;
				div_step(v1 - v0, tc_m, G_TPUSH);
			end
		end
		G_TPUSH: begin
			if (gr_ret == G_TPUSH) begin
				sv    <= dv_res;
				gr_ret <= G_IDLE;
			end
			else if (!qfull) begin
				// (the run went into the queue this clock: on to the next)
				tc_x    <= tc_x + {2'd0, tc_m};
				tc_left <= tc_left - {2'd0, tc_m};
				tc_z <= te_z; tc_u <= te_u; tc_v <= te_v; tc_f <= te_f;
				u0  <= u1;
				v0  <= v1;
				gs  <= (tc_left == {2'd0, tc_m}) ? G_STEP : G_CH;
			end
		end
		G_DIV: begin
			if (dv_n == 5'd0) gs <= gr_ret;
			else begin
				dv_n    <= dv_n - 1'd1;
				dv_bits <= {dv_bits[24:0], 1'b0};
				if (!dv_try[26]) begin
					dv_rem <= dv_try[25:0];
					dv_q   <= {dv_q[24:0], 1'b1};
				end
				else begin
					dv_rem <= {dv_rem[24:0], dv_bits[25]};
					dv_q   <= {dv_q[24:0], 1'b0};
				end
			end
		end
		default: gs <= G_IDLE;
	endcase
	if (rst) gs <= G_IDLE;
end

wire tpush = (gs == G_TPUSH) && (gr_ret != G_TPUSH) && !qfull;
assign gpush = ((gs == G_PUSH) && !qfull) || tpush;
wire [8:0]  g_px   = t_tx ? tc_x : g_x0;
wire [21:0] g_dest = t_fb + {5'd0, t_row} + {13'd0, g_px};
wire [21:0] g_zd   = t_zb + {4'd0, t_row, 1'b0} + {12'd0, g_px, 1'b0};
wire [21:0] g_cm   = !t_tx ? r_cm : (!t_fg || tc_fr == 4'd0) ? 22'd0 : t_fogb + {7'd0, tc_fr, 11'd0};
assign g_entry = t_tx
	? {g_zd, {tc_z[23:0], 8'd0}, {t_zx[23:0], 8'd0}, t_k0, t_zt, g_cm, r_sm, r_tm, 12'd0, 1'b0,
	   g_dest, r_tex, r_width, u0, v0, su, sv, {2'd0, tc_m}}
	: {g_zd, {g_z[23:0], 8'd0}, {t_zx[23:0], 8'd0}, t_k0, t_zt, g_cm, r_sm, r_tm, 12'd0, 1'b0,
	   g_dest, r_tex, r_width, g_s, g_t, r_ss, r_ts, g_n};

endmodule
