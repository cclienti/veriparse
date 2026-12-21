module loop_unrolling_index_after5(input logic [7:0] v, output logic [5:0] y,
                                   output logic [15:0] z);
   integer i;

   always @(*) begin
      y = 0;
      for (i = 0; i < 2; i = i + 1) begin : outer
         automatic integer k;
         for (k = 0; k < 4; k = k + 1)
           if (v[4*i + k])
             break;
         y[3*i +: 3] = k[2:0];
      end
   end

   for (genvar g = 0; g < 2; g++) begin : gb
      function automatic logic f(input logic [7:0] s, input integer x);
         f = s[x ^ g];
      endfunction
      integer j;
      always @(*) begin
         z[8*g +: 8] = 0;
         for (j = 0; j < 8; j = j + 1)
           z[8*g + j] = f(v, j);
      end
   end
endmodule
