module loop_unrolling_index_after3(input [15:0] v, output reg [11:0] o);
   integer i, j;
   always @(*) begin
      o = 0;
      for (i = 0; i < 4; i = i + 1) begin
         for (j = 0; j < 4; j = j + 1)
           if (v[4*i + j])
             break;
         o[3*i +: 3] = j[2:0];
      end
   end
endmodule
