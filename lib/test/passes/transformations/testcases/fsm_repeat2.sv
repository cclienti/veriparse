module fsm_repeat2 (
    input logic clk,
    input logic rst_n,
    input logic [3:0] n,
    output logic done
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        done <= 1'b0;
        @(posedge clk);
        (* veriparse_no_unroll *)
        repeat (n) @(posedge clk);
        done <= 1'b1;
        @(posedge clk);
    end

endmodule
