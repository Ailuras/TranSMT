; Test 10: Simple Boolean Contradiction
; Using the same atom with explicit negation (not transformed by parser)
; Expected: Conflict detected during propagation

(set-logic QF_SLIA)
(declare-fun x () String)

; Use a complex assertion so parser doesn't simplify
(assert (and
    (= (str.len x) 5)
    (or (not (= (str.len x) 5)) (= (str.len x) 6))
))

(check-sat)
(exit)
