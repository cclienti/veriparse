module loop_unrolling_index_after1(input [3:0] sel, output reg [5:0] y);
   genvar g;
   for (g = 0; g < 2; g = g + 1) begin : gen
      integer i;
      always @(*) begin
         for (i = 0; i < 4; i = i + 1)
           if (sel[i ^ g])
             break;
         y[3*g +: 3] = i[2:0];
      end
   end
endmodule
