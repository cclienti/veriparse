// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti

// A framed byte receiver whose every handshake waits at least one edge,
// then until the beat: two cut points per byte, one state each once
// equivalent states are merged.
module merge_line
   (input  logic clk,
    input  logic rst_n,
    input  logic valid,
    input  logic [7:0] data,
    output logic ready,
    output logic [15:0] addr,
    output logic [7:0] sum,
    output logic done);

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      ready <= 1'b0;
      addr  <= 16'd0;
      sum   <= 8'd0;
      done  <= 1'b0;
      @(posedge clk);
      forever begin
         ready <= 1'b1;
         @(posedge clk); while (!valid) @(posedge clk);
         addr[15:8] <= data;
         done <= 1'b0;
         @(posedge clk); while (!valid) @(posedge clk);
         addr[7:0] <= data;
         sum <= 8'd0;
         for (int i = 0; i < 4; i++) begin
            @(posedge clk); while (!valid) @(posedge clk);
            sum <= sum + data;
         end
         ready <= 1'b0;
         @(posedge clk);
         done <= sum != 8'd0;
         @(posedge clk);
      end
   end
endmodule
