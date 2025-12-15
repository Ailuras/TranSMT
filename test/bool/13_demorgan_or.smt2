; Test De Morgan: NOT (A OR B) -> (NOT A) AND (NOT B)

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (not (or (= (str.len x) 5) (= (str.len y) 3))))

(check-sat)
(exit)
