// A hierarchical name may start at the name of the module that holds it
// (IEEE 1800-2017 23.8): one legal path, one that ends on an undeclared name.
module output_check_module_root0 (input logic clk, input logic a, output logic y,
                                  output logic z, output logic w);
  always_ff @(posedge clk) begin : blk
    logic tmp;
    tmp = ~a;
    y <= tmp;
  end
  assign z = output_check_module_root0.blk.tmp;
  assign w = output_check_module_root0.blk.gone;
endmodule
