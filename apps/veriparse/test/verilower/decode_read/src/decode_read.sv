// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module decode_read
   (input  logic clk,
    input  logic rst_n,
    input  logic [3:0] a,
    output logic [7:0] y,
    output logic signed [7:0] z,
    output logic [15:0] q,
    output logic [15:0] r,
    output logic [15:0] w);

   logic [3:0] k;

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      y = 8'd0;
      z = 8'sd0;
      q <= 16'd0;
      r <= 16'd0;
      w <= 16'd0;
      k <= 4'd9;
      @(posedge clk);
      forever begin
         // The outputs are wider than the values: the sum keeps its carry,
         // the 4-bit register extends, and the readers below see that.
         y = k + k;
         z = k;
         q <= {y, y};
         w <= 16'(z);
         @(posedge clk);
         y = 4'd3;
         z = -8'sd2;
         r <= {y, y} ^ {12'd0, k};
         w <= 16'(z);
         k <= a;
         @(posedge clk);
      end
   end
endmodule
