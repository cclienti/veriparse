// Packed dims after a type name make a packed array of the alias, varying
// slowest (IEEE 1800-2017 §7.4.1, A.2.2.1): `byte_t [5:0]` is
// `logic [5:0][7:0]`, through a chain and over an enum base too.
module tdef_packed0(input logic [63:0] x, output logic [31:0] y);
  typedef logic [7:0] byte_t;
  typedef byte_t [1:0] half_t;
  typedef enum logic [2:0] {S0, S1, S2} st_t;
  byte_t [5:0] mac;
  half_t [1:0] word;
  st_t [1:0] sts;
  assign mac = x[47:0];
  assign word = x[31:0];
  assign sts = x[5:0];
  assign y = {mac[2], word[1][0], 2'b0, sts[1], 3'b0, sts[0], 2'b0};
endmodule
