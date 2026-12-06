// A wildcard-imported typedef is hidden by a declaration of the same name
// in the importing module (IEEE 1800-2017 26.3): `$bits` of a header port,
// of a for-header variable and of a body variable measures the value, not
// the typedef.
package bits_shadow_header0_pkg;
  typedef logic [7:0] w_t;
  typedef logic [7:0] i_t;
  typedef logic [7:0] b_t;
  typedef logic [7:0] used_t;
endpackage

module bits_shadow_header0
  import bits_shadow_header0_pkg::*;
  (input logic [3:0] w_t, output logic [7:0] o, output logic [7:0] o3,
   output logic [7:0] o4, output logic [7:0] o5);
  logic [2:0] b_t;
  used_t u;
  assign b_t = w_t[2:0];
  assign u = 8'd1;
  assign o = $bits(w_t);
  assign o4 = $bits(b_t) + b_t;
  assign o5 = $bits(used_t) + u;
  always_comb begin
    o3 = 0;
    for (int i_t = 0; i_t < 2; i_t++) o3 = o3 + $bits(i_t);
  end
endmodule
