module fsm_types0 #(parameter W = 8) (
    input var logic clk, input logic rst_n, input logic [7:0] data, input logic [7:0] x,
    output logic [7:0] q, output logic [7:0] r, output logic [W-1:0] w);
    task inner;
        q <= data;
    endtask
    // The argument has the name of a signal of another width, which inner reads.
    task typed(input logic [3:0] data);
        logic [$bits(data)-1:0] t;
        logic [$left(data):$right(data)] u;
        type(data) v;
        logic [$bits({data[1:0], data[0], data})-1:0] y;
        t <= x[3:0];
        u <= x[7:4];
        v <= x[5:2];
        y <= x[6:0];
        @(posedge clk);
        inner();
        r <= {t ^ u, data ^ v} ^ y;
    endtask
    task kept(input logic [W-1:0] data);
        logic [$size(data)-1:0] t;
        t <= data;
        @(posedge clk);
        w <= t;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= '0; r <= '0; w <= '0;
        @(posedge clk);
        typed(x[7:4]);
        @(posedge clk);
        begin
            logic [4:0] data;
            logic [$bits(data)-1:0] t;
            data = x[4:0];
            t = data + 5'd1;
            q <= {t, 3'd0};
        end
        kept(x);
    end
endmodule
