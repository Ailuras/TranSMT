; Test 5: Duplicate Atom Registration
; Expected: Same atom (str.len x) = 5 should only get ONE ID despite appearing twice

(set-logic QF_SLIA)
(declare-fun x () String)
(declare-fun y () String)

(assert (and
    (= (str.len x) 5)
    (= (str.len y) 3)
))

(assert (= (str.len x) 5))  ; Same atom as first conjunct

(check-sat)
(exit)
