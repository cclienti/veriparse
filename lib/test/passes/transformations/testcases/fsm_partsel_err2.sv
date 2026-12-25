// A select with a variable index beside another commit to its register:
// the two cannot be shown to write different bits (ADR-0014 §6.4, §9).
module fsm_partsel_err2(input logic clk, input logic rst_n, input logic c,
                        input logic [7:0] d, input logic [3:0] i,
                        output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 16'd0;
        forever begin
            @(posedge clk);
            q[i] <= c;
            q[0] <= d[0];
        end
    end
endmodule
