// A self-contained module: every name binds, through each way a name is
// declared or reached. The check must accept it.
module output_check_ok0 #(parameter int N = 4)
  (input logic clk, input logic [7:0] d, output logic [7:0] q, output logic [7:0] r);

  // an attribute-decorated declaration
  (* ram_style = "distributed" *)
  logic [7:0] mem [N-1:0];

  // an inline enum: its items are names of this scope
  enum logic [1:0] {IDLE, RUN} state;

  // non-ANSI subroutine arguments, the implicit return variable
  function integer half;
    input integer value;
    begin
      half = value / 2;
    end
  endfunction

  task automatic bump(input logic [7:0] v);
    begin
      r <= v + 8'd1;
    end
  endtask

  // a parameter in a dimension, a constant call and a query in a cast size
  logic [N-1:0] nib;
  assign nib = (half(N))'(d) + $bits(nib)'(d);

  // a genvar loop, and a hierarchical name into its block
  genvar i;
  for (i = 0; i < 2; i = i + 1) begin : g
    logic t;
    assign t = d[i];
  end

  integer k;
  always_ff @(posedge clk) begin : blk
    // a loop over a variable declared outside its header
    for (k = 0; k < N; k++) begin
      mem[k] <= d;
    end
    state <= (state == IDLE) ? RUN : IDLE;
    q <= {6'b0, g[1].t, g[0].t} ^ mem[0];
    bump(d);
    if (d == 8'hFF) disable blk;
  end
endmodule
