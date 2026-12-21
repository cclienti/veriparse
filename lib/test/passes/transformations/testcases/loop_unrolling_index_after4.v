module loop_unrolling_index_after4(input logic clk, input logic [7:0] v, output logic [7:0] y,
                                   output logic [3:0] cnt, output logic [2:0] seen);
   integer i, k;

   always @(*) begin
      y = 0;
      for (i = 0; i < 8; i = i + 1)
        y[i] = v[7 - i];
   end

   always @(posedge clk) begin
      for (i = 0; i < 8; i = i + 1)
        if (v[i])
          break;
      cnt <= i[3:0];
   end

   (* veriparse_fsm *)
   initial forever begin
      @(posedge clk);
      for (k = 0; k < 4; k++)
        if (v[k])
          break;
      seen <= 3'(k);
   end
endmodule
