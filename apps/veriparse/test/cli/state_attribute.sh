#!/bin/sh
# --fsm-state-attribute on verilower and veriflat.
# Usage: state_attribute.sh <verilower> <veriflat> <fsm_flat.sv> <decode_enc.sv> <work-dir>
set -eu
verilower=$1
veriflat=$2
flat_design=$3
design=$4
work=$5
rm -rf "$work"
mkdir -p "$work"
cd "$work"

fail() {
    echo "FAILED: $1"
    exit 1
}

# No attribute by default, nor for an empty text.
"$verilower" --sv -t decode_enc --log run.log -o default.sv "$design"
"$verilower" --sv --fsm-state-attribute '' -t decode_enc --log run.log -o empty.sv "$design"
! grep -q '(\*' default.sv || fail "an attribute by default"
cmp default.sv empty.sv

# A list, with and without values, right above the register.
"$verilower" --sv --fsm-state-attribute 'fsm_encoding = "none", keep, weight = 3, code = 2'\''d1' \
    -t decode_enc --log run.log -o list.sv "$design"
grep -A1 '(\* fsm_encoding = "none", keep, weight = 3, code = 2'\''d1 \*)' list.sv | grep -q '__fsm_state;' ||
    fail "the list is not on the state register"

# Every machine of a flattened design.
"$veriflat" --sv --fsm --fsm-state-attribute 'fsm_encoding = "none"' \
    -t fsm_flat --log run.log -o flat.sv "$flat_design"
test "$(grep -A1 '(\* fsm_encoding = "none" \*)' flat.sv | grep -c '__fsm_state;')" = 2 ||
    fail "not on the two machines"

# refused <message> <text>: exit 1, the message in the log, no output.
refused() {
    if "$verilower" --sv --fsm-state-attribute "$2" -t decode_enc --log refused.log \
        -o refused.sv "$design" >refused.out 2>&1; then
        fail "accepted: $2"
    fi
    grep -q -- "$1" refused.log || fail "no message for: $2"
    test ! -e refused.sv || fail "an output for: $2"
}
syntax='in file "--fsm-state-attribute", line .: syntax error'
refused "$syntax" 'fsm_encoding ='
refused "$syntax" 'fsm_encoding "none"'
refused "$syntax" 'keep,'
refused "$syntax" 'module'
refused "$syntax" 'a *) reg x; endmodule //'
refused "value of 'fsm_encoding' is not a literal" 'keep, fsm_encoding = none'
refused 'is more than a list of attributes' 'a *) logic x; (* b'
refused 'is more than a list of attributes' 'a *) logic x; endmodule module m; (* b'

if "$veriflat" --sv --fsm-state-attribute keep -t fsm_flat --log nofsm.log -o nofsm.sv \
    "$flat_design"; then
    fail "veriflat took the option without --fsm"
fi
grep -q -- '--fsm-state-attribute needs --fsm' nofsm.log
