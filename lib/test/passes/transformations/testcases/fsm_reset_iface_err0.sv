interface fsm_reset_iface_err0_bus;
    logic rst_n;
    logic ack;
    modport dev(input rst_n, output ack);
endinterface

module fsm_reset_iface_err0(input var logic clk, fsm_reset_iface_err0_bus.dev bus);
    (* veriparse_fsm, veriparse_reset = "u.rst_n", veriparse_reset_level = 0 *)
    initial begin
        bus.ack <= 1'b0;
        @(posedge clk);
        bus.ack <= 1'b1;
        @(posedge clk);
    end
endmodule
