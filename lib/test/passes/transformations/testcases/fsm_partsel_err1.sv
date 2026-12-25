// A whole commit and a select of the same register in one segment: every
// bit of the select is committed twice (ADR-0014 §6.4, §9).
module fsm_partsel_err1(input logic clk, input logic rst_n, input logic c,
                        input logic [7:0] d, input logic [3:0] i,
                        output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 16'd0;
        forever begin
            @(posedge clk);
            q <= {d, d};
            q[8] <= c;
        end
    end
endmodule
