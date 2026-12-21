// The index of an unrolled loop, declared in a generate loop, read after
// the loop (IEEE 1800-2017 §12.7.1, ADR-0014 §7.2): each copy holds its own
// index, and a and b take the iteration a break leaves or the value that
// ends the loop. v cycles with period 3 and sel walks every value, so every
// break position and the full run are taken in both copies.
//
// The reference starts at time zero regardless of reset, so it leads the
// machine by the one-cycle hold: its outputs are compared through
// one-cycle delay registers, and the lowered machine reads the inputs
// through one-cycle delay registers so both see the same value at the same
// step. Divergence exits through $fatal: the exit status is the verdict.
module tb_index_gen;
   logic clk = 0, rst_n = 0;
   logic v = 0, v_q = 0;
   logic [3:0] sel = 0, sel_q = 0;
   logic [2:0] a_b, a_l, b_b, b_l;
   logic [2:0] a_b_q = 0, b_b_q = 0;
   logic [4:0] seen_a = 0, seen_b = 0;
   int checked = 0;

   always #5 clk = ~clk;

   index_gen u_beh (.clk(clk), .rst_n(rst_n), .v(v), .sel(sel), .a(a_b), .b(b_b));
   index_gen_lowered u_low (.clk(clk), .rst_n(rst_n), .v(v_q), .sel(sel_q), .a(a_l), .b(b_l));

   always @(posedge clk) begin
      v_q   <= v;
      sel_q <= sel;
      a_b_q <= a_b;
      b_b_q <= b_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 400; n++) begin
         @(posedge clk);
         if(a_l !== a_b_q || b_l !== b_b_q)
            $fatal(1, "DIVERGED t=%0t  a fsm=%0d ref=%0d  b fsm=%0d ref=%0d", $time, a_l,
                   a_b_q, b_l, b_b_q);
         checked++;
         seen_a[a_l] = 1'b1;
         seen_b[b_l] = 1'b1;
         v   <= (n % 3) != 0;
         sel <= 4'(n * 7 / 3);
      end
      if (seen_a != '1 || seen_b != '1)
         $fatal(1, "not every index value was taken: a=%b b=%b", seen_a, seen_b);
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
