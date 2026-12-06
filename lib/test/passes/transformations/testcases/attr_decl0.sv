// An attribute instance (IEEE 1800-2017 §5.12) on a declaration opens no
// scope: the declaration binds, is typed, sized and lowered like an
// undecorated one, in a module that holds instances and in a generate loop.
package attr_decl0_pkg; typedef logic [3:0] nib_t; endpackage
module attr_decl0_ch #(parameter int W = 2) (input logic clk, input logic [W-1:0] a, output logic [W-1:0] b);
  typedef logic [W-1:0] w_t;
  (* keep = "true" *) w_t r;
  (* keep *) localparam int K = W + 1;
  (* ram_style = "block" *) logic [K-1:0] mem [0:3];
  (* mark_debug = "true" *) wire [W-1:0] n = a;
  (* fsm_encoding = "one_hot" *) enum logic [1:0] {S0, S1} st;
  always_ff @(posedge clk) begin
    r <= n; mem[0] <= {1'b0, r}; st <= (st == S0) ? S1 : S0;
  end
  assign b = r ^ mem[0][W-1:0] ^ {W{st == S1}};
endmodule
module attr_decl0 (input logic clk, input logic [1:0] d, output logic [1:0] y, output logic [3:0] z);
  import attr_decl0_pkg::*;
  (* IOB = "TRUE" *) logic [1:0] q;
  (* keep *) nib_t t;
  (* keep *) struct packed { logic [1:0] hi; logic [1:0] lo; } s;
  attr_decl0_ch #(.W(2)) u (.clk(clk), .a(q), .b(y));
  for (genvar i = 0; i < 2; i++) begin : g
    (* keep *) logic gq;
    always_ff @(posedge clk) gq <= d[i];
  end
  always_ff @(posedge clk) begin q <= d; t <= {d, q}; s.hi <= d; s.lo <= q; end
  assign z = t ^ s ^ {2'b0, g[1].gq, g[0].gq};
endmodule
