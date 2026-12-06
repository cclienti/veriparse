// A name, a function and a task that nothing declares.
module output_check_undeclared0 (input logic a, output logic y, output logic z);
  assign y = a & nowhere;
  assign z = no_function(a);
  initial no_task(a);
endmodule
