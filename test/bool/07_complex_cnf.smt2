; Test 7: Complex Boolean Structure (AND of ORs)
; Expected: Multiple clauses with multiple literals

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (and
    (or (= (str.len x) 0) (= (str.len x) 1))
    (or (= (str.len y) 0) (= (str.len y) 2))
))

(check-sat)
(exit)
