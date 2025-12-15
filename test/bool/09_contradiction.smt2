; Test 9: Contradiction (A and ~A)
; Expected: UNSAT - conflict should be detected
; This is a contradiction - can never be satisfied

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (and
    (= (str.len x) 5)
    (not (= (str.len x) 5))
))

(check-sat)
(exit)
