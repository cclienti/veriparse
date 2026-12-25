module fsm_repeat3 (
    input logic clk,
    input logic rst_n,
    input logic stop,
    output logic [7:0] q,
    output logic done
);

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        done <= 1'b0;
        @(posedge clk);
        (* veriparse_no_unroll *)
        repeat (1) begin
            @(posedge clk);
            if (stop) break;
            q <= q + 8'd1;
        end
        done <= 1'b1;
        @(posedge clk);
    end

endmodule
