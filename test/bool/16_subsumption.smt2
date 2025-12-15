; Test subsumption: (A) subsumes (A or B)
; Expected: (A or B) should be removed

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (and
    (= (str.len x) 5)
    (or (= (str.len x) 5) (= (str.len y) 3))
))

(check-sat)
(exit)
