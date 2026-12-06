// A packed array of a signed alias has signed elements but is not itself
// signed (§7.4.1): no inline vector type carries both.
module tdef_err_packed_signed0(input logic [7:0] x, output logic [7:0] y);
  typedef logic signed [3:0] s4_t;
  s4_t [1:0] w;
  assign w = x;
  assign y = w;
endmodule
