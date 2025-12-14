; Test 3: OR Clause
; Expected: Single clause with 3 literals

(set-logic QF_SLIA)
(declare-fun x () String)

(assert (or 
    (= (str.len x) 0)
    (= (str.len x) 1)
    (= (str.len x) 2)
))

(check-sat)
(exit)
