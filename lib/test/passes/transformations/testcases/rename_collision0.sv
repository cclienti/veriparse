// Names of a flattened instance that the enclosing module already uses are
// moved aside, one name at a time: a port (`u` + `clear` against `u_clear`)
// without touching the names that merely contain it (`clear_done`,
// `done_clear`), a `$` name, an internal signal, a function, a named block
// and its local. A hierarchical reference from above follows the move,
// through two levels.
module rename_collision0_leaf (input logic clk, input logic a, output logic y);
  logic s;
  always_ff @(posedge clk) s <= a;
  assign y = s;
endmodule
module rename_collision0_mid
  (input logic clk, input logic clear, input logic a$b,
   output logic clear_done, output logic done_clear, output logic p);
  logic w_s, t;
  function automatic logic f(input logic v); f = ~v; endfunction
  assign w_s = clear;
  rename_collision0_leaf w (.clk(clk), .a(w_s), .y(t));
  always_ff @(posedge clk) begin : blk
    logic tmp;
    tmp = f(a$b);
    clear_done <= tmp ^ t ^ w.s;
  end
  assign done_clear = t | a$b;
  assign p = w.a;
endmodule
module rename_collision0 (input logic clk, input logic c, output logic [5:0] z);
  logic u_clear, u_a$b, u_clear_done, u_t, u_w_s, u_f, u_blk, u_tmp;
  assign u_clear = c;
  assign u_a$b = ~u_clear;
  assign u_t = u_a$b;
  assign u_w_s = u_t;
  assign u_f = u_w_s;
  assign u_blk = u_f;
  assign u_tmp = u_blk;
  rename_collision0_mid u
    (.clk(clk), .clear(u_tmp), .a$b(u_a$b),
     .clear_done(u_clear_done), .done_clear(z[1]), .p(z[2]));
  assign z[0] = u_clear_done;
  assign z[3] = u.t;
  assign z[4] = u.w.s;
  assign z[5] = u.clear;
endmodule
