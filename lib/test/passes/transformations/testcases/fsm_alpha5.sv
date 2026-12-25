module fsm_alpha5 (input var logic clk, input logic rst_n,
                   input logic [7:0] data, input logic [7:0] x,
                   output logic [7:0] q, output logic [7:0] p, output logic [7:0] r);
    task automatic inner(input logic [7:0] f = data);
        q <= f;
        p <= data;
    endtask
    task automatic mid;
        inner();
    endtask
    task automatic formal_name(input logic [7:0] data);
        mid();
        r <= data;
    endtask
    task automatic local_name(input logic [7:0] v);
        logic [7:0] data;
        data = v + 8'd1;
        mid();
        r <= data;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; p <= '0; r <= '0;
        @(posedge clk);
        formal_name(x);
        @(posedge clk);
        local_name(x);
    end
endmodule
