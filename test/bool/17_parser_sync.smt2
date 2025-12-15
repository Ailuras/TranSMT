; Test Parser sync: complex formula should be simplified
; (A and A) should become (A)
; (A or B) and (A) should become (A) after subsumption

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (and
    (= (str.len x) 5)
    (= (str.len x) 5)
    (or (= (str.len x) 5) (= (str.len y) 3))
))

(check-sat)
(exit)
