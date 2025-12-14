; Test 4: Negation Handling
; Expected: Negative literal ID for negated atoms

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (not (= (str.len x) 0)))

(check-sat)
(exit)
