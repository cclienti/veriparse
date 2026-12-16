// The behavioural source against the machine lowered with --fsm-merge: the
// registers agree on every cycle, whatever states were folded. The
// count_line convention: inputs skewed one cycle into the lowered machine,
// reference outputs compared through one posedge stage, $fatal on
// divergence — the exit status is the verdict. The run must complete
// frames, or the comparison would prove nothing.
module tb_merge_line;
   logic clk = 0, rst_n = 0;
   logic valid = 0, valid_q = 0;
   logic [7:0] data = 8'd0, data_q = 8'd0;
   logic ready_b, ready_l, done_b, done_l;
   logic [15:0] addr_b, addr_l;
   logic [7:0] sum_b, sum_l;
   logic [25:0] ref_q = '0;
   int checked = 0, frames = 0;

   always #5 clk = ~clk;

   merge_line u_beh (.clk(clk), .rst_n(rst_n), .valid(valid), .data(data),
                     .ready(ready_b), .addr(addr_b), .sum(sum_b), .done(done_b));
   merge_line_lowered u_low (.clk(clk), .rst_n(rst_n), .valid(valid_q), .data(data_q),
                             .ready(ready_l), .addr(addr_l), .sum(sum_l), .done(done_l));

   always @(posedge clk) begin
      valid_q <= valid;
      data_q  <= data;
      ref_q   <= {ready_b, addr_b, sum_b, done_b};
   end

   initial begin
      @(posedge clk);          // the lowered machine takes its reset here
      rst_n <= 1'b1;
      repeat (2) @(posedge clk);
      for (int n = 0; n < 4000; n++) begin
         @(posedge clk);
         if ({ready_l, addr_l, sum_l, done_l} !== ref_q)
            $fatal(1, "DIVERGED t=%0t  fsm=%h ref=%h", $time,
                   {ready_l, addr_l, sum_l, done_l}, ref_q);
         checked++;
         if (done_l) frames++;
         // Back-to-back beats, then beats with gaps, then long waits.
         valid <= n < 1000 || (n < 2500 ? (n * 5) % 7 < 3 : n % 11 == 0);
         data  <= 8'(n * 13 + 7);
      end
      if (frames < 100)
         $fatal(1, "only %0d cycles with a frame done", frames);
      $display("EQUIVALENT checked=%0d frames=%0d", checked, frames);
      $finish;
   end
endmodule
