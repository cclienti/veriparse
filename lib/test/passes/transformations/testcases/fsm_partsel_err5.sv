// A select of an output formal: a formal is committed whole, by its
// copy-out (ADR-0014 §6.4, §7.4, §9).
module fsm_partsel_err5(input logic clk, input logic rst_n, input logic [7:0] d,
                        output logic [15:0] q);
    task t(output logic [15:0] o);
        @(posedge clk); o[7:0] <= d;
        @(posedge clk); o[15:8] <= d;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 16'd0;
        forever t(q);
    end
endmodule
