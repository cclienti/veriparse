// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
module arg_line
  #(parameter int N = 3)
   (input  logic clk,
    input  logic rst_n,
    input  logic v,
    input  logic signed [3:0] sx,
    input  logic [11:0] wx,
    input  logic [7:0] a,
    input  logic [7:0] b,
    output logic [15:0] r,
    output logic [15:0] s,
    output logic [8:0] t,
    output logic u,
    output logic last);

   // Every read of a formal sits in a context where its width or its sign
   // shows: a concatenation, a sum carried into a wider target, an
   // arithmetic shift and a signed comparison.
   task automatic take(input logic [7:0] f, input logic signed [7:0] g, input logic l);
      forever begin
         r    <= {f, f};
         s    <= f + 9'd1;
         t    <= (f + f) >> 1;
         u    <= (g >>> 1) < 0;
         last <= l;
         @(posedge clk);
         if (v) break;
      end
   endtask

   // A formal handed on to another task keeps its own type on the way.
   task automatic relay(input logic [3:0] a, input logic [7:0] same);
      take(a, a, 1'b0);
      take(same, same, 1'b1);
   endtask

   // An inout narrower than its formal: wider on the way in, cut on the
   // way out, and read again in the cycle of the return.
   task grow(inout logic [7:0] f);
      r <= {f, f};
      @(posedge clk);
      f <= f + 8'd250;
      @(posedge clk);
   endtask

   logic [3:0] io;
   logic [7:0] k;

   (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
   initial begin
      io   <= 4'd1;
      r    <= '0;
      s    <= '0;
      t    <= '0;
      u    <= 1'b0;
      last <= 1'b0;
      @(posedge clk);
      forever begin
         take(sx, wx, v);                 // narrower signed, wider unsigned
         take(wx, sx, a == b);
         take(a + b, a - b, a[0]);        // a carry and a borrow to drop
         take(32'd300, 4'd9, 1'b0);       // literals of another width
         take(-4'sd3, 12'hF80, '1);
         for (int i = 0; i < N; i++) begin
            take(i + 254, i - 1, i == N - 1);
         end
         relay(a, b);                     // a module port named like a formal
         grow(io);
         s <= {io, io} + 16'd1;
         @(posedge clk);
         // The index of a rolled loop: its init and its step are assigned
         // to it, a narrower signed value and a sum that wraps.
         (* veriparse_no_unroll *)
         for (k = sx; k < 8'd4 || k > 8'd250; k = k + 4'd1) begin
            r <= {k, k};
            t <= k + 9'd1;
            @(posedge clk);
         end
      end
   end
endmodule
