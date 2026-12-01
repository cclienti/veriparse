// An invalid `timescale unit: a lexer error, past the preprocessor.
`timescale 1 xs / 1 ns
module lexer_error(input logic a, output logic y);
  assign y = a;
endmodule
