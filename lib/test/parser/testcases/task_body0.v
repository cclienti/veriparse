// The one statement of a task is any statement (IEEE 1364-2005 A.2.7).
module task_body0 (input clk, input [3:0] a, output reg [3:0] y);
  task load;
    input [3:0] d;
    y <= d;
  endtask
  task clear;
    @(posedge clk) y <= 4'd0;
  endtask
  task hold;
    repeat (2) @(posedge clk);
  endtask
  task until_zero;
    wait (a == 4'd0);
  endtask
  always @(posedge clk) load(a);
endmodule
