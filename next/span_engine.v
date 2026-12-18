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
	input       [3:0] ra,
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
assign full = (q_n == 5'd16);
wire push = wr && ra == 4'd7 && !full && wd[8:0] != 9'd0;
wire [21:0] run_len = wd[16] ? {12'd0, wd[8:0], 1'b0} : (r_stride != 0) ? wd[8:0] * r_stride : {13'd0, wd[8:0]};

always @(posedge clk) begin
	if (wr) case (ra)
		4'd0: r_dest  <= wd[21:0];
		4'd1: r_tex   <= wd[21:0];
		4'd2: r_width <= wd[11:0];
		4'd3: r_s     <= wd;
		4'd4: r_t     <= wd;
		4'd5: r_ss    <= wd;
		4'd6: r_ts    <= wd;
		4'd7: if (!full) r_dest <= r_dest + run_len;
		4'd8: r_cm    <= wd[21:0];
		4'd9: begin r_sm <= wd[15:0]; r_tm <= wd[27:16]; end
		4'd10: r_stride <= wd[11:0];
		4'd11: r_zd   <= wd[21:0];
		4'd12: r_z    <= wd;
		4'd13: r_zs   <= wd;
		default: ;
	endcase
	if (push && wd[17]) r_zd <= r_zd + {12'd0, wd[8:0], 1'b0};
	if (push) begin
		q[q_wp[3:0]] <= {r_zd, r_z, r_zs, wd[18:17], r_cm, r_sm, r_tm, r_stride, wd[16], r_dest, r_tex, r_width, r_s, r_t, r_ss, r_ts, wd[8:0]};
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

assign busy   = (q_n != 0) || (st != S_IDLE);
assign status = {16'h5350, 4'd0, 1'b1, 1'b1, 1'b1, busy, 3'd0, 5'd16 - q_n};    // [11]: the depth test (0.47)    // [9]: the depth mode is there (0.29), [10] CMAP/MASK/STRIDE (0.36)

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

endmodule
