module unroll_limit(input logic [7:0] a, output logic [7:0] y);
  always_comb for (int i = 0; i < 8; i++) y[i] = a[7 - i];
endmodule
