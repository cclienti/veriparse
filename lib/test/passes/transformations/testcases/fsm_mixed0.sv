module fsm_mixed0 (
    input logic clk,
    input logic rst_n,
    input logic [7:0] d,
    output logic [7:0] q,
    output logic done
);

    logic [3:0] i;

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        done <= 1'b0;
        @(posedge clk);
        (* veriparse_no_unroll *)
        repeat (2) begin
            (* veriparse_no_unroll *)
            for (i = 4'd0; i < 4'd3; i = i + 4'd1) begin
                q <= q + d;
                (* veriparse_no_unroll *)
                repeat (4) @(posedge clk);
            end
            @(posedge clk);
        end
        done <= 1'b1;
        @(posedge clk);
    end

endmodule
