; Test 8: Tautology (A or ~A)
; Expected: Always satisfiable, no propagation needed
; This is a tautology - always true regardless of A's value

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (or 
    (= (str.len x) 5)
    (not (= (str.len x) 5))
))

(check-sat)
(exit)
