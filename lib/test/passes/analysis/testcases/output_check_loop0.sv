// A loop that is still there, over a variable its header declares: the
// declaration is part of the loop, so the name is bound inside it.
module output_check_loop0 (input logic clk, input logic [2:0] n, input logic [7:0] d,
                           output logic [3:0] y);
  always_ff @(posedge clk) begin
    y <= '0;
    for (int i = 0; i < n; i++) begin
      y <= y + d[i];
    end
  end
endmodule
