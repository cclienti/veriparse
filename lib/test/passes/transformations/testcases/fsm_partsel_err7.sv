// A whole commit beside a variable-index select of the same member of an
// interface port array: the index in the member's name is not a select
// (ADR-0014 §6.3, §6.4, §9).
interface fsm_partsel_err7_if;
    logic [15:0] q;
endinterface
module fsm_partsel_err7(input logic clk, input logic rst_n, input logic [15:0] d,
                        input logic [3:0] i, fsm_partsel_err7_if b [2]);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        b[0].q <= 16'd0;
        forever begin
            @(posedge clk);
            b[0].q <= d;
            b[0].q[i] <= 1'b1;
        end
    end
endmodule
