interface fsm_reset_iface1_bus;
    logic rst_n;
    logic ack;
    modport dev(input rst_n, output ack);
endinterface

module fsm_reset_iface1(input var logic clk, fsm_reset_iface1_bus.dev bus);
    (* veriparse_fsm, veriparse_reset = bus.rst_n, veriparse_reset_level = 0, veriparse_reset_kind = "async" *)
    initial begin
        bus.ack <= 1'b0;
        @(posedge clk);
        bus.ack <= 1'b1;
        @(posedge clk);
    end
endmodule
