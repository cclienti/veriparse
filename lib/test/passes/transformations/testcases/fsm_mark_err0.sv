module fsm_mark_err0 (
    input logic clk,
    input logic rst_n,
    input logic a,
    output logic q
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    assign q = a;

endmodule
