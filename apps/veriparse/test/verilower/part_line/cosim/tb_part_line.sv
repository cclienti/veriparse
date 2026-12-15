// The select-target differential proof: a `<=` to a bit select, a part
// select, an indexed part select and an array element commits the same
// bits in the source and in the lowered machine, whether the index is a
// constant, an unrolled loop's or a signal. The count_line convention:
// inputs skewed one cycle into the lowered machine, reference outputs
// compared through one posedge stage, $fatal on divergence — the exit
// status is the verdict.
module tb_part_line;
   logic clk = 0, rst_n = 0;
   logic v = 0, v_q = 0;
   logic [7:0] d = 8'd7, d_q = 8'd7;
   logic [3:0] i = 4'd0, i_q = 4'd0;
   logic [31:0] word_b, word_l, word_b_q = '0;
   logic [15:0] pair_b, pair_l, sr_b, sr_l, bits_b, bits_l, nib_b, nib_l;
   logic [15:0] pair_b_q = '0, sr_b_q = '0, bits_b_q = '0, nib_b_q = '0;
   logic [7:0] o_b, o_l, o_b_q = '0;
   logic done_b, done_l, done_b_q = 0;
   int checked = 0;

   always #5 clk = ~clk;

   part_line u_beh (.clk(clk), .rst_n(rst_n), .v(v), .d(d), .i(i),
                    .word(word_b), .pair(pair_b), .sr(sr_b), .bits(bits_b), .nib(nib_b),
                    .o(o_b), .done(done_b));
   part_line_lowered u_low (.clk(clk), .rst_n(rst_n), .v(v_q), .d(d_q), .i(i_q),
                            .word(word_l), .pair(pair_l), .sr(sr_l), .bits(bits_l),
                            .nib(nib_l), .o(o_l), .done(done_l));

   always @(posedge clk) begin
      v_q      <= v;
      d_q      <= d;
      i_q      <= i;
      word_b_q <= word_b;
      pair_b_q <= pair_b;
      sr_b_q   <= sr_b;
      bits_b_q <= bits_b;
      nib_b_q  <= nib_b;
      o_b_q    <= o_b;
      done_b_q <= done_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int k = 0; k < 4000; k++) begin
         @(posedge clk);
         if (word_l !== word_b_q || pair_l !== pair_b_q || sr_l !== sr_b_q ||
             bits_l !== bits_b_q || nib_l !== nib_b_q || o_l !== o_b_q ||
             done_l !== done_b_q)
            $fatal(1, "DIVERGED t=%0t  word fsm=%h ref=%h  pair fsm=%h ref=%h  sr fsm=%h ref=%h  bits fsm=%h ref=%h  nib fsm=%h ref=%h  o fsm=%h ref=%h  done fsm=%b ref=%b",
                   $time, word_l, word_b_q, pair_l, pair_b_q, sr_l, sr_b_q, bits_l, bits_b_q,
                   nib_l, nib_b_q, o_l, o_b_q, done_l, done_b_q);
         checked++;
         v <= (k % 3) != 1;
         d <= 8'(k * 13 + 5);
         i <= 4'(k * 7 + 3);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
