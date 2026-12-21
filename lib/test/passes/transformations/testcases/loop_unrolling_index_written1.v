interface loop_unrolling_index_written1_if;
   logic [3:0] d;
endinterface

module loop_unrolling_index_written1(input logic [15:0] v, output logic [3:0] y,
                                     output logic [15:0] o);
   logic [1:0] k;
   integer i;
   loop_unrolling_index_written1_if b [4] ();

   always_comb begin
      y = 0;
      for (k = 0; k < 2; k++)
        {k, y[k]} = v[2:0];
   end

   always_comb begin
      for (i = 0; i < 4; i++)
        b[i].d = v[i*4+:4];
   end

   assign o = {b[3].d, b[2].d, b[1].d, b[0].d};
endmodule
