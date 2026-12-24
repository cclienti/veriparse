// The statements the lowering copies as written act the same in the source
// and in the lowered machine. The count_line convention: inputs skewed one
// cycle into the lowered machine, reference outputs compared through one
// posedge stage, $fatal on divergence.
module tb_verbatim_line;
   logic clk = 0, rst_n = 0;
   logic c = 0, c_q = 0;
   logic [7:0] d = 8'd7, d_q = 8'd7;
   logic [11:0] q_b, q_l, q_b_q = '0;
   logic [7:0] errors_b, errors_l, errors_b_q = '0;
   logic [7:0] sh_b, sh_l, sh_b_q = '0;
   int checked = 0;

   always #5 clk = ~clk;

   verbatim_line u_beh (.clk(clk), .rst_n(rst_n), .c(c), .d(d),
                        .q(q_b), .errors(errors_b), .sh(sh_b));
   verbatim_line_lowered u_low (.clk(clk), .rst_n(rst_n), .c(c_q), .d(d_q),
                                .q(q_l), .errors(errors_l), .sh(sh_l));

   always @(posedge clk) begin
      c_q        <= c;
      d_q        <= d;
      q_b_q      <= q_b;
      errors_b_q <= errors_b;
      sh_b_q     <= sh_b;
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (3) @(posedge clk);
      for (int k = 0; k < 4000; k++) begin
         @(posedge clk);
         if (q_l !== q_b_q || errors_l !== errors_b_q || sh_l !== sh_b_q)
            $fatal(1, "DIVERGED t=%0t  q fsm=%h ref=%h  errors fsm=%h ref=%h  sh fsm=%h ref=%h",
                   $time, q_l, q_b_q, errors_l, errors_b_q, sh_l, sh_b_q);
         checked++;
         c <= (k % 3) != 1;
         d <= 8'(k * 13 + 5);
      end
      $display("EQUIVALENT checked=%0d", checked);
      $finish;
   end
endmodule
