module fsm_alpha6 (input var logic clk, input logic rst_n,
                   input logic [7:0] data, input logic [7:0] x,
                   output logic [7:0] q, output logic [7:0] r);
    task automatic inner;
        q <= data;
    endtask
    task automatic typed(input logic [3:0] data, input logic [$bits(data)-1:0] v);
        logic [$bits(data)-1:0] t;
        t = v;
        inner();
        r <= {t, data};
    endtask
    task automatic taken(input logic [7:0] data, input logic [7:0] data_0);
        inner();
        r <= data - data_0;
    endtask
    (* veriparse_fsm *)
    initial begin
        q <= '0; r <= '0;
        @(posedge clk);
        typed(x[7:4], x[3:0]);
        @(posedge clk);
        taken(x, data);
    end
endmodule
