// A localparam in the parameter port list (IEEE 1800-2017 §6.20.4) is
// inlined like a body localparam: a value derived from a parameter, a type,
// a later parameter defaulted from it, a package constant, and a module
// whose list holds nothing else.
package header_localparam0_pkg; localparam int PW = 2; endpackage
module header_localparam0_ch
  #(parameter int A = 2, localparam int B = A * 2, parameter int C = B + 1,
    localparam type t_t = logic [B-1:0],
    localparam int D = $clog2(C) + header_localparam0_pkg::PW)
  (input logic [B-1:0] x, output logic [B-1:0] y, output logic [D-1:0] z);
  localparam int E = B - 1;
  t_t t;
  assign t = x;
  assign y = t ^ B'(C);
  assign z = D'(E);
endmodule
module header_localparam0_solo #(localparam int W = 4) (input logic [W-1:0] a, output logic [W-1:0] b);
  assign b = ~a;
endmodule
module header_localparam0 #(parameter int P = 3, localparam int Q = P * 2)
  (input logic [Q-1:0] x, output logic [Q-1:0] y, output logic [4:0] z, output logic [3:0] b);
  header_localparam0_ch #(.A(P)) u (.x(x), .y(y), .z(z));
  header_localparam0_solo s (.a(x[3:0]), .b(b));
endmodule
