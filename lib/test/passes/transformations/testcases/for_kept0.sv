// A loop that cannot be unrolled stays in the output with the variable its
// header declares (ADR-0024), in the top module and in a flattened
// instance; the loop variable shadows a signal of the same name.
module for_kept0_sub (input logic [3:0] n, input logic [7:0] d, output logic [7:0] q);
  logic [7:0] i;
  assign i = d;
  always_comb begin
    q = i;
    for (int i = 0; i < n; i++) q = q + 8'(i);
  end
endmodule

module for_kept0 (input logic [3:0] n, input logic [7:0] d, output logic [7:0] q,
                  output logic [7:0] r);
  for_kept0_sub u (.n(n), .d(d), .q(q));
  always_comb begin
    r = '0;
    for (integer k = 0; k < n; k = k + 1) r = r ^ d;
  end
endmodule
