// An include file that does not exist: a preprocessor error.
module missing_include(input wire a, output wire y);
`include "missing.vh"
  assign y = a;
endmodule
