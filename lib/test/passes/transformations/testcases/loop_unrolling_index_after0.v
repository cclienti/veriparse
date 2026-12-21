module loop_unrolling_index_after0
  (input [3:0] sel, output reg [2:0] first, output reg [2:0] count, output reg [7:0] o);

   integer i, j, k;

   // i is read after its loop: it holds the iteration a break leaves, or
   // the first value that fails the condition.
   always @* begin
      for (i = 0; i < 4; i = i + 1) begin
         if (sel[i]) break;
      end
      first = i[2:0];
   end

   // j is read after its loop, which has no break.
   always @* begin
      for (j = 0; j < 4; j = j + 2) begin
      end
      count = j[2:0];
   end

   // k is read only by its loop: nothing to carry.
   always @* begin
      o = 0;
      for (k = 0; k < 4; k = k + 1) begin
         o = o + k;
      end
   end

endmodule
