// A task that declares its arguments in its body (IEEE 1800-2017 §13.3):
// they are its formals, in the order of their declarations, and a variable
// declaration of the same name gives the type.
module fsm_task_body_ports0 (input logic clk, input logic rst_n, input logic [7:0] a,
                             output logic [7:0] q, output logic done);
    logic [7:0] got;
    task grab;
        input [7:0] d;
        output [7:0] r;
        reg [7:0] r;
        @(posedge clk);
        q <= d;
        r <= d + 8'd1;
        @(posedge clk);
    endtask : grab
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; done <= 1'b0; got <= '0;
        @(posedge clk);
        grab(a, got);
        done <= 1'b1;
        @(posedge clk);
    end
endmodule : fsm_task_body_ports0
