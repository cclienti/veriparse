// `$bits` of a typedef name folds to the alias's width (IEEE 1800-2017
// §20.6.2, ADR-0020): a vector, an integer atom, a parameter-sized alias, an
// array typedef, an enum, a packed struct from a package, and a chained
// packed array of an alias. A function argument of the same name shadows the
// typedef, so `$bits(word_t)` there stays a query of the argument.

package tdef_bits0_pkg;
  typedef struct packed { logic [3:0] ver; logic [3:0] ihl; logic [15:0] len; } hdr_t;
endpackage

module tdef_bits0 #(parameter int N = 5)
  (input logic [63:0] x, output logic [319:0] y);
  import tdef_bits0_pkg::*;
  typedef logic [N-1:0] word_t;
  typedef word_t [2:0] triple_t;
  typedef int int_t;
  typedef logic [3:0] mem_t [0:3];
  typedef enum logic [2:0] {S0, S1} st_t;
  localparam int HW = $bits(hdr_t);

  logic [$bits(word_t)-1:0] wv;
  function automatic integer shadow(input logic [2:0] word_t); return $bits(word_t); endfunction

  assign wv = x;
  assign y[0*32 +: 32] = $bits(word_t);
  assign y[1*32 +: 32] = $bits(int_t);
  assign y[2*32 +: 32] = $bits(mem_t);
  assign y[3*32 +: 32] = $bits(st_t);
  assign y[4*32 +: 32] = HW;
  assign y[5*32 +: 32] = $bits(triple_t);
  assign y[6*32 +: 32] = $bits(word_t)'(x);
  assign y[7*32 +: 32] = wv;
  assign y[8*32 +: 32] = shadow(x[2:0]);
  assign y[9*32 +: 32] = $bits(tdef_bits0_pkg::hdr_t);
endmodule
