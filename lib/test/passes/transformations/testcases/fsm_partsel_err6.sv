// A member of an interface port array is a register like another: read
// before any path assigns it, with no init value (ADR-0014 §6.3, §6.4,
// §9).
interface fsm_partsel_err6_if;
    logic [15:0] q;
endinterface
module fsm_partsel_err6(input logic clk, input logic rst_n, input logic [15:0] d,
                        output logic [15:0] o, fsm_partsel_err6_if b [2]);
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        o <= 16'd0;
        forever begin
            @(posedge clk); o <= b[0].q;
            @(posedge clk); b[0].q <= d;
        end
    end
endmodule
