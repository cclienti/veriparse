interface fsm_reset_iface2_bus;
    logic rst_n;
    logic ack;
    modport dev(input rst_n, output ack);
endinterface

module fsm_reset_iface2(input var logic clk, fsm_reset_iface2_bus.dev bus[2]);
    (* veriparse_fsm, veriparse_reset = "bus[1].rst_n", veriparse_reset_level = 0 *)
    initial begin
        bus[1].ack <= 1'b0;
        @(posedge clk);
        bus[1].ack <= 1'b1;
        @(posedge clk);
    end
endmodule
