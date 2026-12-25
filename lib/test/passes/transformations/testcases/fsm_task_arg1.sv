interface fsm_task_arg1_bus;
    logic [3:0] data;
    modport dev(input data);
endinterface

// The names a task actual can be mistaken for (ADR-0014 §7.4, IEEE 1800-2017
// §13.5): an interface member and a formal of the calling task both share
// their name with a wider module port, and neither has that port's type. A
// literal with x digits of the formal's type stands as written, and an inout
// converts both ways.
module fsm_task_arg1(input var logic clk, input logic rst_n, fsm_task_arg1_bus.dev bus,
                     input logic [7:0] data, input logic [3:0] x4, input logic [7:0] a,
                     output logic [15:0] r, output logic [15:0] w, output logic [15:0] w2);
    logic [3:0] io;
    task automatic inner(input logic [7:0] f);
        r <= {f, f};
        @(posedge clk);
    endtask
    task automatic outer(input logic [3:0] data, input logic [7:0] same);
        inner(data);
        inner(same);
    endtask
    task tio(inout logic [7:0] f);
        w <= {f, f};
        @(posedge clk);
        f <= f + 8'd200;
        @(posedge clk);
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        io <= 4'd1;
        r <= '0;
        w <= '0;
        w2 <= '0;
        forever begin
            @(posedge clk);
            inner(bus.data);
            inner(data);
            inner(8'bx);
            outer(x4, a);
            tio(io);
            w2 <= {io, io};
        end
    end
endmodule
