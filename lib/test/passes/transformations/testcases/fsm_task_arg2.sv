// A constant reaches the tasks a task calls (ADR-0014 §7.4): passed through
// an input formal the calling task only reads, it is a constant at the inner
// call too, converted at each formal it crosses, and no register captures
// it. A formal the calling task writes, hands to an output formal or
// receives from a signal keeps its register.
module fsm_task_arg2(input var logic clk, input logic rst_n, input logic v,
                     input logic [7:0] d,
                     output logic flag, output logic [15:0] r, output logic [7:0] o,
                     output logic [7:0] p);
    task automatic inner(input logic f);
        forever begin
            flag <= f;
            @(posedge clk);
            if (v) break;
        end
    endtask
    task automatic wide(input logic [7:0] f);
        r <= {f, f};
        @(posedge clk);
    endtask
    // Three levels: the 12-bit constant is cut to 4 bits, then read as 8.
    task automatic narrow(input logic [3:0] g);
        wide(g);
    endtask
    task automatic outer(input logic g, input logic [11:0] c);
        inner(g);
        narrow(c);
    endtask
    task get(output logic [7:0] f);
        f <= d;
        @(posedge clk);
    endtask
    // 'h' is handed to an output formal: it is storage, constant or not.
    task keeps(input logic [7:0] h);
        p <= h;
        @(posedge clk);
        get(h);
        o <= h;
        @(posedge clk);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        flag <= 1'b0;
        r <= 16'd0;
        o <= 8'd0;
        p <= 8'd0;
        @(posedge clk);
        forever begin
            outer(1'b1, 12'hABC);
            outer(1'b0, 12'h123);
            outer(v, 12'hF0F);
            keeps(8'd7);
        end
    end
endmodule
