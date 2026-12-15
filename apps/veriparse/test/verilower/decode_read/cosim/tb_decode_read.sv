// A decoded output read in the segment that assigns it reads as the
// output holds the value, at its declared width and sign, in the source
// and in the lowered machine alike. The count_line convention: inputs
// skewed one cycle into the lowered machine, reference outputs compared
// through one posedge stage, $fatal on divergence — the exit status is
// the verdict. The registers that read the outputs are compared; the
// outputs themselves follow the decode_line bench.
module tb_decode_read;
   logic clk = 0, rst_n = 0;
   logic [3:0] a = 4'd0, a_q = 4'd0;
   logic [7:0] y_b, y_l;
   logic signed [7:0] z_b, z_l;
   logic [15:0] q_b, q_l, r_b, r_l, w_b, w_l;
   logic [15:0] q_b_q = '0, r_b_q = '0, w_b_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   decode_read u_beh (.clk(clk), .rst_n(rst_n), .a(a),
                      .y(y_b), .z(z_b), .q(q_b), .r(r_b), .w(w_b));
   decode_read_lowered u_low (.clk(clk), .rst_n(rst_n), .a(a_q),
                              .y(y_l), .z(z_l), .q(q_l), .r(r_l), .w(w_l));

   always @(posedge clk) begin
      a_q   <= a;
      q_b_q <= q_b;
      r_b_q <= r_b;
      w_b_q <= w_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 2000; n++) begin
         @(posedge clk);
         if (q_l !== q_b_q || r_l !== r_b_q || w_l !== w_b_q)
            $fatal(1, "DIVERGED t=%0t  q fsm=%h ref=%h  r fsm=%h ref=%h  w fsm=%h ref=%h",
                   $time, q_l, q_b_q, r_l, r_b_q, w_l, w_b_q);
         checked++;
         a <= 4'(n * 7 + 3);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
