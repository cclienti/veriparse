// What calls may share: an automatic task, a static one without storage,
// and a static one that does not wait. One process may call any of them.
module fsm_static0(input var logic clk, input logic rst_n,
    input logic [7:0] x, input logic [7:0] y,
    output logic [7:0] q, output logic [7:0] r);
    task automatic until_x(input logic [7:0] v);
        @(posedge clk);
        while (x != v) @(posedge clk);
    endtask
    task tick;
        @(posedge clk);
    endtask
    function automatic logic [7:0] mix(input logic [7:0] a);
        return a ^ 8'h5a;
    endfunction
    task once(input logic [7:0] v);
        @(posedge clk);
        q <= v;
    endtask
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q <= 8'd0;
        @(posedge clk);
        forever begin
            until_x(y); once(x); tick(); once(mix(y));
            @(posedge clk);
        end
    end
    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        r <= 8'd0;
        @(posedge clk);
        forever begin
            until_x(8'd3); tick(); r <= r + 8'd1;
            @(posedge clk);
        end
    end
endmodule
