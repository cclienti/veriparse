// A typedef and a reference to it, and a package-scoped name: none may be
// left in a flattened module.
package output_check_type0_pkg;
  localparam int W = 3;
endpackage

module output_check_type0 (input logic [7:0] a, output logic [7:0] y);
  typedef logic [7:0] byte_t;
  byte_t v;
  assign v = a;
  assign y = v + output_check_type0_pkg::W;
endmodule
