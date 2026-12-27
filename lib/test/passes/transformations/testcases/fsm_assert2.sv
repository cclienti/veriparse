// A task that an unmarked process calls too keeps its assertion: only the
// tasks of the marked processes are rewritten (ADR-0014 §6.5).
module fsm_assert2 (
    input logic clk,
    input logic rst,
    input logic [3:0] d,
    output logic [3:0] q
);

    task automatic chk(input logic [3:0] x);
        logic [3:0] y;
        assert (x != 4'd3) else y = x;
    endtask

    always @(posedge clk) chk(d);

    (* veriparse_fsm, veriparse_reset = "rst" *)
    initial begin
        q <= '0;
        forever begin
            @(posedge clk);
            q <= d;
        end
    end

endmodule
