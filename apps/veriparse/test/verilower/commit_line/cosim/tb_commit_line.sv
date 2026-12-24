// Two commits to one register in one cycle give the same value in the
// source and in the lowered machine. The count_line convention: inputs
// skewed one cycle into the lowered machine, reference outputs compared
// through one posedge stage, $fatal on divergence.
module tb_commit_line;
   logic clk = 0, rst_n = 0;
   logic c = 0, c_q = 0;
   logic [7:0] d = 8'd7, d_q = 8'd7;
   logic [3:0] i = 4'd0, i_q = 4'd0;
   logic [7:0] acc_b, acc_l, acc_b_q = '0;
   logic [15:0] q_b, q_l, q_b_q = '0;
   logic [3:0] a_b, a_l, b_b, b_l, a_b_q = '0, b_b_q = '0, a_b_n = '0, b_b_n = '0;
   int checked = 0;

   always #5 clk = ~clk;

   commit_line u_beh (.clk(clk), .rst_n(rst_n), .c(c), .d(d), .i(i),
                      .acc(acc_b), .q(q_b), .a(a_b), .b(b_b));
   commit_line_lowered u_low (.clk(clk), .rst_n(rst_n), .c(c_q), .d(d_q), .i(i_q),
                              .acc(acc_l), .q(q_l), .a(a_l), .b(b_l));

   always @(posedge clk) begin
      c_q     <= c;
      d_q     <= d;
      i_q     <= i;
      acc_b_q <= acc_b;
      q_b_q   <= q_b;
      a_b_q   <= a_b_n;
      b_b_q   <= b_b_n;
   end

   // A task copies its output argument out with a blocking assignment at
   // the clock edge: the reference is read away from that edge.
   always @(negedge clk) begin
      a_b_n <= a_b;
      b_b_n <= b_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int k = 0; k < 4000; k++) begin
         @(posedge clk);
         if (acc_l !== acc_b_q || q_l !== q_b_q || a_l !== a_b_q || b_l !== b_b_q)
            $fatal(1, "DIVERGED t=%0t  acc fsm=%h ref=%h  q fsm=%h ref=%h  a fsm=%h ref=%h  b fsm=%h ref=%h",
                   $time, acc_l, acc_b_q, q_l, q_b_q, a_l, a_b_q, b_l, b_b_q);
         checked++;
         c <= (k % 3) != 1;
         d <= 8'(k * 13 + 5);
         i <= 4'(k * 7 + 3);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
