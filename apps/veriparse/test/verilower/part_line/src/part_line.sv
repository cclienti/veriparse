// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module part_line
   (input  logic clk,
    input  logic rst_n,
    input  logic v,
    input  logic [7:0] d,
    input  logic [3:0] i,
    output logic [31:0] word,
    output logic [15:0] pair,
    output logic [15:0] sr,
    output logic [15:0] bits,
    output logic [15:0] nib,
    output logic [7:0] o,
    output logic done);

   logic [7:0] mem [0:3];
   assign o = mem[i[1:0]];

   // One byte of the word per call, the index an unrolled loop's.
   task automatic take(input int k);
      forever begin
         @(posedge clk);
         if (v) break;
      end
      word[8*k +: 8] <= d;
   endtask

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      pair <= 16'd0;
      sr   <= 16'd0;
      bits <= 16'd0;
      nib  <= 16'd0;
      done <= 1'b0;
      forever begin
         // word has no reset value: four selects assign it.
         for (int k = 0; k < 4; k++) take(k);
         @(posedge clk);
         done <= 1'b0;
         // Two part selects of one register in one segment.
         pair[15:8] <= word[7:0] ^ d;
         pair[7:0]  <= word[31:24];
         // A bit select and an array element, variable index.
         bits[i]     <= v;
         mem[i[1:0]] <= d;
         @(posedge clk);
         // A whole commit in one arm, one bit in the other.
         if (v) sr <= word[23:8];
         else sr[0] <= d[0];
         // An indexed part select, variable base.
         nib[i[1:0] * 4 +: 4] <= d[3:0];
         done <= 1'b1;
      end
   end
endmodule
