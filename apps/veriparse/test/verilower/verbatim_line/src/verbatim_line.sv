// What the lowering copies as written: system tasks, immediate assertions,
// a static function, and a register whose other bits have other drivers.
module verbatim_line (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        c,
    input  logic [7:0]  d,
    output logic [11:0] q,
    output logic [7:0]  errors,
    output logic [7:0]  sh
);
    function logic [3:0] mix(input logic [3:0] x);
        logic [3:0] n;
        n = x ^ 4'h5;
        mix = n + 4'd1;
    endfunction

    assign q[11:8] = q[3:0] + 4'd3;
    always_ff @(posedge clk) q[7:4] <= rst_n ? d[7:4] : 4'd0;

    (* veriparse_fsm, veriparse_reset = "rst_n", veriparse_reset_level = 0 *)
    initial begin
        q[3:0] <= 4'd0;
        errors <= 8'd0;
        sh     <= 8'd0;
        forever begin
            @(posedge clk);
            begin
                logic [7:0] t;
                t = d + 8'd1;
                assert (t[1:0] != 2'd3) else errors <= errors + 8'd1;
                if (t == 8'd40) $display("PRINT t=%0d errors=%0d", t, errors);
                sh <= {sh[6:0], t[0]};
            end
            q[3:0] <= mix(d[3:0]);
            if (c) begin
                @(posedge clk);
                if (mix(d[3:0]) > 4'd7) q[3:0] <= mix(q[3:0]);
                if (d[5:0] == 6'd21) $display("PRINT q=%h", q[3:0]);
            end
        end
    end
endmodule
