// The index of a select target takes the substitutions of its segment
// wherever the statement sits (ADR-0014 §6.1, §6.4): under an attribute
// with a temporary as index, and in a task called under a branch in the
// cycle a rolled loop assigns its index.
module fsm_partsel4(input logic clk, input logic rst_n, input logic c,
                    input logic [3:0] n,
                    output logic [15:0] bits, output logic [15:0] marks,
                    output logic [3:0] q);
    logic [4:0] i;
    task setb;
        bits[i[3:0]] <= 1'b1;
        q <= i[3:0];
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        bits <= 16'd0;
        marks <= 16'd0;
        q <= 4'd0;
        @(posedge clk);
        forever begin
            (* veriparse_no_unroll *)
            for (i = 0; i < 16; i = i + 1) begin
                if (c) setb;
                @(posedge clk);
            end
            begin
                logic [3:0] t;
                t = n + 4'd1;
                if (c) begin
                    (* keep *) marks[t] <= 1'b1;
                end
            end
            @(posedge clk);
        end
    end
endmodule
