// A loop that is still there, over a variable its header declares: the
// declaration is not kept, so the name refers to nothing.
module output_check_loop0 (input logic clk, input logic [2:0] n, input logic [7:0] d,
                           output logic [3:0] y);
  always_ff @(posedge clk) begin
    y <= '0;
    for (int i = 0; i < n; i++) begin
      y <= y + d[i];
    end
  end
endmodule
