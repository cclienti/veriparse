module loop_unrolling_nested_empty0(input logic [7:0] v, output logic [7:0] y,
                                    output logic [7:0] z);
   integer i, j;

   always_comb begin
      y = 0;
      for (i = 0; i < 2; i = i + 1)
        for (j = 2; j < 2; j = j + 1)
          y[j] = v[i];
   end

   always_comb begin
      z = v;
      for (int k = 0; k < 2; k++) begin
         for (int l = 0; l < 2; l++) begin
         end
      end
   end
endmodule
