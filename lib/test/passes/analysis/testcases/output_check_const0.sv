// A variable in a cast size and in a dimension: neither is a constant.
module output_check_const0 (input logic [7:0] a, input logic [2:0] s, output logic [7:0] y);
  logic [s:0] v;
  assign v = a;
  assign y = (s)'(a) + v;
endmodule
