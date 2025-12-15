; Test De Morgan: NOT (A AND B) -> (NOT A) OR (NOT B)

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (not (and (= (str.len x) 5) (= (str.len y) 3))))

(check-sat)
(exit)
