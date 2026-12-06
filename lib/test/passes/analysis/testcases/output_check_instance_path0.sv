// A path through a kept instance is not followed, even when a block
// elsewhere has the name of the instance (here in a function): no violation.
module output_check_instance_path0 (input logic i, output logic x, output logic z);
  bb mon (.i(i));
  assign x = mon.count;
  function automatic logic f(input logic a);
    begin : mon
      logic q;
      q = a;
      f = q;
    end
  endfunction
  assign z = f(i);
endmodule
