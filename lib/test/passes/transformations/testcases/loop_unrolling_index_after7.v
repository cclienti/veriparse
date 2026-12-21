module loop_unrolling_index_after7(input logic [7:0] v, output logic [7:0] y,
                                   output logic [3:0] pos);
   integer i;

   task automatic scan();
      for (i = 0; i < 8; i = i + 1)
        if (v[i])
          break;
   endtask

   always_comb begin
      y = 0;
      for (i = 0; i < 8; i = i + 1)
        y[i] = v[7 - i];
      scan();
      pos = i[3:0];
   end
endmodule
