// Packed dims after a type name in every position the grammar admits them
// (IEEE 1800-2017 §7.4.1, A.2.2.1, ADR-0020 §3): a struct member (and
// $bits through it), packed with unpacked dims, a type parameter, a
// qualified declaration through a package chain, a parameter-sized element,
// an enum element, and a generate-local alias.

package tdef_packed1_pkg;
  typedef logic [7:0] byte_t;
  typedef byte_t [1:0] half_t;
endpackage

module tdef_packed1 #(parameter type T = logic [5:0], parameter int N = 3)
  (input logic [63:0] x, output logic [255:0] y);
  import tdef_packed1_pkg::*;
  typedef logic [N-1:0] w_t;
  typedef struct packed { byte_t [1:0] f; w_t [1:0] g; logic h; } s_t;
  typedef enum logic [1:0] {E0, E1, E2} e_t;

  s_t s;
  byte_t [1:0] m [0:1];
  T [1:0] tv;
  var half_t [1:0] hv;
  w_t [2:0] wv;
  e_t [2:0] ev;

  assign s = x;
  assign m[0] = x[15:0];
  assign m[1] = x[47:32];
  assign tv = x;
  assign hv = x;
  assign wv = x >> 7;
  assign ev = x >> 3;

  assign y[0*32 +: 32] = {s.f, s.g, s.h};
  assign y[1*32 +: 32] = {m[1][0], m[0][1]};
  assign y[2*32 +: 32] = tv[1] ^ tv[0];
  assign y[3*32 +: 32] = {hv[1][0], hv[0][1]};
  assign y[4*32 +: 32] = {wv[2], wv[0]};
  assign y[5*32 +: 32] = {ev[2], ev[1], ev[0]};
  assign y[6*32 +: 32] = $bits(s_t) + $bits(half_t);
  if (1) begin : g
    typedef w_t [3:0] q_t;
    q_t q;
    assign q = x;
    assign y[7*32 +: 32] = q[3] + $bits(q_t);
  end
endmodule
