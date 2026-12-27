// The same in a task that the process calls (§6.5, §9).
module fsm_systask_err1 (
    input logic clk,
    input logic rst_n,
    input logic [31:0] text,
    output logic [3:0] q
);

    task automatic parse(output int o);
        $sscanf(text, "%d", o);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0;
        forever begin
            @(posedge clk);
            begin
                int v;
                parse(v);
                q <= v[3:0];
            end
        end
    end

endmodule
