// A conditional expression as the operand of another operator keeps its
// parentheses (IEEE 1800-2017 Table 11-2, IEEE 1364-2005 Table 5-4).
module cond_operand0 (input wire [7:0] a, input wire c, input wire [7:0] x,
                      input wire [7:0] y, output wire [15:0] o0,
                      output wire [15:0] o1, output wire o2, output wire o3,
                      output wire [7:0] o4, output wire [7:0] o5);
   assign o0 = a * (c ? x : y);
   assign o1 = (c ? x : y) + a;
   assign o2 = (c ? x : y) == a;
   assign o3 = c || (c ? x[0] : y[0]);
   assign o4 = ~(c ? x : y);
   assign o5 = (c ? x : y) ? (c ? a : x) : (c ? y : a);
endmodule
