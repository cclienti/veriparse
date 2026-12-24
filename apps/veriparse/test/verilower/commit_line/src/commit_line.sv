// Two `<=` to one register in one cycle: the last one takes effect (IEEE
// 1800-2017 §10.4.2), on a straight path, past a branch, through selects
// and from two calls of a task that follow one another.
module commit_line (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        c,
    input  logic [7:0]  d,
    input  logic [3:0]  i,
    output logic [7:0]  acc,
    output logic [15:0] q,
    output logic [3:0]  a,
    output logic [3:0]  b
);
    task get(output logic [3:0] o);
        o <= d[3:0];
        @(posedge clk);
        o <= d[7:4];
    endtask

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        acc <= 8'd0;
        q   <= 16'd0;
        a   <= 4'd0;
        b   <= 4'd0;
        forever begin
            @(posedge clk);
            acc <= d;
            if (c) acc <= d + 8'd1;
            acc[0] <= 1'b1;
            q    <= {d, d};
            q[i] <= c;
            q[0] <= d[0];
            get(a);
            get(b);
        end
    end
endmodule
