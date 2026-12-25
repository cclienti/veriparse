// The low byte is read before any path assigns it: the select assigned
// the high byte only, and the init segment gives no value (ADR-0014 §6.4,
// §9).
module fsm_partsel_err3(input logic clk, input logic rst_n, input logic c,
                        input logic [7:0] d, input logic [3:0] i,
                        output logic [15:0] q);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        forever begin
            @(posedge clk); q[15:8] <= d;
            @(posedge clk); q <= {q[7:0], d};
        end
    end
endmodule
