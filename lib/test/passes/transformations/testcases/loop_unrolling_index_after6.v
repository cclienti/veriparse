module loop_unrolling_index_after6(input logic [1:0] a, output logic [1:0] x,
                                   output logic [1:0] y);
   integer i;
   struct packed {
      logic [1:0] i;
   } st;

   assign st.i = a;

   always @(*) begin
      x = 0;
      for (i = 0; i < 2; i = i + 1)
        x[i] = a[i];
      if (st.i[0])
        x = 0;
   end

   always @(*) begin
      y = 0;
      for (i = 0; i < 2; i = i + 1)
        y[i] = ~a[i];
      if (st.i[1])
        y = 0;
   end
endmodule
