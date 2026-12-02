// An unbased unsized literal is no target for an output port.
module sub(output logic [3:0] q);
  assign q = 4'd1;
endmodule

module flat_err_output_unbased0(output logic [3:0] y);
  sub u(.q('0));
  assign y = 4'd0;
endmodule
