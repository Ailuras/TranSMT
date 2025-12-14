; Test 1: Simple Unit Propagation
; Expected: Atom(1) = (<= 0 (str.len x)) should be propagated to TRUE

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (<= 0 (str.len x)))

(check-sat)
(exit)
