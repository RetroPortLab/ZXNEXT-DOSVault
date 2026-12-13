// NEXTDOSVAULT: the serial line to the Next's WiFi module (an ESP8266), one of
// the game CPU's registers (game_sys.v, 0x3C).  8 bits, no parity, one stop
// bit; 2 KB of room each way, in one block RAM.
//
//   W  [31] 0: [7:0] a byte to send (lost if there is no room: look first)
//      [31:30] 2: [15:0] the speed: 48000000 / baud - 1 (416, 115200 baud, at first)
//      [31:30] 3: [0] hold the module in reset (the expansion bus too: one line);
//                 it is held from power-on, and whenever no game runs
//   R  [7:0] the next byte received, [8] there is one (reading takes it),
//      [9] no room for a byte to send, [10] bytes were lost since the last
//      read, [11] still sending, [15] always 1
//
// The line itself runs on clk_sys (48 MHz), the registers on clk (96 MHz, in
// phase).
//
// GPL-3.0

module esp_uart
(
	input             clk,
	input             clk_sys,
	input             rst,           // clk
	input             run,           // clk_sys

	input             wr,            // clk: one clock each
	input             rd,
	input      [31:0] d,
	output     [31:0] q,

	output reg        tx = 1,
	input             rx,
	output reg        cts_n = 1,     // 0: the module may send
	output reg        reset = 1      // 1: the module's reset line low
);

reg [15:0] div = 16'd416;

// ------------------------------------------------------------------ to the module
(* ram_style = "block" *) reg [7:0] tf [0:2047];
reg [10:0] tf_wp = 0, tf_rp = 0;
wire [10:0] tf_n = tf_wp - tf_rp;
reg        tx_full = 0, tx_busy = 0;
reg  [3:0] tx_n = 0;                 // bits still to go
reg [15:0] tx_c = 0;
always @(posedge clk) begin
	if (wr && !d[31] && tf_n < 11'd2046) begin tf[tf_wp] <= d[7:0]; tf_wp <= tf_wp + 1'd1; end
	if (wr && d[31:30] == 2'b10) div <= d[15:0];
	if (wr && d[31:30] == 2'b11) reset <= d[0];
	tx_full <= (tf_n >= 11'd2040);
	tx_busy <= (tf_n != 0) | (tx_n != 0) | (tx_c != 0);
	if (rst) begin tf_wp <= 0; div <= 16'd416; reset <= 1; end
end

reg  [7:0] tf_q = 0;
reg  [1:0] tf_ok = 0;                // tf_q is the byte at tf_rp
reg  [8:0] tx_sr = 9'h1FF;
always @(posedge clk_sys) begin
	tf_q  <= tf[tf_rp];
	tf_ok <= (tf_n == 0) ? 2'b00 : {tf_ok[0], 1'b1};
	if (tx_n != 0) begin
		if (tx_c == 0) begin
			tx_c  <= div;
			tx_n  <= tx_n - 1'd1;
			tx    <= tx_sr[0];
			tx_sr <= {1'b1, tx_sr[8:1]};
		end
		else tx_c <= tx_c - 1'd1;
	end
	else if (tf_ok[1]) begin
		// the start bit goes out now; 8 bits and the stop bit follow
		if (tx_c == 0) begin
			tx    <= 0;
			tx_sr <= {1'b1, tf_q};
			tx_n  <= 4'd9;
			tx_c  <= div;
			tf_rp <= tf_rp + 1'd1;
			tf_ok <= 2'b00;
		end
		else tx_c <= tx_c - 1'd1;
	end
	else if (tx_c != 0) tx_c <= tx_c - 1'd1;
	if (!run) begin tf_rp <= 0; tf_ok <= 0; tx_n <= 0; tx_c <= 0; tx <= 1; end
end

// ------------------------------------------------------------------ from the module
(* ram_style = "block" *) reg [7:0] rf [0:2047];
reg [10:0] rf_wp = 0, rf_rp = 0;
wire [10:0] rf_n = rf_wp - rf_rp;

(* ASYNC_REG = "TRUE" *) reg [2:0] rx_s = 3'b111;
reg        rx_on = 0, rx_bad = 0;
reg  [3:0] rx_n = 0;
reg [15:0] rx_c = 0;
reg  [7:0] rx_sr = 0;
reg        rx_v = 0, lost_t = 0;
always @(posedge clk_sys) begin
	rx_s <= {rx_s[1:0], rx};
	rx_v <= 0;
	if (!rx_on) begin
		rx_n <= 0;
		rx_c <= {1'b0, div[15:1]};       // to the middle of the start bit
		if (!rx_s[2]) rx_on <= 1;
	end
	else if (rx_bad) begin              // (a byte without its stop bit isn't one: wait for the line to rest)
		if (rx_s[2]) begin rx_bad <= 0; rx_on <= 0; end
	end
	else if (rx_c != 0) rx_c <= rx_c - 1'd1;
	else begin
		rx_c <= div;
		rx_n <= rx_n + 1'd1;
		if (rx_n == 4'd0) rx_on <= ~rx_s[2];             // (a spike, not a start bit)
		else if (rx_n == 4'd9) begin
			if (rx_s[2]) begin rx_v <= 1; rx_on <= 0; end
			else rx_bad <= 1;
		end
		else rx_sr <= {rx_s[2], rx_sr[7:1]};
	end
	if (rx_v) begin
		if (rf_n == 11'd2047) lost_t <= ~lost_t;
		else begin rf[rf_wp] <= rx_sr; rf_wp <= rf_wp + 1'd1; end
	end
	cts_n <= ~run | (rf_n > 11'd1900);
	if (!run) begin rf_wp <= 0; rx_on <= 0; rx_v <= 0; rx_bad <= 0; end
end

reg [7:0] rf_q = 0;
reg [1:0] rf_ok = 0;
reg       lost_s = 0, lost = 0;
always @(posedge clk) begin
	rf_q   <= rf[rf_rp];
	rf_ok  <= (rf_n == 0) ? 2'b00 : {rf_ok[0], 1'b1};
	lost_s <= lost_t;
	if (rd) lost <= 0;
	if (lost_s != lost_t) lost <= 1;
	if (rd && rf_ok[1]) begin rf_rp <= rf_rp + 1'd1; rf_ok <= 2'b00; end
	if (rst) begin rf_rp <= 0; rf_ok <= 0; lost <= 0; end
end

assign q = {16'd0, 1'b1, 3'd0, tx_busy, lost, tx_full, rf_ok[1], rf_q};

endmodule
