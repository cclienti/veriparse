module loop_unrolling_index_after8(input logic clk, input logic [7:0] v,
                                   output logic [3:0] idx, output logic [3:0] pos,
                                   output logic [5:0] o, output logic [2:0] q);
   int n;

   initial n = 0;

   always_comb begin
      for (idx = 0; idx < 8; idx = idx + 1)
        if (v[idx])
          break;
   end

   always @(posedge clk) begin
      for (n = 0; n < 8; n++)
        if (v[n])
          break;
   end

   assign pos = 4'(n);

   for (genvar g = 0; g < 2; g++) begin : copy
      integer m;
      always_comb begin
         for (m = 0; m < 4; m++)
           if (v[m ^ g])
             break;
      end
   end

   assign o = {3'(copy[1].m), 3'(copy[0].m)};

   always_comb begin : blk
      integer t;
      for (t = 0; t < 4; t++)
        if (v[t])
          break;
   end

   assign q = 3'(blk.t);
endmodule
