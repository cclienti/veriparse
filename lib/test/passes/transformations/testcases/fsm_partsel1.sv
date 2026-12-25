// The forms of a select target in one machine (ADR-0014 §6.4): two part
// selects of one register in one segment, a whole commit in one arm of a
// branch and a bit in the other, a bit select and an indexed part select
// with a variable index, an element of an array, and a read of the bits a
// select assigned.
module fsm_partsel1(input logic clk, input logic rst_n, input logic c,
                    input logic [7:0] d, input logic [3:0] i,
                    output logic [15:0] pair, output logic [15:0] sr,
                    output logic [15:0] bits, output logic [15:0] nib,
                    output logic [7:0] back, output logic [7:0] o);
    logic [7:0] mem [0:3];
    logic [15:0] f;
    assign o = mem[i[1:0]];

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        pair <= 16'd0;
        sr <= 16'd0;
        bits <= 16'd0;
        nib <= 16'd0;
        back <= 8'd0;
        forever begin
            @(posedge clk);
            pair[15:8] <= d;
            pair[7:0] <= ~d;
            f[15:8] <= d;
            @(posedge clk);
            if (c) sr <= {d, d};
            else sr[0] <= d[0];
            bits[i] <= c;
            back <= f[15:8];
            @(posedge clk);
            nib[i[1:0] * 4 +: 4] <= d[3:0];
            mem[i[1:0]] <= d;
        end
    end
endmodule
