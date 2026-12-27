// What the system tasks and the assertion actions do is the same in the
// source and in the lowered machine. The count_line convention: inputs skewed
// one cycle into the lowered machine, reference outputs compared through one
// posedge stage, $fatal on divergence. The time read by the lowered machine
// is then one cycle later.
module tb_systask_line;
   logic clk = 0, rst_n = 0;
   logic c = 0, c_q = 0;
   logic [7:0] d = 8'd7, d_q = 8'd7;
   logic [7:0] q_b, q_l, q_b_q = '0;
   logic [7:0] n_b, n_l, n_b_q = '0;
   logic [7:0] laps_b, laps_l, laps_b_q = '0;
   logic [63:0] stamp_b, stamp_l, stamp_b_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   systask_line u_beh (.clk(clk), .rst_n(rst_n), .c(c), .d(d),
                       .q(q_b), .n(n_b), .laps(laps_b), .stamp(stamp_b));
   systask_line_lowered u_low (.clk(clk), .rst_n(rst_n), .c(c_q), .d(d_q),
                               .q(q_l), .n(n_l), .laps(laps_l), .stamp(stamp_l));

   always @(posedge clk) begin
      c_q       <= c;
      d_q       <= d;
      q_b_q     <= q_b;
      n_b_q     <= n_b;
      laps_b_q  <= laps_b;
      stamp_b_q <= stamp_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (3) @(posedge clk);
      for (int k = 0; k < 4000; k++) begin
         @(posedge clk);
         if (q_l !== q_b_q || n_l !== n_b_q || laps_l !== laps_b_q || stamp_l !== stamp_b_q + 64'd10)
            $fatal(1, "DIVERGED t=%0t  q fsm=%h ref=%h  n fsm=%h ref=%h  laps fsm=%h ref=%h  stamp fsm=%0d ref=%0d",
                   $time, q_l, q_b_q, n_l, n_b_q, laps_l, laps_b_q, stamp_l, stamp_b_q);
         checked++;
         c <= (k % 7) == 1;
         d <= 8'(k * 29 + (k >> 3));
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
