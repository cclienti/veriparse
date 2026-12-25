module fsm_for_index_after0 (
    input logic clk,
    input logic rst_n,
    input logic v,
    input logic last,
    output logic [2:0] seen,
    output logic done
);

    int i;

    task automatic take();
        do @(posedge clk); while (!v);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        done <= 1'b0;
        seen <= '0;
        forever begin
            for (i = 0; i < 4; i++) begin
                take();
                if (last) break;
            end
            seen <= 3'(i);
            done <= 1'b1;
            @(posedge clk);
            done <= 1'b0;
        end
    end

endmodule
