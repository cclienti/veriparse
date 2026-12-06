// A type query other than $bits over a typedef name cannot be evaluated, and
// the typedef does not survive inlining: rejected rather than left dangling.
module tdef_err_bits_query0(output logic [31:0] y);
  typedef logic [3:0] nib_t;
  assign y = $size(nib_t);
endmodule
