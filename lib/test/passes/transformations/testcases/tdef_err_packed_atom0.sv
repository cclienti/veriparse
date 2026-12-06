// An integer atom is not a packed array and cannot be packed (§7.4.1).
module tdef_err_packed_atom0(input logic [63:0] x, output logic [63:0] y);
  typedef int int_t;
  int_t [1:0] w;
  assign w = x;
  assign y = w;
endmodule
